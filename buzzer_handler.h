#pragma once

/*
 * Handler Buzzer Pasif (Melodi Chime Non-Blocking via LEDC PWM)
 * (Juga tetap mendukung Buzzer Aktif jika BUZZER_IS_PASSIVE = 0 di config.h)
 *
 * Menggunakan antrean nada berbasis millis() tanpa delay(), sehingga animasi
 * Mochi 35 FPS, sensor touch, MPU6050, dan BLE tetap lancar saat melodi berbunyi.
 *
 * Wiring Buzzer Pasif 2-pin (ESP32-C3 SuperMini):
 *   GPIO 21 -> Resistor 100 Ohm -> kaki (+) buzzer pasif
 *   kaki (-) buzzer pasif -> GND (G)
 */

#include <Arduino.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "types.h"

// Nada musikal (Hz) — dituning di rentang resonansi buzzer 12mm (1568..3136 Hz)
// agar melodi harmonis sekaligus jauh lebih lantang dibanding oktaf rendah
#define BZ_NOTE_REST 0
#define BZ_NOTE_G5   1568  // G6
#define BZ_NOTE_A5   1760  // A6
#define BZ_NOTE_C6   2093  // C7 (puncak resonansi ~2.1 kHz)
#define BZ_NOTE_D6   2349  // D7 (puncak resonansi ~2.4 kHz)
#define BZ_NOTE_E6   2637  // E7
#define BZ_NOTE_G6   2794  // F7 / harmonis tinggi
#define BZ_NOTE_A6   3136  // G7
#define BZ_NOTE_C7   3136  // G7 (nyaring & tidak terlalu melengking)

enum BuzzerPattern {
  BZ_NONE,
  BZ_BOOT,      // Melodi startup naik ceria (C6 -> E6 -> G6 -> C7)
  BZ_TOUCH,     // 1x tik lembut (konfirmasi double-tap)
  BZ_BLE_CONN,  // Chime naik hangat (G5 -> C6 -> E6)
  BZ_BLE_DISC,  // Chime turun lembut (E6 -> C6)
  BZ_NAV_SOON,  // Ding-dong siap belok <= 150 m (A5 -> D6)
  BZ_NAV_NOW,   // 3 nada tegas belok <= 40 m (E6 -> E6 -> A6)
  BZ_CALL,      // Dering telepon modern (E6-G6 berulang)
  BZ_WA,        // Chime pesan WhatsApp (D6 -> A6)
  BZ_BAT_LOW,   // 3 nada turun baterai HP lemah <= 15% (G6 -> E6 -> C6)
  BZ_TEST       // Chime tes dari APK (C6 -> G6 -> C7)
};

struct BuzzerNote {
  uint16_t freq;  // 0 = diam/jeda
  uint16_t ms;
};

#define BZ_MAX_STEPS 12
static BuzzerNote bzQueue[BZ_MAX_STEPS];
static uint8_t bzCount = 0;
static uint8_t bzIdx = 0;
static unsigned long bzStepEndMs = 0;
static bool bzActive = false;

// State anti-spam navigasi Maps & baterai lemah
static uint8_t navBeepStage = 0;  // 0 = jauh, 1 = sudah bunyi <=150m, 2 = sudah bunyi <=40m
static int navLastDistM = -1;
static char navLastStreet[48] = "";
static bool batLowWarned = false;

static inline void buzzerOutputTone(uint16_t freq) {
#if BUZZER_IS_PASSIVE
  if (freq == 0) {
    ledcWrite(BUZZER_PIN, 0);
  } else {
    int vol = constrain(uiBuzzer.volume, 10, 100);
    // Kurva kuadratik halus: 10% -> duty 2 (pelan), 100% -> duty 128 (50% = maks akustik PWM)
    uint32_t duty = (uint32_t)((vol * vol * 128UL) / 10000UL);
    if (duty < 2) duty = 2;
    if (duty > 128) duty = 128;
    ledcChangeFrequency(BUZZER_PIN, freq, 8);
    ledcWrite(BUZZER_PIN, duty);
  }
#else
  bool on = (freq > 0);
  #if BUZZER_ACTIVE_HIGH
    digitalWrite(BUZZER_PIN, on ? HIGH : LOW);
  #else
    digitalWrite(BUZZER_PIN, on ? LOW : HIGH);
  #endif
#endif
}

static void stopBuzzer() {
  bzActive = false;
  bzCount = 0;
  bzIdx = 0;
  buzzerOutputTone(0);
}

