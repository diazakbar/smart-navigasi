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

struct LyricsState {
  uint8_t status;         // 0=None, 1=Synced, 2=Loading, 3=Plain, 4=NotFound
  uint8_t progressPct;    // 0..100% posisi lagu
  char currentLine[108];  // Baris lirik aktif
  char nextLine[84];      // Preview baris lirik berikutnya
};

struct AlertState {
  char kind;       // 'C' = Telepon, 'W' = WhatsApp
  char sender[36];
  char message[140];
};

struct BuzzerConfig {
  bool master;     // Saklar utama ON/OFF
  bool maps;       // Suara peringatan belok Google Maps
  bool notif;      // Suara Telepon & WhatsApp
  bool battery;    // Suara baterai HP lemah (<= 15%)
  bool system;     // Suara Touch double-tap, Boot, BLE connect/disconnect
  int volume;      // Volume buzzer pasif (10..100%)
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
LyricsState sharedLyrics = {LYRIC_NONE, 0, "", ""};
AlertState sharedAlert = {'W', "", ""};
BuzzerConfig sharedBuzzer = {true, true, true, true, true, 100};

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
volatile bool lyricsDirty = false;
volatile bool alertDirty = false;
volatile bool buzzerCfgDirty = false;
volatile bool buzzerTestDirty = false;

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
int uiLastNonLyricsMode = MODE_SPEED;
bool uiForceFull = true;

TelemetryState uiTel = {"", "", -99, -1, false};
NavState uiNav = {false, false, "", "", "", ""};
MediaState uiMedia = {false, "", ""};
LyricsState uiLyrics = {LYRIC_NONE, 0, "", ""};
BuzzerConfig uiBuzzer = {true, true, true, true, true, 100};
uint8_t uiIconBuf[ICON_BYTES];

bool popupActive = false;
unsigned long popupStartMs = 0;
unsigned long popupDurationMs = POPUP_DURATION_MS;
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

static inline uint8_t packBuzzerConfig(const BuzzerConfig& c) {
  return (c.master ? 0x01 : 0) |
         (c.maps ? 0x02 : 0) |
         (c.notif ? 0x04 : 0) |
         (c.battery ? 0x08 : 0) |
         (c.system ? 0x10 : 0);
}

static inline BuzzerConfig unpackBuzzerConfig(uint8_t bits, int vol = 100) {
  BuzzerConfig c;
  c.master  = (bits & 0x01) != 0;
  c.maps    = (bits & 0x02) != 0;
  c.notif   = (bits & 0x04) != 0;
  c.battery = (bits & 0x08) != 0;
  c.system  = (bits & 0x10) != 0;
  c.volume  = constrain(vol, 10, 100);
  return c;
}
