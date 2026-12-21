/*
 * BambuTagger AMS - Multi-Spool NFC Tag Reader for Bambu Lab
 *
 * Arduino IDE: ESP32 Dev Module (Tools > Board > ESP32 > ESP32 Dev Module)
 *
 * Required libraries (install via Tools > Manage Libraries):
 *   - MFRC522-spi-i2c-uart-async
 *   - Adafruit NeoPixel by Adafruit    (v1.12.3+)
 *   - Adafruit GFX Library by Adafruit (v1.11.11+)
 *   - Adafruit ST7735 and ST7789 Library by Adafruit (v1.10.0+)
 *   - PubSubClient   by Nick O'Leary   (v2.8+)
 *   - ArduinoJson    by Benoit Blanchon (v6.21.5+)
 *
 * Wiring: see config.h for pin assignments
 */

#include <ESPmDNS.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <Update.h>
#include <Adafruit_BME280.h>
#include <HTTPUpdate.h>
#include <SPIFFS.h>
#include "tigertag_runtime.h"

#include <esp_http_client.h>
#include <esp_ota_ops.h>

#include "config.h"
#include "rfid_manager.h"
#include "led_manager.h"
#include "display_manager.h"
#include "web_server.h"
#include "bambu_printer.h"

SystemConfig cfg;
RfidManager rfidManager;
LedManager ledManager;
DisplayManager displayManager;
WebInterface webInterface;
BambuPrinter bambuPrinter;
DNSServer dnsServer;
Adafruit_BME280 bme;
float bmeTemp = 0;
float bmeHumidity = 0;
bool bmeOk = false;
int8_t bmeSda = -1;
int8_t bmeScl = -1;
uint8_t bmeAddr = 0;
char bmeDiag[128] = "not probed";

bool wifiConnected = false;
bool apMode = false;
static uint8_t lastStaChannel = 1;   // last known 2.4 GHz channel of the router
static bool wifiEventHookInstalled = false;
static volatile int lastWifiRssi = 0;
static bool bambuPrinterStarted = false;
String localIP = "";
const byte DNS_PORT = 53;

void handleReboot();
void performOTAUpdate();
void connectWiFi();
void startCaptivePortal();
void updateLedStatus();
static void rememberStaChannel() {
  uint8_t ch = WiFi.channel();
  if (ch >= 1 && ch <= 14) lastStaChannel = ch;
}

