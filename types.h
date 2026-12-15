#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include "config.h"
#if defined(CONFIG_IDF_TARGET_ESP32C3)
  #include "tft_c3.h"
#endif

// ===================== STRUKTUR DATA SHARED =====================
struct TelemetryState {
  char timeStr[10];
  char dateStr[20];
  int battery;
  int speedKmh;
  bool gpsFix;
};

struct NavState {
  bool active;
  bool hasIcon;
  char turnDistance[28];
  char street[96];
  char eta[20];
  char tripInfo[36];
};

struct MediaState {
  bool playing;
  char title[48];
  char artist[36];
};

struct AlertState {
  char kind;       // 'C' = Telepon, 'W' = WhatsApp
  char sender[32];
  char message[68];
};

enum MochiMood {
  MOCHI_NONE,
  MOCHI_NORMAL,
  MOCHI_BLINK,
  MOCHI_WINK,
  MOCHI_LEFT,
  MOCHI_RIGHT,
  MOCHI_HAPPY,
  MOCHI_LOVE,
  MOCHI_SPEED,
  MOCHI_LEAN,
  MOCHI_SHOCK,
  MOCHI_BRAKE,
  MOCHI_SLEEPY,
  MOCHI_SAD,      // Sedih saat HP terputus
  MOCHI_CURIOUS   // Penasaran (satu mata membesar)
};

// ===================== STATE GLOBAL SHARED =====================
portMUX_TYPE dataMux = portMUX_INITIALIZER_UNLOCKED;

TelemetryState sharedTel = {"--:--", "SmartNav", -1, 0, false};
NavState sharedNav = {false, false, "", "", "", ""};
MediaState sharedMedia = {false, "", ""};
AlertState sharedAlert = {'W', "", ""};

uint8_t sharedIconBuf[ICON_BYTES];
uint8_t stagingIconBuf[ICON_BYTES];

volatile bool bleConnected = false;
volatile bool restartAdv = false;
volatile bool telDirty = false;
volatile bool navDirty = false;
volatile bool iconDirty = false;
volatile bool connDirty = true;
volatile bool brightnessDirty = false;
volatile bool modeDirty = false;
volatile bool mediaDirty = false;
volatile bool alertDirty = false;

volatile int sharedBrightness = 100;
volatile int sharedStandbyMode = MODE_SPEED;

// ===================== HARDWARE & CACHE UI =====================
#if defined(CONFIG_IDF_TARGET_ESP32C3)
FastST7735 tft = FastST7735(TFT_CS, TFT_DC, TFT_RST);
#else
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
#endif
Preferences prefs;

bool pendingBrightnessSave = false;
unsigned long lastBrightnessChangeMs = 0;
int currentBrightness = 100;

bool uiConnected = false;
bool uiNavMode = false;
int uiStandbyMode = MODE_SPEED;
bool uiForceFull = true;

TelemetryState uiTel = {"", "", -99, -1, false};
NavState uiNav = {false, false, "", "", "", ""};
MediaState uiMedia = {false, "", ""};
uint8_t uiIconBuf[ICON_BYTES];

bool popupActive = false;
unsigned long popupExpireMs = 0;

// ===================== HELPER UMUM =====================
static inline uint16_t getSpeedColor(int kmh) {
  if (kmh >= 100) return COLOR_SPEED_HIGH;
  if (kmh >= 70) return COLOR_SPEED_MED;
  return COLOR_SPEED_LOW;
}

static inline void applyBacklight(int percent) {
  int clamped = constrain(percent, 10, 100);
  int pwmVal = map(clamped, 0, 100, 0, 255);
  analogWrite(TFT_BL, pwmVal);
  currentBrightness = clamped;
}
