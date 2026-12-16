#pragma once

/*
 * Handler Buzzer Aktif (Non-Blocking)
 *
 * Menggunakan pola ritme bip berbasis millis() (tanpa delay) sehingga
 * animasi Mochi 35 FPS, sensor touch, dan BLE tetap lancar saat buzzer berbunyi.
 *
 * Mendukung 2 jenis hardware:
 * - BUZZER_ACTIVE_HIGH = 1 : Buzzer aktif 2-pin atau modul active-HIGH (default)
 * - BUZZER_ACTIVE_HIGH = 0 : Modul buzzer aktif 3-pin tipe active-LOW
 */

#include <Arduino.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "types.h"

enum BuzzerPattern {
  BZ_NONE,
  BZ_BOOT,      // 2x bip pendek
  BZ_TOUCH,     // 1x tik singkat (double-tap berhasil)
  BZ_BLE_CONN,  // 2x bip cepat (HP terhubung)
  BZ_BLE_DISC,  // 1x bip panjang (HP terputus)
  BZ_NAV_SOON,  // 2x bip sedang (belokan <= 150 m)
  BZ_NAV_NOW,   // 3x bip cepat (belokan <= 40 m)
  BZ_CALL,      // 4x bip dering telepon
  BZ_WA,        // 2x bip singkat WhatsApp
  BZ_BAT_LOW,   // 3x bip lambat baterai HP lemah (<= 15%)
  BZ_TEST       // 2x bip tegas tes dari APK
};

struct BuzzerStep {
  uint16_t ms;
  bool on;
};

#define BZ_MAX_STEPS 8
static BuzzerStep bzQueue[BZ_MAX_STEPS];
static uint8_t bzCount = 0;
static uint8_t bzIdx = 0;
static unsigned long bzStepEndMs = 0;
static bool bzActive = false;

// State anti-spam navigasi Maps & baterai lemah
static uint8_t navBeepStage = 0;  // 0 = jauh, 1 = sudah bip <=150m, 2 = sudah bip <=40m
static int navLastDistM = -1;
static char navLastStreet[48] = "";
static bool batLowWarned = false;

static inline void buzzerPinWrite(bool on) {
#if BUZZER_ACTIVE_HIGH
  digitalWrite(BUZZER_PIN, on ? HIGH : LOW);
#else
  digitalWrite(BUZZER_PIN, on ? LOW : HIGH);
#endif
}

static void stopBuzzer() {
  bzActive = false;
  bzCount = 0;
  bzIdx = 0;
  buzzerPinWrite(false);
}

static void initBuzzer() {
  pinMode(BUZZER_PIN, OUTPUT);
  stopBuzzer();
}

static void startBuzzerSteps(const BuzzerStep* steps, uint8_t count) {
  if (count == 0) return;
  if (count > BZ_MAX_STEPS) count = BZ_MAX_STEPS;
  for (uint8_t i = 0; i < count; i++) {
    bzQueue[i] = steps[i];
  }
  bzCount = count;
  bzIdx = 0;
  bzActive = true;
  buzzerPinWrite(bzQueue[0].on);
  bzStepEndMs = millis() + bzQueue[0].ms;
}

static void playBuzzer(BuzzerPattern pat) {
  if (!uiBuzzer.master) return;

  switch (pat) {
    case BZ_BOOT:
      if (!uiBuzzer.system) return;
      {
        const BuzzerStep s[] = {{55, true}, {55, false}, {55, true}};
        startBuzzerSteps(s, 3);
      }
      break;

    case BZ_TOUCH:
      if (!uiBuzzer.system) return;
      {
        const BuzzerStep s[] = {{40, true}};
        startBuzzerSteps(s, 1);
      }
      break;

    case BZ_BLE_CONN:
      if (!uiBuzzer.system) return;
      {
        const BuzzerStep s[] = {{50, true}, {50, false}, {80, true}};
        startBuzzerSteps(s, 3);
      }
      break;

    case BZ_BLE_DISC:
      if (!uiBuzzer.system) return;
      {
        const BuzzerStep s[] = {{200, true}};
        startBuzzerSteps(s, 1);
      }
      break;

    case BZ_NAV_SOON:
      if (!uiBuzzer.maps) return;
      {
        const BuzzerStep s[] = {{90, true}, {80, false}, {90, true}};
        startBuzzerSteps(s, 3);
      }
      break;

    case BZ_NAV_NOW:
      if (!uiBuzzer.maps) return;
      {
        const BuzzerStep s[] = {{70, true}, {55, false}, {70, true}, {55, false}, {110, true}};
        startBuzzerSteps(s, 5);
      }
      break;

    case BZ_CALL:
      if (!uiBuzzer.notif) return;
      {
        const BuzzerStep s[] = {
          {160, true}, {90, false}, {160, true}, {240, false},
          {160, true}, {90, false}, {160, true}
        };
        startBuzzerSteps(s, 7);
      }
      break;

    case BZ_WA:
      if (!uiBuzzer.notif) return;
      {
        const BuzzerStep s[] = {{65, true}, {65, false}, {65, true}};
        startBuzzerSteps(s, 3);
      }
      break;

    case BZ_BAT_LOW:
      if (!uiBuzzer.battery) return;
      {
        const BuzzerStep s[] = {{180, true}, {140, false}, {180, true}, {140, false}, {260, true}};
        startBuzzerSteps(s, 5);
      }
      break;

    case BZ_TEST:
      {
        const BuzzerStep s[] = {{100, true}, {80, false}, {120, true}};
        startBuzzerSteps(s, 3);
      }
      break;

    default:
      break;
  }
}

