#include <functional>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include "web_server.h"
#include "web_assets.h"
#include "tigertag_runtime.h"
#include "display/display_manager.h"

extern float bmeTemp;
extern float bmeHumidity;
extern bool bmeOk;
extern int8_t bmeSda;
extern int8_t bmeScl;
extern uint8_t bmeAddr;
extern char bmeDiag[128];
extern bool apMode;
extern DisplayManager displayManager;

// ── Local firmware upload (/api/ota/upload, multipart field "firmware") ──
static bool     otaUpActive  = false;
static bool     otaUpOk      = false;
static uint32_t otaUpSize    = 0;
static int      otaUpLastPct = -1;
static String   otaUpError;

void WebInterface::handleOtaUpload() {
  HTTPUpload &up = server->upload();
  if (up.status == UPLOAD_FILE_START) {
    otaUpOk = false; otaUpSize = 0; otaUpLastPct = -1; otaUpError = "";
    otaUpActive = true;
    displayManager.showOtaProgress("OTA Update", "Web Upload", "Firmware empfangen...", 0);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      otaUpError = String("begin: ") + Update.errorString();
      otaUpActive = false;
      displayManager.showOtaProgress("OTA Failed!", otaUpError.c_str(), "", 0);
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!otaUpActive) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      otaUpError = String("write: ") + Update.errorString();
      Update.abort();
      otaUpActive = false;
      displayManager.showOtaProgress("OTA Failed!", otaUpError.c_str(), "", 0);
      return;
    }
    otaUpSize += up.currentSize;
    if (up.totalSize > 0) {
      int pct = (int)(((uint64_t)otaUpSize * 100ULL) / up.totalSize);
      if (pct > 99) pct = 99;
      if (pct != otaUpLastPct && (pct % 5 == 0 || otaUpLastPct < 0)) {
        otaUpLastPct = pct;
        char buf[24];
        snprintf(buf, sizeof(buf), "%d%%", pct);
        displayManager.showOtaProgress("OTA Update", "Web Upload", buf, pct);
      }
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (!otaUpActive) return;
    if (up.totalSize > 0) otaUpSize = up.totalSize;
    if (Update.end(true)) {
      otaUpOk = true;
      otaUpActive = false;
      displayManager.showOtaProgress("Update OK", "Rebooting...", "", 100);
    } else {
      otaUpError = String("end: ") + Update.errorString();
      otaUpActive = false;
      displayManager.showOtaProgress("OTA Failed!", otaUpError.c_str(), "", 0);
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (otaUpActive) { Update.abort(); otaUpActive = false; }
    otaUpError = "Upload abgebrochen";
    displayManager.showOtaProgress("OTA Failed!", "Upload aborted", "", 0);
  }
  delay(1);
}

void WebInterface::handleOtaUploadDone() {
  DynamicJsonDocument doc(256);
  if (otaUpOk) {
    doc["ok"] = true;
    doc["reboot"] = true;
    doc["size"] = otaUpSize;
    sendJsonResponse(doc, 200);
    rebootAt = millis() + 1500;
  } else {
    doc["ok"] = false;
    doc["error"] = otaUpError.length() ? otaUpError : String("Keine Firmware-Datei empfangen");
    sendJsonResponse(doc, 400);
  }
}

// ── helpers ─────────────────────────────────────────────────────────────────

static String trimCopy(const String &s) {
  int a = 0, b = (int)s.length();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
  return s.substring(a, b);
}

static bool validIpv4(const String &raw) {
  String s = trimCopy(raw);
  int parts = 0, val = 0, digits = 0;
  for (unsigned int i = 0; i <= s.length(); i++) {
    char c = i < s.length() ? s[i] : '.';
    if (c >= '0' && c <= '9') {
      val = val * 10 + (c - '0');
      digits++;
      if (digits > 3 || val > 255) return false;
    } else if (c == '.') {
      if (digits == 0) return false;
      parts++;
      val = 0;
      digits = 0;
    } else {
      return false;
    }
  }
  return parts == 4;
}

static bool validDeviceName(const String &raw) {
  String s = trimCopy(raw);
  size_t n = s.length();
  if (n < 3 || n > 31) return false;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return true;
}

static bool validSerialStr(const String &raw) {
  String s = trimCopy(raw);
  size_t n = s.length();
  if (n < 3 || n > 31) return false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    if (!ok) return false;
  }
  return true;
}