// TigerTag HTTPS sync needs mbedTLS heap. Temporarily release the MQTT TLS
// client from the main loop while the background sync task talks to the API.
static volatile bool ttNetPauseRequest = false;
static volatile bool ttNetPaused = false;
static bool ttNetworkBusyHook(bool busy) {
  if (busy) {
    ttNetPauseRequest = true;
    uint32_t t0 = millis();
    while (!ttNetPaused && (uint32_t)(millis() - t0) < 3000) {
      vTaskDelay(pdMS_TO_TICKS(10));
    }
    return ttNetPaused;
  }
  ttNetPauseRequest = false;
  return true;
}

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.print(F("=== BambuTagger AMS v"));
  Serial.print(FIRMWARE_VERSION);
  Serial.println(F(" ==="));
  Serial.println(F("Multi-Spool NFC Tag Reader for Bambu Lab"));

  loadConfig(cfg);

  if (SPIFFS.begin(true)) {
    ttRuntimeBegin(&SPIFFS, "/tigertag");
    Serial.println(F("SPIFFS mounted - TigerTag cache ready"));
  } else {
    Serial.println(F("SPIFFS mount failed - using embedded TigerTag tables"));
  }
  ttRuntimeSetNetworkBusyHook(ttNetworkBusyHook);

  displayManager.begin(cfg.deviceName);
  Serial.println(F("TFT initialized"));
  displayManager.showBootScreen();
  displayManager.setLayout(cfg.layoutVertical);
  delay(2000);

  // Probe both I2C pin orientations and both BME280 addresses. The README /
  // PCB wiring uses SCL=GPIO21, SDA=GPIO22, which is swapped relative to the
  // ESP32 Wire default (SDA=21, SCL=22).
  bmeOk = false;
  {
    const int8_t sdaPins[2] = { 21, 22 };
    const int8_t sclPins[2] = { 22, 21 };
    bmeDiag[0] = '\0';
    for (int p = 0; p < 2; p++) {
      int sda = sdaPins[p], scl = sclPins[p];
      Wire.end();
      delay(5);
      pinMode(sda, INPUT_PULLUP);
      pinMode(scl, INPUT_PULLUP);
      delay(2);
      int sdaIdle = digitalRead(sda);
      int sclIdle = digitalRead(scl);
      Wire.begin(sda, scl);
      Wire.setClock(100000);
      Wire.setTimeOut(10);
      delay(5);
      char part[40];
      snprintf(part, sizeof(part), "%sS%d/%d L%d%d:", p ? " " : "", sda, scl, sdaIdle, sclIdle);
      strncat(bmeDiag, part, sizeof(bmeDiag) - strlen(bmeDiag) - 1);
      int ackCount = 0;
      for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() != 0) continue;
        char ab[12];
        snprintf(ab, sizeof(ab), "%s%02X", ackCount ? "," : "", addr);
        strncat(bmeDiag, ab, sizeof(bmeDiag) - strlen(bmeDiag) - 1);
        ackCount++;
        if (!bmeOk && (addr == 0x76 || addr == 0x77) && bme.begin(addr)) {
          bmeOk = true;
          bmeSda = sda;
          bmeScl = scl;
          bmeAddr = addr;
        }
      }
      if (ackCount == 0) strncat(bmeDiag, "-", sizeof(bmeDiag) - strlen(bmeDiag) - 1);
    }
  }
  if (bmeOk) {
    Serial.printf("BME280 sensor found SDA=%d SCL=%d addr=0x%02X\n", bmeSda, bmeScl, bmeAddr);
  } else {
    Serial.printf("BME280 not found (%s)\n", bmeDiag);
  }

  Serial.print(F("Device: "));
  Serial.println(cfg.deviceName);


  ledManager.begin();
  Preferences prefs;
  prefs.begin("led", false);
  uint8_t savedBrightness = prefs.getUChar("brightness", LED_BRIGHTNESS);
  prefs.end();

  ledManager.setBrightness(savedBrightness);

  ledManager.setAllLeds(LED_IDLE);
  ledManager.update();

  rfidManager.begin();
  Serial.println(F("RFID readers initialized"));

  connectWiFi();

  if (wifiConnected) {
    bambuPrinter.begin(cfg);
    bambuPrinterStarted = true;
  }

  webInterface.begin(cfg, &rfidManager, &bambuPrinter, handleReboot, performOTAUpdate);
  webInterface.updateStatus(wifiConnected, localIP.c_str(), false, false);
  if (wifiConnected) {
    Serial.println(F("Web server started on port 80"));
    Serial.println(localIP);
  } else {
    Serial.println(F("Web server started on AP 192.168.4.1"));
  }

  ledManager.setAllLeds(wifiConnected ? LED_WIFI_CONNECTED : LED_WIFI_DISCONNECTED);
  ledManager.update();

  Serial.println(F("Setup complete"));
}