// Wajib dipanggil setiap iterasi loop() agar buzzer non-blocking tidak pernah macet menyala
static void pollBuzzer() {
  if (!bzActive) return;
  if (!uiBuzzer.master) {
    stopBuzzer();
    return;
  }
  unsigned long now = millis();
  if ((long)(now - bzStepEndMs) >= 0) {
    bzIdx++;
    if (bzIdx >= bzCount) {
      stopBuzzer();
    } else {
      buzzerPinWrite(bzQueue[bzIdx].on);
      bzStepEndMs = now + bzQueue[bzIdx].ms;
    }
  }
}

// ===================== PARSER JARAK MAPS & MONITOR BATERAI =====================
// Contoh input: "150 m", "40m", "1,2 km", "0.3 km", "300 ft", "200 yd"
static int parseDistanceMeters(const char* src) {
  if (src == nullptr || src[0] == '\0') return -1;

  // Cari angka pertama
  const char* p = src;
  while (*p && !isdigit((unsigned char)*p)) p++;
  if (!*p) return -1;

  char numBuf[16];
  int ni = 0;
  while (*p && (isdigit((unsigned char)*p) || *p == '.' || *p == ',') && ni < 15) {
    numBuf[ni++] = (*p == ',') ? '.' : *p;
    p++;
  }
  numBuf[ni] = '\0';
  float val = atof(numBuf);
  if (val <= 0.0f) return -1;

  // Lewati spasi untuk membaca satuan
  while (*p == ' ') p++;
  char u0 = (char)tolower((unsigned char)p[0]);
  char u1 = (u0 != '\0') ? (char)tolower((unsigned char)p[1]) : '\0';

  if (u0 == 'k' && u1 == 'm') return (int)(val * 1000.0f);
  if (u0 == 'm' && u1 == 'i') return (int)(val * 1609.0f);
  if (u0 == 'f' && u1 == 't') return (int)(val * 0.3048f);
  if (u0 == 'y' && u1 == 'd') return (int)(val * 0.9144f);
  if (u0 == 'm') return (int)val;

  return -1;
}

static void handleNavBuzzer(bool connected, const NavState& nav) {
  if (!connected || !nav.active) {
    navBeepStage = 0;
    navLastDistM = -1;
    navLastStreet[0] = '\0';
    return;
  }

  int distM = parseDistanceMeters(nav.turnDistance);
  if (distM < 0) return;

  // Reset tahap peringatan jika nama jalan berubah atau jarak melompat jauh naik (belokan baru)
  bool streetChanged = (strncmp(nav.street, navLastStreet, sizeof(navLastStreet) - 1) != 0);
  bool jumpedFarther = (navLastDistM >= 0 && distM > navLastDistM + 80);
  if (streetChanged || jumpedFarther) {
    navBeepStage = 0;
    strncpy(navLastStreet, nav.street, sizeof(navLastStreet) - 1);
    navLastStreet[sizeof(navLastStreet) - 1] = '\0';
  }
  navLastDistM = distM;

  if (distM <= 40 && navBeepStage < 2) {
    navBeepStage = 2;
    playBuzzer(BZ_NAV_NOW);
  } else if (distM > 40 && distM <= 150 && navBeepStage < 1) {
    navBeepStage = 1;
    playBuzzer(BZ_NAV_SOON);
  }
}

static void handleBatteryBuzzer(bool connected, int battery) {
  if (!connected || battery < 0) {
    batLowWarned = false;
    return;
  }
  if (battery <= BATTERY_LOW_THRESHOLD && !batLowWarned) {
    batLowWarned = true;
    playBuzzer(BZ_BAT_LOW);
  } else if (battery >= BATTERY_LOW_THRESHOLD + 5) {
    batLowWarned = false;
  }
}