static uint8_t readLedBrightness() {
  Preferences prefs;
  prefs.begin("led", true);
  uint8_t b = prefs.getUChar("brightness", LED_BRIGHTNESS);
  prefs.end();
  return b;
}

// ── lifecycle ───────────────────────────────────────────────────────────────

void WebInterface::begin(SystemConfig& cfg, RfidManager* rfid, BambuPrinter* printer,
                         void (*rebootCallback)(void), void (*otaCallback)(void)) {
  config = &cfg;
  rfidManager = rfid;
  bambuPrinter = printer;
  rebootFn = rebootCallback;
  otaFn = otaCallback;
  rebootAt = 0;

  server = new WebServer(80);
  setupRoutes();
  server->begin();
  wifiStatus = false;
  mqttStatus = false;
  printerOnlineStatus = false;
}

void WebInterface::setupRoutes() {
  server->on("/", HTTP_GET, std::bind(&WebInterface::handleRoot, this));
  server->on("/api/meta", HTTP_GET, std::bind(&WebInterface::handleMeta, this));
  server->on("/api/status", HTTP_GET, std::bind(&WebInterface::handleStatus, this));
  server->on("/api/tigertag", HTTP_GET, std::bind(&WebInterface::handleTigerTagGet, this));
  server->on("/api/tigertag/sync", HTTP_POST, std::bind(&WebInterface::handleTigerTagSync, this));
  server->on("/api/ams", HTTP_GET, std::bind(&WebInterface::handleAmsStatus, this));
  server->on("/api/config", HTTP_GET, std::bind(&WebInterface::handleConfigGet, this));
  server->on("/api/config", HTTP_POST, std::bind(&WebInterface::handleConfigPost, this));
  server->on("/api/scan", HTTP_POST, std::bind(&WebInterface::handleScan, this));
  server->on("/api/send", HTTP_POST, std::bind(&WebInterface::handleSend, this));
  server->on("/api/sync", HTTP_POST, std::bind(&WebInterface::handleSync, this));
  server->on("/api/ota", HTTP_POST, std::bind(&WebInterface::handleOta, this));
  server->on("/api/ota-check", HTTP_GET, std::bind(&WebInterface::handleOtaCheck, this));
  server->on("/api/ota/upload", HTTP_POST, std::bind(&WebInterface::handleOtaUploadDone, this),
             std::bind(&WebInterface::handleOtaUpload, this));
  server->on("/api/ams-get-rfid", HTTP_POST, std::bind(&WebInterface::handleAmsGetRfid, this));
  server->on("/api/version", HTTP_GET, std::bind(&WebInterface::handleVersion, this));
  server->on("/api/led/brightness", HTTP_GET, std::bind(&WebInterface::handleLedGet, this));
  server->on("/api/led/brightness", HTTP_POST, std::bind(&WebInterface::handleLedPost, this));
  server->on("/api/system/reboot", HTTP_POST, std::bind(&WebInterface::handleReboot, this));
  server->on("/api/system/reset", HTTP_POST, std::bind(&WebInterface::handleReset, this));
  server->onNotFound(std::bind(&WebInterface::handleNotFound, this));
}

void WebInterface::handleClient() {
  if (server) server->handleClient();
  if (rebootAt != 0 && (int32_t)(millis() - rebootAt) >= 0) {
    rebootAt = 0;
    delay(60);
    if (rebootFn) rebootFn();
    else ESP.restart();
  }
}

void WebInterface::updateStatus(bool wifiConnected, const char* ip,
                                bool mqttConnected, bool printerOnline) {
  wifiStatus = wifiConnected;
  ipAddress = ip ? String(ip) : "";
  mqttStatus = mqttConnected;
  printerOnlineStatus = printerOnline;
}

// ── HTTP helpers ────────────────────────────────────────────────────────────