void loop() {
  rfidManager.loop();
  webInterface.handleClient();
  ttRuntimeAutoTick(wifiConnected);
  yield();
  if (apMode) {
    dnsServer.processNextRequest();
  }
  static bool mqttPausedForSync = false;
  if (ttNetPauseRequest) {
    if (!mqttPausedForSync) {
      if (wifiConnected) bambuPrinter.releaseForSync();
      mqttPausedForSync = true;
      ttNetPaused = true;
    }
  } else {
    if (mqttPausedForSync) {
      if (wifiConnected) bambuPrinter.restoreAfterSync();
      mqttPausedForSync = false;
      ttNetPaused = false;
    }
    if (wifiConnected) {
      static unsigned long lastMqttLoop = 0;
      if (millis() - lastMqttLoop > 200) {
        lastMqttLoop = millis();
        bambuPrinter.update();
      }
    }
  }

  static unsigned long lastWifiCheck = 4100;
  static unsigned long wifiLostAt = 0;
  static unsigned long lastStaRetry = 0;
  static unsigned long lastLedUpdate = 0;
  static unsigned long lastDisplayUpdate = 0;
  static unsigned long lastMqttUpdate = 0;
  unsigned long now = millis();

  // WiFi supervision: detect STA drops, retry for 15 s, then open the
  // hotspot/captive portal while continuing background STA retries.
  if (now - lastWifiCheck >= 1000) {
    lastWifiCheck = now;
    wl_status_t st = WiFi.status();
    if (!apMode) {
      if (st == WL_CONNECTED) {
        wifiLostAt = 0;
        lastWifiRssi = WiFi.RSSI();
        rememberStaChannel();
        if (!wifiConnected) {
          wifiConnected = true;
          WiFi.setTxPower(WIFI_POWER_11dBm);
          localIP = WiFi.localIP().toString();
          Serial.print(F("WiFi connected! IP: "));
          Serial.println(localIP);
          if (!bambuPrinterStarted) {
            bambuPrinter.begin(cfg);
            bambuPrinterStarted = true;
          }
          if (MDNS.begin(cfg.deviceName)) {
            Serial.println(F("mDNS responder started"));
          }
          displayManager.showOtaProgress("WiFi Connected", localIP.c_str());
          ledManager.setAllLeds(LED_WIFI_CONNECTED);
          ledManager.update();
          webInterface.updateStatus(true, localIP.c_str(), bambuPrinter.isConnected(),
                                    (bambuPrinter.getState() == PRINTER_CONNECTED));
        }
      } else {
        if (wifiConnected || wifiLostAt == 0) {
          wifiConnected = false;
          localIP = "";
          if (wifiLostAt == 0) wifiLostAt = now ? now : 1;
          lastStaRetry = now;
          bambuPrinter.handleWifiLost();
          MDNS.end();
          webInterface.updateStatus(false, "", false, false);
          Serial.println(F("WiFi connection lost - retrying..."));
          ledManager.setAllLeds(LED_WIFI_DISCONNECTED);
          ledManager.update();
          displayManager.showOtaProgress("WiFi lost", "Reconnecting...");
        }
        if (wifiLostAt != 0 && (now - wifiLostAt) < 15000 && (now - lastStaRetry) >= 5000) {
          lastStaRetry = now;
          Serial.println(F("Retrying WiFi connection..."));
          WiFi.disconnect(false, false);
          WiFi.begin(cfg.wifiSSID, cfg.wifiPassword);
        }
        if (wifiLostAt != 0 && (now - wifiLostAt) >= 15000) {
          Serial.println(F("WiFi lost for 15s - starting hotspot fallback"));
          wifiLostAt = 0;
          startCaptivePortal();
          lastStaRetry = now;
        }
      }
    } else {
      // Hotspot is active: keep it running while retrying the saved STA.
      if (strlen(cfg.wifiSSID) > 0) {
        if (st == WL_CONNECTED) {
          rememberStaChannel();
          localIP = WiFi.localIP().toString();
          dnsServer.stop();
          WiFi.softAPdisconnect(true);
          WiFi.mode(WIFI_STA);
          WiFi.setSleep(false);
          apMode = false;
          wifiConnected = true;
          wifiLostAt = 0;
          lastStaRetry = now;
          WiFi.setSleep(WIFI_PS_NONE);
          WiFi.setTxPower(WIFI_POWER_11dBm);
          lastWifiRssi = WiFi.RSSI();
          Serial.print(F("WiFi connected (AP fallback)! IP: "));
          Serial.print(localIP);
          Serial.print(F(" ch="));
          Serial.print(lastStaChannel);
          Serial.print(F(" rssi="));
          Serial.println((int)lastWifiRssi);
          if (!bambuPrinterStarted) {
            bambuPrinter.begin(cfg);
            bambuPrinterStarted = true;
          }
          if (MDNS.begin(cfg.deviceName)) {
            Serial.println(F("mDNS responder started"));
          }
          displayManager.showOtaProgress("WiFi Connected", localIP.c_str());
          ledManager.setAllLeds(LED_WIFI_CONNECTED);
          ledManager.update();
          webInterface.updateStatus(true, localIP.c_str(), false, false);
        } else if (now - lastStaRetry >= 10000) {
          lastStaRetry = now;
          Serial.print(F("AP mode: retrying STA connection on ch="));
          Serial.println(lastStaChannel);
          if (WiFi.getMode() != WIFI_AP_STA) {
            WiFi.mode(WIFI_AP_STA);
            delay(50);
          }
          WiFi.setSleep(false);
          WiFi.disconnect(false, false);
          delay(20);
          // AP and STA share one radio; keep STA on the AP's channel so the
          // retry does not fail while the captive portal is active.
          WiFi.begin(cfg.wifiSSID, cfg.wifiPassword, lastStaChannel);
        }
      }
    }
  }

  static unsigned long lastBmeRead = 0;
  if (bmeOk && now - lastBmeRead > 5000) {
    lastBmeRead = now;
    bmeTemp = bme.readTemperature();
    bmeHumidity = bme.readHumidity();
  }

  static unsigned long lastBmeSend = 0;
  if (bmeOk && now - lastBmeSend > 60000) {
    lastBmeSend = now;
    bambuPrinter.sendBmeData(bmeTemp, bmeHumidity);
  }

  if (now - lastLedUpdate > 200) {
    lastLedUpdate = now;
    updateLedStatus();
    ledManager.update();
  }

  if (now - lastDisplayUpdate > 2000) {
    lastDisplayUpdate = now;
    SpoolInfo displaySlots[NUM_SLOTS];
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
      rfidManager.getSpoolInfo(i, displaySlots[i]);
    }
    bool mqttOk = bambuPrinter.isConnected();
    webInterface.updateStatus(wifiConnected, localIP.c_str(), mqttOk,
                              (bambuPrinter.getState() == PRINTER_CONNECTED));
    if (!apMode) {
      displayManager.update(displaySlots, wifiConnected, mqttOk,
                            &bambuPrinter, cfg.amsUnit, bmeTemp, bmeHumidity);
    }
  }

  if (now - lastMqttUpdate > (cfg.mqttUpdateIntervalMs > 0 ? cfg.mqttUpdateIntervalMs : 5000)) {
    lastMqttUpdate = now;
    if (wifiConnected) {
      bool mqttOk = bambuPrinter.isConnected();
      webInterface.updateStatus(wifiConnected, localIP.c_str(), mqttOk,
                                (bambuPrinter.getState() == PRINTER_CONNECTED));

      if (cfg.mqttEnabled && mqttOk) {
        for (uint8_t i = 0; i < NUM_SLOTS; i++) {
          SpoolInfo info;
          if (rfidManager.getSpoolInfo(i, info) && info.present && info.tagReadSuccess) {
            bambuPrinter.sendSpoolData(i, info);
          }
        }
      }
    }
  }
}

