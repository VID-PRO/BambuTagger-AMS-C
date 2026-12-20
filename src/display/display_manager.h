#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include "config.h"
#include "bambu_printer.h"
#include "splash_logo.h"
#include "wifi_icon.h"

#define SCREEN_WIDTH  240
#define SCREEN_HEIGHT 240

// ── Colour palette (BambuTagger / SpoolBuddy dark theme, RGB565) ──
// Matches BambuTagger-Console, BambuTagger-Touch and BambuTagger-SpoolBuddy:
// #1A1A1A background, #2D2D2D bars, #3D3D3D borders, #00C64D green accent.
#define COL_BG       0x18C3  // #1A1A1A screen background
#define COL_CARD     0x2965  // #2D2D2D card / slot background
#define COL_TEXT     0xF7BE  // #F5F5F5 primary text
#define COL_SUBTEXT  0xA514  // #A0A0A0 muted secondary text
#define COL_GREEN    0x0629  // #00C64D Bambu green accent / OK
#define COL_RED      0xF206  // #F44336 error / disconnected
#define COL_ORANGE   0xE506  // #E0A030 warning / medium
#define COL_BLUE     0x0568  // #00AE42 info / OTA progress (accent dark)
#define COL_GREY     0x8410  // #808080 dim / disabled / empty
#define COL_SIDEBAR  0x2965  // #2D2D2D status bar / header background
#define COL_BORDER   0x39E7  // #3D3D3D separator lines / borders

class DisplayManager {
public:
  void begin(const char* deviceName);
  void update(const SpoolInfo slots[NUM_SLOTS], bool wifiConnected,
              bool mqttConnected, BambuPrinter* printer = nullptr,
              uint8_t amsUnit = 0, float temp = -99, float humidity = -1);
  void showMessage(const char* line1, const char* line2 = nullptr,
                   const char* line3 = nullptr, const char* line4 = nullptr);
  void showOtaProgress(const char* line1, const char* line2 = nullptr,
                       const char* line3 = nullptr, int pct = -1);
  void showBootScreen();
  void setLayout(bool vertical);


private:
  void drawStatusBar(bool wifiConnected);
  void drawSlotGrid(const SpoolInfo slots[NUM_SLOTS]);
  void drawPrinterSlots(BambuPrinter* printer, uint8_t amsUnit);
  void drawFooter(bool mqttConnected, bool printerOnline, float temp = -99, float humidity = -1);
  void drawSlotGridVertical(const SpoolInfo slots[NUM_SLOTS]);
  void drawPrinterSlotsVertical(BambuPrinter* printer, uint8_t amsUnit);

  Adafruit_ST7789* display;
  SPIClass *hspi = NULL;
  char deviceName[32];
  unsigned long lastUpdate;
  bool wifiConnectedOld = false;
  bool mqttConnectedOld = false;
  bool printerOld = false;
  float tempOld = 0.0;
  float humidityOld = 0.0;
  SpoolInfo _lastSlots[NUM_SLOTS];
  bool _lastPrinterMode = false;
  char _lastTrayType[NUM_SLOTS][16];
  char _lastTrayColor[NUM_SLOTS][9];
  uint8_t _lastTrayRemain[NUM_SLOTS];   // cache for dirty-check
  bool _dirty = true;
  int _lastOtaPct = -1;
  bool _verticalLayout = false;
};

#endif