static void initBuzzer() {
#if BUZZER_IS_PASSIVE
  // Frekuensi awal 2000 Hz berbeda dari analogWrite TFT_BL (1000 Hz) agar timer LEDC terpisah
  ledcAttach(BUZZER_PIN, 2000, 8);
  ledcWriteTone(BUZZER_PIN, 0);
#else
  pinMode(BUZZER_PIN, OUTPUT);
#endif
  stopBuzzer();
}

static void startBuzzerNotes(const BuzzerNote* notes, uint8_t count) {
  if (count == 0) return;
  if (count > BZ_MAX_STEPS) count = BZ_MAX_STEPS;
  for (uint8_t i = 0; i < count; i++) {
    bzQueue[i] = notes[i];
  }
  bzCount = count;
  bzIdx = 0;
  bzActive = true;
  buzzerOutputTone(bzQueue[0].freq);
  bzStepEndMs = millis() + bzQueue[0].ms;
}

static void playBuzzer(BuzzerPattern pat) {
  if (!uiBuzzer.master) return;

  switch (pat) {
    case BZ_BOOT:
      if (!uiBuzzer.system) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_C6, 70}, {BZ_NOTE_E6, 70}, {BZ_NOTE_G6, 70}, {BZ_NOTE_C7, 130}
        };
        startBuzzerNotes(n, 4);
      }
      break;

    case BZ_TOUCH:
      if (!uiBuzzer.system) return;
      {
        const BuzzerNote n[] = {{2350, 45}};
        startBuzzerNotes(n, 1);
      }
      break;

    case BZ_BLE_CONN:
      if (!uiBuzzer.system) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_G5, 60}, {BZ_NOTE_C6, 60}, {BZ_NOTE_E6, 105}
        };
        startBuzzerNotes(n, 3);
      }
      break;

    case BZ_BLE_DISC:
      if (!uiBuzzer.system) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_E6, 90}, {BZ_NOTE_REST, 35}, {BZ_NOTE_C6, 150}
        };
        startBuzzerNotes(n, 3);
      }
      break;

    case BZ_NAV_SOON:
      if (!uiBuzzer.maps) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_A5, 85}, {BZ_NOTE_REST, 40}, {BZ_NOTE_D6, 115}
        };
        startBuzzerNotes(n, 3);
      }
      break;

    case BZ_NAV_NOW:
      if (!uiBuzzer.maps) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_E6, 65}, {BZ_NOTE_REST, 45},
          {BZ_NOTE_E6, 65}, {BZ_NOTE_REST, 45},
          {BZ_NOTE_A6, 135}
        };
        startBuzzerNotes(n, 5);
      }
      break;

    case BZ_CALL:
      if (!uiBuzzer.notif) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_E6, 105}, {BZ_NOTE_G6, 105}, {BZ_NOTE_REST, 170},
          {BZ_NOTE_E6, 105}, {BZ_NOTE_G6, 105}, {BZ_NOTE_REST, 170},
          {BZ_NOTE_E6, 105}, {BZ_NOTE_G6, 105}
        };
        startBuzzerNotes(n, 8);
      }
      break;

    case BZ_WA:
      if (!uiBuzzer.notif) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_D6, 65}, {BZ_NOTE_REST, 35}, {BZ_NOTE_A6, 100}
        };
        startBuzzerNotes(n, 3);
      }
      break;

    case BZ_BAT_LOW:
      if (!uiBuzzer.battery) return;
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_G6, 125}, {BZ_NOTE_REST, 45},
          {BZ_NOTE_E6, 125}, {BZ_NOTE_REST, 45},
          {BZ_NOTE_C6, 220}
        };
        startBuzzerNotes(n, 5);
      }
      break;

    case BZ_TEST:
      {
        const BuzzerNote n[] = {
          {BZ_NOTE_C6, 75}, {BZ_NOTE_G6, 75}, {BZ_NOTE_C7, 130}
        };
        startBuzzerNotes(n, 3);
      }
      break;

    default:
      break;
  }
}

// Wajib dipanggil setiap iterasi loop() agar melodi non-blocking berjalan mulus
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
      buzzerOutputTone(bzQueue[bzIdx].freq);
      bzStepEndMs = now + bzQueue[bzIdx].ms;
    }
  }
}

// ===================== PARSER JARAK MAPS & MONITOR BATERAI =====================
// Contoh input: "150 m", "40m", "1,2 km", "0.3 km", "300 ft", "200 yd"
static int parseDistanceMeters(const char* src) {
  if (src == nullptr || src[0] == '\0') return -1;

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