void connectWiFi() {
  if (!wifiEventHookInstalled) {
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
      if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        uint8_t reason = info.wifi_sta_disconnected.reason;
        Serial.printf("WiFi STA disconnected: reason=%u (%s) rssi=%d\n", reason,
                      WiFi.disconnectReasonName((wifi_err_reason_t)reason), (int)lastWifiRssi);
      }
    });
    wifiEventHookInstalled = true;
  }
  if (strlen(cfg.wifiSSID) == 0) {
    Serial.println(F("No WiFi credentials configured - starting AP"));
    wifiConnected = false;
    startCaptivePortal();
    return;
  }

  Serial.print(F("Connecting to WiFi: "));
  Serial.println(cfg.wifiSSID);

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.setHostname(cfg.deviceName);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(cfg.wifiSSID, cfg.wifiPassword);

  ledManager.setAllLeds(LED_WIFI_DISCONNECTED);
  ledManager.update();

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    apMode = false;
    rememberStaChannel();
    localIP = WiFi.localIP().toString();
    WiFi.setSleep(WIFI_PS_NONE);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    lastWifiRssi = WiFi.RSSI();
    Serial.print(F("Connected! IP: "));
    Serial.print(localIP);
    Serial.print(F(" ch="));
    Serial.print(lastStaChannel);
    Serial.print(F(" rssi="));
    Serial.println((int)lastWifiRssi);
    displayManager.showOtaProgress("WiFi Connected", localIP.c_str());

    if (MDNS.begin(cfg.deviceName)) {
      Serial.println(F("mDNS responder started"));
    }
  } else {
    wifiConnected = false;
    Serial.println(F("WiFi connection failed - starting AP"));
    startCaptivePortal();
  }
}