void WebInterface::addCommonHeaders() {
  server->sendHeader("Access-Control-Allow-Origin", "*");
  server->sendHeader("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
  server->sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void WebInterface::sendJsonResponse(JsonDocument& doc, int code) {
  String response;
  serializeJson(doc, response);
  addCommonHeaders();
  server->sendHeader("Cache-Control", "no-store");
  server->send(code, "application/json; charset=utf-8", response);
}

void WebInterface::sendError(int code, const char* error) {
  DynamicJsonDocument doc(160);
  doc["error"] = error ? error : "Fehler";
  sendJsonResponse(doc, code);
}

void WebInterface::serveAsset(const char* path) {
  const WebAsset* asset = webAssetFind(path);
  if (!asset) asset = webAssetFind("/");
  if (!asset) {
    sendError(404, "Asset nicht gefunden");
    return;
  }
  addCommonHeaders();
  server->sendHeader("Content-Encoding", "gzip");
  server->sendHeader("Vary", "Accept-Encoding");
  server->sendHeader("Cache-Control", "no-cache");
  server->send_P(200, asset->content_type, (const char*)asset->data, asset->length);
}

// ── static routes / SPA fallback ────────────────────────────────────────────

void WebInterface::handleRoot() {
  serveAsset("/");
}

void WebInterface::handleNotFound() {
  String uri = server->uri();
  if (server->method() == HTTP_OPTIONS) {
    addCommonHeaders();
    server->send(204, "text/plain", "");
    return;
  }
  if (uri.startsWith("/api/")) {
    sendError(404, "Unbekannter API-Endpunkt");
    return;
  }
  if (server->method() != HTTP_GET && server->method() != HTTP_HEAD) {
    addCommonHeaders();
    server->send(405, "text/plain", "Method Not Allowed");
    return;
  }
  const WebAsset* asset = webAssetFind(uri.c_str());
  if (asset) {
    serveAsset(uri.c_str());
    return;
  }
  int slash = uri.lastIndexOf('/');
  String last = slash >= 0 ? uri.substring(slash + 1) : uri;
  if (last.indexOf('.') >= 0) {
    addCommonHeaders();
    server->send(404, "text/plain", "Not found");
    return;
  }
  serveAsset("/");
}

// ── JSON builders ───────────────────────────────────────────────────────────

void WebInterface::addMetaJson(JsonObject o) {
  // ESP.getSketchSize() reads the whole sketch from flash (~500 ms). The
  // firmware size is static, so compute it once and cache it.
  static uint32_t cachedFlashUsed = 0;
  static uint32_t cachedFlashTotal = 0;
  if (cachedFlashUsed == 0) {
    cachedFlashUsed = (uint32_t)ESP.getSketchSize();
    cachedFlashTotal = cachedFlashUsed + (uint32_t)ESP.getFreeSketchSpace();
  }
  o["name"] = "BambuTagger-AMS-C";
  o["version"] = FIRMWARE_VERSION;
  o["repo"] = OTA_REPO;
  o["build"] = String(__DATE__) + " " + __TIME__;
  o["chip"] = String(ESP.getChipModel()) + " rev " + String((int)ESP.getChipRevision());
  o["mac"] = WiFi.macAddress();
  o["uptimeSec"] = (uint32_t)(millis() / 1000UL);
  o["heapFree"] = (uint32_t)ESP.getFreeHeap();
  o["heapTotal"] = (uint32_t)ESP.getHeapSize();
  o["maxAlloc"] = (uint32_t)ESP.getMaxAllocHeap();
  o["psramFree"] = (uint32_t)ESP.getFreePsram();
  o["psramTotal"] = (uint32_t)ESP.getPsramSize();
  o["flashUsed"] = cachedFlashUsed;
  o["flashTotal"] = cachedFlashTotal;
}

void WebInterface::addConfigJson(JsonObject root, uint8_t ledBrightness) {
  JsonObject p = root.createNestedObject("printer");
  p["ip"] = config->printerIP;
  p["port"] = config->printerPort;
  p["serial"] = config->printerSerial;
  p["amsUnit"] = config->amsUnit;
  p["accessCodeSet"] = config->printerAccessCode[0] != '\0';
  p["mqttEnabled"] = config->mqttEnabled;
  p["mqttUseTLS"] = config->mqttUseTLS;
  p["mqttIntervalMs"] = config->mqttUpdateIntervalMs;

  JsonObject w = root.createNestedObject("wifi");
  w["ssid"] = config->wifiSSID;
  w["passSet"] = config->wifiPassword[0] != '\0';
  w["deviceName"] = config->deviceName;

  JsonObject d = root.createNestedObject("display");
  d["layoutVertical"] = config->layoutVertical;

  JsonObject l = root.createNestedObject("led");
  l["brightness"] = ledBrightness;
}

void WebInterface::handleMeta() {
  DynamicJsonDocument doc(512);
  JsonObject o = doc.to<JsonObject>();
  addMetaJson(o);
  sendJsonResponse(doc);
}

static void addTigerTagRuntimeJson(JsonObject root) {
  TtRuntimeStatus st;
  ttRuntimeGetStatus(&st);
  root["syncing"] = st.syncing;
  root["state"] = (int)st.state;
  root["message"] = st.message;
  root["diag"] = st.diag;
  root["loadedMask"] = st.loadedMask;
  static const char* const names[TT_RT_DATASET_COUNT] = {
    "versions", "types", "brands", "diameters", "materials", "aspects", "units"
  };
  JsonObject loaded = root.createNestedObject("loaded");
  JsonObject counts = root.createNestedObject("counts");
  JsonObject total  = root.createNestedObject("total");
  for (int i = 0; i < TT_RT_DATASET_COUNT; i++) {
    loaded[names[i]] = (st.loadedMask & (1u << i)) != 0;
    counts[names[i]] = st.counts[i];
    total[names[i]]  = st.totalCounts[i];
  }
}

void WebInterface::handleTigerTagGet() {
  DynamicJsonDocument doc(2048);
  JsonObject root = doc.to<JsonObject>();
  addTigerTagRuntimeJson(root);
  sendJsonResponse(doc);
}

void WebInterface::handleTigerTagSync() {
  bool started = ttRuntimeSyncStart();
  TtRuntimeStatus st;
  ttRuntimeGetStatus(&st);
  bool ok = started || st.syncing;
  DynamicJsonDocument doc(1024);
  doc["ok"] = ok;
  doc["syncing"] = st.syncing;
  doc["message"] = st.message;
  if (!ok) doc["error"] = "Synchronisierung konnte nicht gestartet werden.";
  sendJsonResponse(doc, ok ? 200 : 409);
}

void WebInterface::handleStatus() {
  // Static document avoids heap-allocation failures under fragmented heap
  // (which previously produced an empty "{}" status response).
  static StaticJsonDocument<8192> doc;
  doc.clear();
  JsonObject meta = doc.createNestedObject("meta");
  addMetaJson(meta);

  doc["wifiConnected"] = wifiStatus;
  doc["apMode"] = apMode;
  doc["ipAddress"] = ipAddress;
  doc["deviceName"] = config->deviceName;
  doc["mqttConnected"] = mqttStatus;
  doc["printerOnline"] = printerOnlineStatus;
  doc["mqttEnabled"] = config->mqttEnabled;
  doc["bmeOk"] = bmeOk;
  doc["bmeSda"] = bmeSda;
  doc["bmeScl"] = bmeScl;
  doc["bmeAddr"] = bmeAddr;
  doc["bmeDiag"] = bmeDiag;
  if (bmeOk) {
    doc["temperature"] = bmeTemp;
    doc["humidity"] = bmeHumidity;
  }
  JsonObject ttRuntime = doc.createNestedObject("tigertag");
  addTigerTagRuntimeJson(ttRuntime);

  JsonObject amsInfo = doc.createNestedObject("detectedAms");
  amsInfo["bits"] = bambuPrinter ? bambuPrinter->getAmsExistBits() : 0;
  amsInfo["count"] = bambuPrinter ? bambuPrinter->getDetectedAmsCount() : 0;
  JsonArray amsList = amsInfo.createNestedArray("units");
  if (bambuPrinter) {
    for (uint8_t a = 0; a < 4; a++) {
      JsonObject unit = amsList.createNestedObject();
      unit["id"] = a;
      unit["label"] = (const char*)(a == 0 ? "A" : a == 1 ? "B" : a == 2 ? "C" : "D");
      unit["connected"] = bambuPrinter->isAmsDetected(a);
      unit["fwVer"] = bambuPrinter->getAmsFwVer(a);
      unit["productName"] = bambuPrinter->getAmsProductName(a);
      unit["serial"] = bambuPrinter->getAmsSerial(a);
      unit["temperature"] = bambuPrinter->getAmsTemperature(a);
      unit["humidity"] = bambuPrinter->getAmsHumidity(a);
      JsonArray trays = unit.createNestedArray("trays");
      for (uint8_t t = 0; t < 4; t++) {
        JsonObject tray = trays.createNestedObject();
        tray["trayId"] = t;
        tray["material"] = bambuPrinter->getAmsTrayMaterial(a, t);
        tray["trayType"] = bambuPrinter->getAmsTrayType(a, t);
        tray["color"] = bambuPrinter->getAmsTrayColor(a, t);
        tray["remain"] = bambuPrinter->getAmsTrayRemain(a, t);
        SpoolInfo tagInfo;
        if (rfidManager->getSpoolInfo(t, tagInfo) && tagInfo.present) {
          tray["sub"] = tagInfo.detailedType;
          if (a == config->amsUnit) {
            tray["remainingGrams"] = tagInfo.remainingGrams;
            tray["totalGrams"] = tagInfo.totalGrams;
          }
        }
      }
    }
  }
  amsInfo["configuredUnit"] = config->amsUnit;

  JsonArray slots = doc.createNestedArray("slots");
  for (uint8_t i = 0; i < NUM_SLOTS; i++) {
    SpoolInfo info;
    bool present = rfidManager->getSpoolInfo(i, info);
    JsonObject slot = slots.createNestedObject();
    slot["slot"] = i;
    slot["present"] = present || info.present;
    slot["uid"] = info.uid;
    slot["materialType"] = info.materialType;
    slot["detailedType"] = info.detailedType;
    slot["color"] = info.color;
    slot["colorHex"] = info.colorHex;
    slot["remainingGrams"] = info.remainingGrams;
    slot["totalGrams"] = info.totalGrams;
    slot["nozzleTempMin"] = info.nozzleTempMin;
    slot["nozzleTempMax"] = info.nozzleTempMax;
    slot["batchNumber"] = info.batchNumber;
    slot["manufacturer"] = info.manufacturer;
    slot["tagReadSuccess"] = info.tagReadSuccess;
    // TigerTag extended fields
    slot["productId"] = info.productId;
    slot["idType"] = info.ttIdType;
    slot["typeLabel"] = info.ttTypeLabel;
    slot["colorAlpha"] = info.ttColorAlpha;
    slot["color2Hex"] = info.color2Hex;
    slot["color3Hex"] = info.color3Hex;
    slot["aspects"] = info.aspects;
    slot["tagIndex"] = info.ttTagIndex;
    slot["tagCount"] = info.ttTagCount;
    slot["twinTimestamp"] = info.twinTimestamp;
    slot["transmissionDistanceRaw"] = info.transmissionDistanceRaw;
    slot["transmissionDistance"] = info.transmissionDistanceRaw / 10.0f;
    slot["measureUnit"] = info.measureUnit[0] ? info.measureUnit : "g";
    slot["customMessage"] = info.customMessage;
    slot["diameterMm"] = info.diameterMm;
    slot["signatureStatus"] = ttSigStatusName(info.ttSigStatus);
  }

  JsonArray printerSlots = doc.createNestedArray("printerSlots");
  if (bambuPrinter) {
    uint8_t amsUnit = config->amsUnit;
    bool amsConnected = bambuPrinter->isAmsDetected(amsUnit);
    for (uint8_t t = 0; t < 4; t++) {
      JsonObject ps = printerSlots.createNestedObject();
      ps["slot"] = t;
      const char* ttype = bambuPrinter->getAmsTrayType(amsUnit, t);
      ps["trayType"] = ttype;
      ps["material"] = bambuPrinter->getAmsTrayMaterial(amsUnit, t);
      ps["color"] = bambuPrinter->getAmsTrayColor(amsUnit, t);
      ps["remain"] = bambuPrinter->getAmsTrayRemain(amsUnit, t);
      ps["hasSpool"] = (ttype && ttype[0] != '\0');
      ps["amsConnected"] = amsConnected;
      SpoolInfo psInfo;
      if (rfidManager->getSpoolInfo(t, psInfo) && psInfo.present) {
        ps["remainingGrams"] = psInfo.remainingGrams;
        ps["totalGrams"] = psInfo.totalGrams;
      }
    }
  }

  JsonObject ota = doc.createNestedObject("ota");
  ota["active"] = false;
  ota["progress"] = 0;
  ota["error"] = "";

  sendJsonResponse(doc);
}

void WebInterface::handleAmsStatus() {
  DynamicJsonDocument doc(512);
  doc["configuredUnit"] = config->amsUnit;
  doc["configuredLabel"] = (const char*)(config->amsUnit == 0 ? "A" : config->amsUnit == 1 ? "B"
                                                                    : config->amsUnit == 2 ? "C" : "D");
  doc["detected"] = bambuPrinter ? bambuPrinter->isAmsDetected(config->amsUnit) : false;
  doc["existBits"] = bambuPrinter ? bambuPrinter->getAmsExistBits() : 0;
  doc["count"] = bambuPrinter ? bambuPrinter->getDetectedAmsCount() : 0;

  JsonArray units = doc.createNestedArray("units");
  if (bambuPrinter) {
    const char* labels[] = {"A", "B", "C", "D"};
    for (uint8_t a = 0; a < 4; a++) {
      JsonObject unit = units.createNestedObject();
      unit["id"] = a;
      unit["label"] = labels[a];
      unit["connected"] = bambuPrinter->isAmsDetected(a);
    }
  }
  sendJsonResponse(doc);
}

void WebInterface::handleConfigGet() {
  DynamicJsonDocument doc(1024);
  addConfigJson(doc.to<JsonObject>(), readLedBrightness());
  sendJsonResponse(doc);
}

void WebInterface::handleConfigPost() {
  if (!server->hasArg("plain")) return sendError(400, "Leerer Request-Body");
  DynamicJsonDocument postDoc(1536);
  DeserializationError err = deserializeJson(postDoc, server->arg("plain"));
  if (err) return sendError(400, "Ungültiges JSON");
  if (!postDoc.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  SystemConfig next = *config;
  bool changed = false;

  if (postDoc.containsKey("printer") && postDoc["printer"].is<JsonObject>()) {
    JsonObject p = postDoc["printer"].as<JsonObject>();
    if (p.containsKey("ip")) {
      String ip = trimCopy(String(p["ip"] | ""));
      if (!validIpv4(ip)) return sendError(400, "Ungültige Drucker-IP-Adresse (IPv4 erwartet, z. B. 192.168.1.50).");
      if (strcmp(next.printerIP, ip.c_str()) != 0) { strlcpy(next.printerIP, ip.c_str(), sizeof(next.printerIP)); changed = true; }
    }
    if (p.containsKey("port")) {
      int port = p["port"] | (int)next.printerPort;
      if (port < 1 || port > 65535) return sendError(400, "Ungültiger Port (1–65535).");
      if (next.printerPort != (uint16_t)port) { next.printerPort = (uint16_t)port; changed = true; }
    }
    if (p.containsKey("serial")) {
      String serial = trimCopy(String(p["serial"] | ""));
      serial.toUpperCase();
      if (serial.length() > 0 && !validSerialStr(serial)) return sendError(400, "Ungültige Seriennummer (3–31 Zeichen, nur Buchstaben und Ziffern).");
      if (serial.length() > 31) return sendError(400, "Seriennummer ist zu lang.");
      if (strcmp(next.printerSerial, serial.c_str()) != 0) { strlcpy(next.printerSerial, serial.c_str(), sizeof(next.printerSerial)); changed = true; }
    }
    if (p.containsKey("accessCode")) {
      String code = trimCopy(String(p["accessCode"] | ""));
      if (code.length() > 0) {
        if (code.length() > sizeof(next.printerAccessCode) - 1) return sendError(400, "Zugangscode ist zu lang.");
        if (strcmp(next.printerAccessCode, code.c_str()) != 0) { strlcpy(next.printerAccessCode, code.c_str(), sizeof(next.printerAccessCode)); changed = true; }
      }
    }
    if (p.containsKey("amsUnit")) {
      int unit = p["amsUnit"] | (int)next.amsUnit;
      if (unit < 0 || unit > 3) return sendError(400, "AMS-Einheit muss zwischen A und D liegen.");
      if (next.amsUnit != (uint8_t)unit) { next.amsUnit = (uint8_t)unit; changed = true; }
    }
    if (p.containsKey("mqttEnabled")) {
      bool v = p["mqttEnabled"] | next.mqttEnabled;
      if (next.mqttEnabled != v) { next.mqttEnabled = v; changed = true; }
    }
    if (p.containsKey("mqttUseTLS")) {
      bool v = p["mqttUseTLS"] | next.mqttUseTLS;
      if (next.mqttUseTLS != v) { next.mqttUseTLS = v; changed = true; }
    }
    if (p.containsKey("mqttIntervalMs")) {
      long v = p["mqttIntervalMs"] | (long)next.mqttUpdateIntervalMs;
      if (v < 500 || v > 600000) return sendError(400, "MQTT-Intervall muss zwischen 500 und 600000 ms liegen.");
      if (next.mqttUpdateIntervalMs != (uint32_t)v) { next.mqttUpdateIntervalMs = (uint32_t)v; changed = true; }
    }
  }

  if (postDoc.containsKey("wifi") && postDoc["wifi"].is<JsonObject>()) {
    JsonObject w = postDoc["wifi"].as<JsonObject>();
    if (w.containsKey("ssid")) {
      String ssid = String(w["ssid"] | "");
      if (ssid.length() > 31) return sendError(400, "Der WLAN-Name darf maximal 31 Zeichen lang sein.");
      if (strcmp(next.wifiSSID, ssid.c_str()) != 0) { strlcpy(next.wifiSSID, ssid.c_str(), sizeof(next.wifiSSID)); changed = true; }
    }
    if (w.containsKey("password")) {
      String pass = String(w["password"] | "");
      if (pass.length() > 0) {
        if (pass.length() > sizeof(next.wifiPassword) - 1) return sendError(400, "Das WLAN-Passwort ist zu lang.");
        if (strcmp(next.wifiPassword, pass.c_str()) != 0) { strlcpy(next.wifiPassword, pass.c_str(), sizeof(next.wifiPassword)); changed = true; }
      }
    }
    if (w.containsKey("deviceName")) {
      String name = trimCopy(String(w["deviceName"] | ""));
      name.toLowerCase();
      if (!validDeviceName(name)) {
        return sendError(400, "Ungültiger Gerätename: 3–31 Zeichen, Buchstaben/Ziffern/Bindestriche, Beginn mit einem Buchstaben.");
      }
      if (strcmp(next.deviceName, name.c_str()) != 0) { strlcpy(next.deviceName, name.c_str(), sizeof(next.deviceName)); changed = true; }
    }
  }

  if (postDoc.containsKey("display") && postDoc["display"].is<JsonObject>()) {
    JsonObject d = postDoc["display"].as<JsonObject>();
    if (d.containsKey("layoutVertical")) {
      bool v = d["layoutVertical"] | next.layoutVertical;
      if (next.layoutVertical != v) { next.layoutVertical = v; changed = true; }
    }
  }

  if (changed) {
    *config = next;
    saveConfig(*config);
  }

  DynamicJsonDocument resp(1024);
  resp["rebootRequired"] = changed;
  JsonObject cfgObj = resp.createNestedObject("config");
  addConfigJson(cfgObj, readLedBrightness());
  sendJsonResponse(resp);

  if (changed) rebootAt = millis() + 900;
  if (rebootAt == 0 && changed) rebootAt = 1;
}

void WebInterface::handleScan() {
  for (uint8_t i = 0; i < NUM_SLOTS; i++) rfidManager->forceRescan(i);
  DynamicJsonDocument doc(64);
  doc["ok"] = true;
  sendJsonResponse(doc);
}

void WebInterface::handleSend() {
  DynamicJsonDocument doc(256);
  int sent = 0;
  if (bambuPrinter && bambuPrinter->isConnected()) {
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
      SpoolInfo info;
      if (rfidManager->getSpoolInfo(i, info) && info.present && info.tagReadSuccess) {
        bambuPrinter->sendSpoolData(i, info);
        sent++;
      }
    }
    doc["ok"] = true;
    doc["sent"] = sent;
  } else {
    doc["ok"] = false;
    doc["error"] = bambuPrinter ? "MQTT nicht verbunden" : "MQTT nicht konfiguriert";
    doc["sent"] = 0;
  }
  sendJsonResponse(doc);
}

void WebInterface::handleSync() {
  DynamicJsonDocument doc(160);
  if (bambuPrinter && bambuPrinter->isConnected()) {
    bambuPrinter->requestPrinterStatus();
    doc["ok"] = true;
    doc["message"] = "Sync requested";
  } else {
    doc["ok"] = false;
    doc["error"] = bambuPrinter ? "MQTT nicht verbunden" : "MQTT nicht konfiguriert";
  }
  sendJsonResponse(doc);
}

void WebInterface::handleAmsGetRfid() {
  DynamicJsonDocument doc(160);
  int tray = -1;
  if (server->hasArg("plain")) {
    DynamicJsonDocument body(128);
    if (!deserializeJson(body, server->arg("plain")) && body.containsKey("tray")) tray = body["tray"] | -1;
  }
  if (tray < 0) tray = server->arg("tray").toInt();
  if (bambuPrinter && bambuPrinter->isConnected()) {
    if (tray >= 0 && tray < 4) {
      bambuPrinter->sendAmsGetRfid((uint8_t)tray);
      doc["ok"] = true;
    } else {
      doc["ok"] = false;
      doc["error"] = "Ungültiger Tray";
    }
  } else {
    doc["ok"] = false;
    doc["error"] = "MQTT nicht verbunden";
  }
  sendJsonResponse(doc);
}

void WebInterface::handleOtaCheck() {
  DynamicJsonDocument doc(320);
  doc["current"] = FIRMWARE_VERSION;

  // Free the MQTT/TLS heap before opening the GitHub HTTPS connection;
  // otherwise mbedTLS can fail with "SSL - Memory allocation failed".
  if (bambuPrinter) bambuPrinter->handleWifiLost();

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(15000);
  client.setHandshakeTimeout(30);
  HTTPClient http;
  http.setConnectTimeout(15000);
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  String url = String("https://github.com/") + OTA_REPO + "/releases/latest";

  if (!http.begin(client, url)) {
    doc["error"] = "begin failed";
    sendJsonResponse(doc);
    return;
  }
  http.addHeader("User-Agent", String("BambuTagger-AMS/") + FIRMWARE_VERSION);
  const char* hdrs[] = {"Location"};
  http.collectHeaders(hdrs, 1);

  int code = http.GET();
  if (code < 0) {
    char errbuf[96] = {};
    client.lastError(errbuf, sizeof(errbuf));
    doc["error"] = String("HTTP ") + code;
    if (errbuf[0]) doc["detail"] = String(errbuf);
    sendJsonResponse(doc);
    return;
  }
  String latest = "";
  if ((code == 301 || code == 302) && http.hasHeader("Location")) {
    String loc = http.header("Location");
    int tagIdx = loc.lastIndexOf("/tag/");
    if (tagIdx >= 0) latest = loc.substring(tagIdx + 5);
  }
  http.end();

  if (latest.isEmpty()) {
    doc["error"] = String("HTTP ") + code;
    sendJsonResponse(doc);
    return;
  }

  doc["latest"] = latest;
  const char* r = latest.c_str();
  if (r[0] == 'v' || r[0] == 'V') r++;
  const char* l = FIRMWARE_VERSION;
  if (l[0] == 'v' || l[0] == 'V') l++;
  int rMaj = 0, rMin = 0, rPat = 0, lMaj = 0, lMin = 0, lPat = 0;
  sscanf(r, "%d.%d.%d", &rMaj, &rMin, &rPat);
  sscanf(l, "%d.%d.%d", &lMaj, &lMin, &lPat);
  doc["newer"] = ((rMaj * 10000 + rMin * 100 + rPat) > (lMaj * 10000 + lMin * 100 + lPat));
  sendJsonResponse(doc);
}

void WebInterface::handleOta() {
  DynamicJsonDocument doc(160);
  doc["ok"] = true;
  doc["message"] = "OTA update started";
  sendJsonResponse(doc);
  server->client().flush();
  if (otaFn) {
    delay(200);
    otaFn();
  }
}

void WebInterface::handleVersion() {
  DynamicJsonDocument doc(160);
  doc["version"] = FIRMWARE_VERSION;
  doc["repo"] = OTA_REPO;
  sendJsonResponse(doc);
}

void WebInterface::handleLedGet() {
  DynamicJsonDocument doc(128);
  doc["brightness"] = readLedBrightness();
  sendJsonResponse(doc);
}

void WebInterface::handleLedPost() {
  int value = -1;
  if (server->hasArg("plain")) {
    DynamicJsonDocument body(128);
    if (!deserializeJson(body, server->arg("plain")) && body.containsKey("value")) value = body["value"] | -1;
  }
  if (value < 0) value = server->arg("value").toInt();
  if (value >= 0 && value <= 255) {
    Preferences prefs;
    prefs.begin("led", false);
    prefs.putUChar("brightness", (uint8_t)value);
    prefs.end();
    DynamicJsonDocument doc(128);
    doc["brightness"] = value;
    sendJsonResponse(doc);
    return;
  }
  sendError(400, "Ungültige Helligkeit (0–255)");
}

void WebInterface::handleReboot() {
  DynamicJsonDocument doc(64);
  doc["ok"] = true;
  sendJsonResponse(doc);
  rebootAt = millis() + 700;
  if (rebootAt == 0) rebootAt = 1;
}

void WebInterface::handleReset() {
  if (!server->hasArg("plain")) return sendError(400, "Leerer Request-Body");
  DynamicJsonDocument body(128);
  if (deserializeJson(body, server->arg("plain"))) return sendError(400, "Ungültiges JSON");
  const char* confirm = body["confirm"] | "";
  if (strcmp(confirm, "RESET") != 0) return sendError(400, "Bitte mit RESET bestätigen.");

  Preferences prefs;
  prefs.begin("bambu-ams", false);
  prefs.clear();
  prefs.end();
  prefs.begin("led", false);
  prefs.clear();
  prefs.end();

  DynamicJsonDocument doc(64);
  doc["ok"] = true;
  sendJsonResponse(doc);
  rebootAt = millis() + 900;
  if (rebootAt == 0) rebootAt = 1;
}
