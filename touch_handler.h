#pragma once

/*
 * Handler Sensor Touch 3-Pin (TTP223) — Mode Double-Tap Anti Air Hujan
 *
 * Cara kerja agar aman dari hujan / noise:
 * - Debounce 20 ms agar tidak terpicu noise listrik.
 * - Setiap sentuhan harus bersih & dilepas (durasi 45..450 ms).
 *   Air hujan yang menggenang/menempel lama (>450 ms) otomatis diabaikan.
 * - Sentuhan kedua harus datang dalam 550 ms setelah sentuhan pertama dilepas.
 * - Cooldown 500 ms setelah pindah mode agar tidak lompat 2x.
 * - Memakai INPUT_PULLDOWN (untuk TTP223 active-HIGH) sehingga aman
 *   walau sensor belum dipasang/disolder.
 */

#include <Arduino.h>
#include "config.h"

static bool touchLastRaw = false;
static bool touchStable = false;
static bool touchWasPressed = false;
static bool touchWaitingSecond = false;
static bool touchIsSecondTap = false;

static unsigned long touchDebounceMs = 0;
static unsigned long touchPressStartMs = 0;
static unsigned long touchFirstReleaseMs = 0;
static unsigned long touchCooldownUntilMs = 0;

static void initTouchSensor() {
#if TOUCH_ACTIVE_HIGH
  pinMode(TOUCH_PIN, INPUT_PULLDOWN);
#else
  pinMode(TOUCH_PIN, INPUT_PULLUP);
#endif
  bool raw = (digitalRead(TOUCH_PIN) == (TOUCH_ACTIVE_HIGH ? HIGH : LOW));
  touchLastRaw = raw;
  touchStable = raw;
  touchWasPressed = raw;
  touchDebounceMs = millis();
}

// Mengembalikan true hanya saat double-tap valid terdeteksi
static bool pollTouchDoubleTap() {
  unsigned long now = millis();
  bool raw = (digitalRead(TOUCH_PIN) == (TOUCH_ACTIVE_HIGH ? HIGH : LOW));

  if (raw != touchLastRaw) {
    touchLastRaw = raw;
    touchDebounceMs = now;
  }

  if ((now - touchDebounceMs) >= 20UL) {
    touchStable = raw;
  }

  // Batalkan tunggu tap kedua jika sudah lewat batas waktu
  if (touchWaitingSecond && !touchWasPressed && (now - touchFirstReleaseMs) > TOUCH_DOUBLE_GAP_MS) {
    touchWaitingSecond = false;
  }

  // Mulai disentuh (rising edge)
  if (touchStable && !touchWasPressed) {
    touchWasPressed = true;
    touchPressStartMs = now;
    if (touchWaitingSecond && (now - touchFirstReleaseMs) <= TOUCH_DOUBLE_GAP_MS) {
      touchIsSecondTap = true;
    } else {
      touchIsSecondTap = false;
      touchWaitingSecond = false;
    }
    return false;
  }

  // Dilepas (falling edge)
  if (!touchStable && touchWasPressed) {
    touchWasPressed = false;
    unsigned long dur = now - touchPressStartMs;

    if (now < touchCooldownUntilMs) {
      touchWaitingSecond = false;
      touchIsSecondTap = false;
      return false;
    }

    // Valid hanya jika durasi sentuh singkat & bersih (bukan noise & bukan air hujan menggenang)
    if (dur >= TOUCH_MIN_PRESS_MS && dur <= TOUCH_MAX_PRESS_MS) {
      if (touchIsSecondTap) {
        touchWaitingSecond = false;
        touchIsSecondTap = false;
        touchCooldownUntilMs = now + TOUCH_COOLDOWN_MS;
        return true;
      } else {
        touchWaitingSecond = true;
        touchFirstReleaseMs = now;
      }
    } else {
      touchWaitingSecond = false;
      touchIsSecondTap = false;
    }
  }

  return false;
}