void startCaptivePortal() {
  apMode = true;
  wifiConnected = false;
  MDNS.end();
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false, false);
  bool wantStaRetry = strlen(cfg.wifiSSID) > 0;
  WiFi.mode(wantStaRetry ? WIFI_AP_STA : WIFI_AP);
  WiFi.setSleep(false);
  delay(100);

  IPAddress apIP(192, 168, 4, 1);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  bool ok = WiFi.softAP(cfg.deviceName, AP_PASSWORD, lastStaChannel, 0, 4);
  delay(100);
  localIP = "192.168.4.1";

  dnsServer.start(DNS_PORT, "*", apIP);

  Serial.print(F("AP start: "));
  Serial.print(ok ? F("OK") : F("FAILED"));
  Serial.print(F(" SSID="));
  Serial.print(cfg.deviceName);
  Serial.print(F(" (WPA2, password "));
  Serial.print(F(AP_PASSWORD));
  Serial.print(F(", ch="));
  Serial.print(lastStaChannel);
  Serial.println(F(")"));
  Serial.println(F("Connect and visit http://192.168.4.1"));

  // Kick off the first STA attempt right away instead of waiting for the next
  // periodic retry; run it on the AP's channel so AP+STA can share the radio.
  if (wantStaRetry) {
    WiFi.disconnect(false, false);
    delay(20);
    WiFi.begin(cfg.wifiSSID, cfg.wifiPassword, lastStaChannel);
  }

  webInterface.updateStatus(false, localIP.c_str(), false, false);

  char apMsg1[32];
  char apMsg2[32];
  char apMsg3[32];
  snprintf(apMsg1, sizeof(apMsg1), "WiFi: %s", cfg.deviceName);
  snprintf(apMsg2, sizeof(apMsg2), "IP: 192.168.4.1");
  snprintf(apMsg3, sizeof(apMsg3), "PW: %s", AP_PASSWORD);
  displayManager.showOtaProgress(apMsg1, apMsg2, apMsg3);
}

static uint8_t hexToByte(const char* hex) {
  uint8_t val = 0;
  for (uint8_t i = 0; i < 2; i++) {
    char c = hex[i];
    val <<= 4;
    if (c >= '0' && c <= '9') val |= (c - '0');
    else if (c >= 'A' && c <= 'F') val |= (c - 'A' + 10);
    else if (c >= 'a' && c <= 'f') val |= (c - 'a' + 10);
  }
  return val;
}

void updateLedStatus() {
  uint8_t amsUnit = cfg.amsUnit;
  for (uint8_t i = 0; i < NUM_SLOTS; i++) {
    if (!wifiConnected && !apMode) {
      ledManager.setSlotLed(i, LED_WIFI_DISCONNECTED);
    } else if (apMode) {
      ledManager.setSlotLed(i, LED_IDLE);
    } else if (bambuPrinter.isAmsDetected(amsUnit)) {
      const char* col = bambuPrinter.getAmsTrayColor(amsUnit, i);
      if (col && col[0]) {
        uint8_t r = hexToByte(col);
        uint8_t g = hexToByte(col + 2);
        uint8_t b = hexToByte(col + 4);
        ledManager.setSlotColor(i, r, g, b);
      } else {
        ledManager.setSlotLed(i, LED_IDLE);
      }
    } else {
      ledManager.setSlotLed(i, LED_IDLE);
    }
  }
}

void handleReboot() {
  Serial.println(F("Reboot requested via web..."));
  delay(500);
  ESP.restart();
}

void performOTAUpdate() {
  static bool otaRunning = false;
  if (otaRunning) return;
  otaRunning = true;
  // Free the MQTT/TLS client heap before the OTA TLS session.
  bambuPrinter.handleWifiLost();
  displayManager.showOtaProgress("OTA Update", "Checking version...");

  String tag;

  {
    // Get latest tag via redirect — no API, no rate limits, no JSON
    WiFiClientSecure client;  // ← add this
    HTTPClient http;          // ← add this
    client.setInsecure();
    client.setTimeout(15000);
    client.setHandshakeTimeout(30);
    http.setConnectTimeout(15000);
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.begin(client, String("https://github.com/") + OTA_REPO + "/releases/latest");
    http.addHeader("User-Agent", String("BambuTagger-AMS/") + FIRMWARE_VERSION);
    const char* hdrs[] = { "Location" };
    http.collectHeaders(hdrs, 1);

    int code = http.GET();
    String latest = "";
    if ((code == 301 || code == 302) && http.hasHeader("Location")) {
      String loc = http.header("Location");
      int tagIdx = loc.lastIndexOf("/tag/");
      if (tagIdx >= 0) latest = loc.substring(tagIdx + 5);
    }
    http.end();

    if (latest.isEmpty()) {
      displayManager.showOtaProgress("OTA Update", "", "No release found");
      otaRunning = false;
      delay(3000);
      return;
    }

    // Version check
    tag = latest;
    const char* r = latest.c_str();
    if (r[0] == 'v' || r[0] == 'V') r++;
    const char* l = FIRMWARE_VERSION;
    if (l[0] == 'v' || l[0] == 'V') l++;
    int rMaj = 0, rMin = 0, rPat = 0, lMaj = 0, lMin = 0, lPat = 0;
    sscanf(r, "%d.%d.%d", &rMaj, &rMin, &rPat);
    sscanf(l, "%d.%d.%d", &lMaj, &lMin, &lPat);
    if (rMaj * 10000 + rMin * 100 + rPat <= lMaj * 10000 + lMin * 100 + lPat) {
      displayManager.showOtaProgress("OTA Update", "", "Already up to date");
      otaRunning = false;
      delay(3000);
      return;
    }

    // The asset URL is resolved below: primary is BambuTagger-AMS.bin;
    // older releases used firmware.bin as a fallback.
    Serial.printf("[OTA] tag: %s\n", latest.c_str());
  }

  if (!tag.length()) {
    displayManager.showOtaProgress("OTA Update", "", "No .bin found");
    otaRunning = false;
    delay(3000);
    return;
  }

  String assetBase = String("https://github.com/") + OTA_REPO + "/releases/download/" + tag + "/";
  static const char* candidates[] = { "BambuTagger-AMS.bin", "firmware.bin" };
  String lastErr = "No .bin found";

  for (int ci = 0; ci < 2; ci++) {
    String candidate = assetBase + candidates[ci];
    Serial.printf("[OTA] trying asset: %s\n", candidate.c_str());
    displayManager.showOtaProgress("OTA Update", tag.c_str(), "Connecting...");

    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(15000);
    client.setHandshakeTimeout(30);

    HTTPClient http;
    http.setConnectTimeout(15000);
    http.setTimeout(30000);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    if (!http.begin(client, candidate)) {
      lastErr = "begin failed";
      http.end();
      continue;
    }
    http.addHeader("User-Agent", String("BambuTagger-AMS/") + FIRMWARE_VERSION);
    http.addHeader("Accept", "application/octet-stream");

    int code = http.GET();
    Serial.printf("[OTA] HTTP %d\n", code);
    if (code != 200) {
      lastErr = String("HTTP ") + code;
      http.end();
      continue;  // e.g. primary BambuTagger-AMS.bin missing -> legacy firmware.bin
    }

    int contentLen = http.getSize();
    Serial.printf("[OTA] Content-Length: %d\n", contentLen);
    if (contentLen <= 0) {
      lastErr = "no content length";
      http.end();
      break;
    }

    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    esp_ota_handle_t otaHandle = 0;
    if (!part || esp_ota_begin(part, contentLen, &otaHandle) != ESP_OK) {
      lastErr = "OTA begin failed";
      http.end();
      break;
    }

    displayManager.showOtaProgress("OTA Update", tag.c_str(), "Downloading...", 0);
    NetworkClient* stream = http.getStreamPtr();
    uint8_t buf[2048];
    int written = 0, lastPct = -1;
    unsigned long lastData = millis();
    bool readErr = false;

    while (written < contentLen) {
      if (!stream) { lastErr = "no stream"; readErr = true; break; }
      int avail = stream->available();
      if (avail > 0) {
        lastData = millis();
        int rd = stream->read(buf, (int)min(avail, (int)sizeof(buf)));
        if (rd > 0) {
          if (esp_ota_write(otaHandle, buf, rd) != ESP_OK) {
            lastErr = "flash write failed";
            readErr = true;
            break;
          }
          written += rd;
          int pct = (int)((int64_t)written * 100 / contentLen);
          if (pct > 99) pct = 99;
          if (pct != lastPct) {
            lastPct = pct;
            Serial.printf("[OTA] progress: %d / %d\n", written, contentLen);
            displayManager.showOtaProgress("OTA Update", tag.c_str(), "Downloading...", pct);
            yield();
          }
        }
      } else if (!stream->connected()) {
        if (written < contentLen) {
          lastErr = "connection closed";
          readErr = true;
        }
        break;
      } else if (millis() - lastData > 30000) {
        lastErr = "download stalled";
        readErr = true;
        break;
      } else {
        delay(1);
      }
    }
    http.end();

    if (!readErr && written == contentLen) {
      esp_err_t err = esp_ota_end(otaHandle);
      if (err == ESP_OK) err = esp_ota_set_boot_partition(part);
      if (err == ESP_OK) {
        displayManager.showOtaProgress("OTA Update", "", "Update OK", 100);
        otaRunning = false;
        delay(2000);
        ESP.restart();
        return;
      }
      Serial.printf("[OTA] finalize error: 0x%x\n", err);
      lastErr = "finalize failed";
    } else {
      esp_ota_abort(otaHandle);
      if (lastErr == "No .bin found") lastErr = "download failed";
    }
    Serial.printf("[OTA] %s (written %d/%d)\n", lastErr.c_str(), written, contentLen);
    break;  // asset existed; don't retry legacy after a failed download
  }

  Serial.printf("[OTA] failed: %s\n", lastErr.c_str());
  displayManager.showOtaProgress("OTA Update", lastErr.c_str(), "OTA failed");
  otaRunning = false;
  delay(3000);
}
