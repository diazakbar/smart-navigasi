/*
 * SMART NAVIGASI MOTOR v3 (Modular)
 * ESP32 DevKit V1 + 1.8" TFT SPI 128x160 (ST7735) + MPU6050 (Opsional)
 *
 * Struktur File:
 * - config.h      : Pinout TFT, PWM Backlight, MPU6050, BLE UUID, & Palet Warna
 * - types.h       : Struct data, enum MochiMood, & state global
 * - mpu_sensor.h  : Driver MPU6050 (sudut nikung, guncangan/polisi tidur, rem)
 * - ble_handler.h : BLE Server & parser paket dari APK SmartNav
 * - touch_handler.h: Sensor touch TTP223 (double-tap ganti mode, anti hujan)
 * - buzzer_handler.h: Buzzer aktif non-blocking (pola bip Maps/Notif/Baterai/Touch)
 * - ui_screens.h  : Tampilan Navigasi, Speedometer, Jam, Now Playing, & Popup
 * - ui_mochi.h    : Animasi mata Mochi v2 (double-buffer, fisika pegas, partikel)
 *
 * Library yang diperlukan:
 * - Adafruit GFX Library
 * - Adafruit ST7735 and ST7789 Library
 */

#include <SPI.h>
#include "config.h"
#include "types.h"
#include "mpu_sensor.h"
#include "ble_handler.h"
#include "touch_handler.h"
#include "buzzer_handler.h"
#include "ui_screens.h"
#include "ui_mochi.h"
#include "ui_lyrics.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== SMART NAVIGASI MOTOR v3 (Modular) ===");

  randomSeed(esp_random());

  // Muat kecerahan, mode standby, & pengaturan buzzer terakhir dari memori NVS
  pinMode(TFT_BL, OUTPUT);
  prefs.begin("smartnav", false);
  sharedBrightness = constrain(prefs.getInt("bl", 100), 10, 100);
  sharedStandbyMode = constrain(prefs.getInt("mode", MODE_SPEED), 0, MODE_COUNT - 1);
  uiStandbyMode = sharedStandbyMode;
  uiLastNonLyricsMode = (uiStandbyMode == MODE_LYRICS) ? MODE_SPEED : uiStandbyMode;
  uiBuzzer = unpackBuzzerConfig(prefs.getUChar("bz_cfg", 0x1F), prefs.getInt("bz_vol", 100));
  sharedBuzzer = uiBuzzer;
  applyBacklight(sharedBrightness);

  // Inisialisasi SPI (MISO = -1 agar pin TFT_BL tidak bentrok) & layar TFT
  SPI.begin(TFT_SCK, -1, TFT_MOSI, TFT_CS);
  tft.setSPISpeed(TFT_SPI_HZ);
  tft.initR(TFT_TAB_TYPE);
  tft.setSPISpeed(TFT_SPI_HZ);
  tft.setRotation(TFT_ROTATION);
  drawSplashScreen();

  // Inisialisasi sensor MPU6050 (opsional, auto-detect), touch TTP223, buzzer, Mochi, & BLE Server
  initMpu6050();
  initTouchSensor();
  initBuzzer();
  initMochi();  // Alokasi canvas animasi sebelum BLE (butuh ~25 KB RAM)
  initBleServer();
  playBuzzer(BZ_BOOT);

  unsigned long splashEnd = millis() + 600UL;
  while (millis() < splashEnd) {
    pollBuzzer();
    delay(5);
  }
  tft.fillScreen(COLOR_BG);
  Serial.printf("[BLE] Siap! Nama: %s | Mode: %d | BL: %d%%\n",
                BLE_DEVICE_NAME, uiStandbyMode, currentBrightness);
}

void loop() {
  // Update buzzer non-blocking di paling awal agar tidak pernah macet menyala saat popup/navigasi
  pollBuzzer();

  if (restartAdv) {
    restartAdv = false;
    delay(400);
    BLEDevice::startAdvertising();
  }

  // Ambil snapshot data BLE secara thread-safe
  bool localConnected;
  bool localConnDirty, localTelDirty, localNavDirty, localIconDirty;
  bool localBlDirty, localModeDirty, localMediaDirty, localLyricsDirty, localAlertDirty;
  bool localBzCfgDirty, localBzTestDirty;
  int localBrightness, localMode;
  TelemetryState localTel;
  NavState localNav;
  MediaState localMedia;
  LyricsState localLyrics;
  AlertState localAlert;
  BuzzerConfig localBzCfg;

  portENTER_CRITICAL(&dataMux);
  localConnected = bleConnected;
  localConnDirty = connDirty;
  localTelDirty = telDirty;
  localNavDirty = navDirty;
  localIconDirty = iconDirty;
  localBlDirty = brightnessDirty;
  localModeDirty = modeDirty;
  localMediaDirty = mediaDirty;
  localLyricsDirty = lyricsDirty;
  localAlertDirty = alertDirty;
  localBzCfgDirty = buzzerCfgDirty;
  localBzTestDirty = buzzerTestDirty;

  connDirty = false;
  telDirty = false;
  navDirty = false;
  iconDirty = false;
  brightnessDirty = false;
  modeDirty = false;
  mediaDirty = false;
  lyricsDirty = false;
  alertDirty = false;
  buzzerCfgDirty = false;
  buzzerTestDirty = false;

  localBrightness = sharedBrightness;
  localMode = sharedStandbyMode;
  localTel = sharedTel;
  localNav = sharedNav;
  localMedia = sharedMedia;
  localLyrics = sharedLyrics;
  localAlert = sharedAlert;
  localBzCfg = sharedBuzzer;
  if (localIconDirty) {
    memcpy(uiIconBuf, sharedIconBuf, ICON_BYTES);
  }
  portEXIT_CRITICAL(&dataMux);

  // 1. Terapkan PWM kecerahan & simpan ke NVS setelah slider berhenti
  if (localBlDirty) {
    applyBacklight(localBrightness);
    pendingBrightnessSave = true;
    lastBrightnessChangeMs = millis();
  }
  if (pendingBrightnessSave && (millis() - lastBrightnessChangeMs >= 1500)) {
    pendingBrightnessSave = false;
    prefs.putInt("bl", currentBrightness);
  }

  // 1b. Terapkan pengaturan buzzer dari APK & simpan ke NVS (debounce agar slider awet)
  static bool pendingBuzzerSave = false;
  static unsigned long lastBuzzerSaveMs = 0;
  if (localBzCfgDirty) {
    uiBuzzer = localBzCfg;
    pendingBuzzerSave = true;
    lastBuzzerSaveMs = millis();
    if (!uiBuzzer.master) {
      stopBuzzer();
    }
  }
  if (pendingBuzzerSave && (millis() - lastBuzzerSaveMs >= 1500UL)) {
    pendingBuzzerSave = false;
    prefs.putUChar("bz_cfg", packBuzzerConfig(uiBuzzer));
    prefs.putInt("bz_vol", uiBuzzer.volume);
  }
  if (localBzTestDirty) {
    playBuzzer(BZ_TEST);
  }

  // 2. Simpan perubahan mode standby ke NVS (dari APK)
  if (localModeDirty && localMode != uiStandbyMode) {
    if (uiStandbyMode != MODE_LYRICS) {
      uiLastNonLyricsMode = uiStandbyMode;
    }
    uiStandbyMode = localMode;
    if (uiStandbyMode != MODE_LYRICS) {
      uiLastNonLyricsMode = uiStandbyMode;
    }
    prefs.putInt("mode", uiStandbyMode);
    lastDrawnMochiMood = MOCHI_NONE;
    uiForceFull = true;
  }

  // 2b. Sensor Touch TTP223: Double-tap ganti mode standby, toggle Lirik saat navigasi, atau tutup popup
  bool touchDoubleTapped = pollTouchDoubleTap();
  if (touchDoubleTapped) {
    if (popupActive) {
      popupActive = false;
      lastDrawnMochiMood = MOCHI_NONE;
      uiForceFull = true;
      playBuzzer(BZ_TOUCH);
    } else {
      int nextMode;
      if (localConnected && localNav.active) {
        // Saat Google Maps aktif: double-tap beralih cepat Navigasi Penuh <-> Mode Lirik (+ Mini Nav)
        if (uiStandbyMode == MODE_LYRICS) {
          nextMode = (uiLastNonLyricsMode == MODE_LYRICS) ? MODE_SPEED : uiLastNonLyricsMode;
        } else {
          uiLastNonLyricsMode = uiStandbyMode;
          nextMode = MODE_LYRICS;
        }
      } else {
        nextMode = (uiStandbyMode + 1) % MODE_COUNT;
        if (nextMode != MODE_LYRICS) {
          uiLastNonLyricsMode = nextMode;
        }
      }
      uiStandbyMode = nextMode;
      portENTER_CRITICAL(&dataMux);
      sharedStandbyMode = nextMode;
      portEXIT_CRITICAL(&dataMux);
      prefs.putInt("mode", uiStandbyMode);
      lastDrawnMochiMood = MOCHI_NONE;
      uiForceFull = true;
      notifyBleStandbyMode(uiStandbyMode);
      playBuzzer(BZ_TOUCH);
      Serial.printf("[TOUCH] Double-tap! Mode -> %d (Nav:%d)\n", uiStandbyMode, localNav.active ? 1 : 0);
    }
  }

  // 3. Tampilkan popup notifikasi baru (Telepon / WhatsApp)
  if (localAlertDirty) {
    popupActive = true;
    popupStartMs = millis();
    popupDurationMs = prepareAlertPopup(localAlert);
    popupExpireMs = popupStartMs + popupDurationMs;
    playBuzzer((localAlert.kind == 'C') ? BZ_CALL : BZ_WA);
    drawStatusBar(localConnected, localTel);
    drawAlertPopup(localAlert);
    uiTel = localTel;
    return;
  }

  // 4. Tahan layar popup dengan progress bar halus & auto-page pesan panjang
  if (popupActive) {
    unsigned long now = millis();
    if (now >= popupExpireMs) {
      popupActive = false;
      lastDrawnMochiMood = MOCHI_NONE;
      uiForceFull = true;
    } else {
      updateAlertPopupLive(now - popupStartMs, popupDurationMs);
      if (strcmp(localTel.timeStr, uiTel.timeStr) != 0 || localTel.battery != uiTel.battery) {
        drawStatusBar(localConnected, localTel);
        uiTel = localTel;
      }
      delay(25);
      return;
    }
  }

  // Mode Lirik tetap bisa dipakai saat Google Maps aktif (dilengkapi Mini Bar Navigasi di atas!)
  bool navModeNow = localConnected && localNav.active && (uiStandbyMode != MODE_LYRICS);
  static unsigned long pendingModeSyncMs = 0;
  if (localConnected && !uiConnected) {
    pendingModeSyncMs = millis() + 1500UL;  // Sinkron mode ESP32 -> APK setelah CCCD aktif
    playBuzzer(BZ_BLE_CONN);
  } else if (!localConnected) {
    if (uiConnected) {
      playBuzzer(BZ_BLE_DISC);
    }
    pendingModeSyncMs = 0;
  }
  if (pendingModeSyncMs != 0 && millis() >= pendingModeSyncMs) {
    pendingModeSyncMs = 0;
    notifyBleStandbyMode(uiStandbyMode);
  }

  // Monitor peringatan suara Navigasi Maps & Baterai HP Lemah
  if (localNavDirty || !localConnected) {
    handleNavBuzzer(localConnected, localNav);
  }
  if (localTelDirty || !localConnected) {
    handleBatteryBuzzer(localConnected, localTel.battery);
  }
  if (navModeNow != uiNavMode || localConnected != uiConnected ||
      (uiStandbyMode == MODE_LYRICS && localNav.active != uiNav.active)) {
    uiNavMode = navModeNow;
    uiConnected = localConnected;
    lastDrawnMochiMood = MOCHI_NONE;
    uiForceFull = true;
  }

  // 5. Baca sensor MPU6050 & update animasi Mochi
  pollMpu6050();
  bool leanFooterDirty = false;
  if (!uiNavMode && uiStandbyMode == MODE_MOCHI && !uiForceFull) {
    updateMochiAnimation(localConnected, localTel.speedKmh, localMedia.playing);
    int leanNow = (int)roundf(mpuSmoothLean);
    leanFooterDirty = updateMochiFooterLeanState(leanNow);
  }

  bool hasAnyUpdate = uiForceFull || localConnDirty || localTelDirty ||
                      localNavDirty || localIconDirty || localMediaDirty ||
                      localLyricsDirty || leanFooterDirty;
  if (!hasAnyUpdate) {
    // Mode Mochi butuh loop cepat agar animasi ~35 FPS; mode lain 15 ms agar touch responsif
    delay((!uiNavMode && uiStandbyMode == MODE_MOCHI) ? 4 : 15);
    return;
  }

  // 6. Update Header Status Bar
  bool headerChanged = uiForceFull ||
                       strcmp(localTel.timeStr, uiTel.timeStr) != 0 ||
                       localTel.battery != uiTel.battery ||
                       localTel.gpsFix != uiTel.gpsFix;
  if (headerChanged) {
    drawStatusBar(localConnected, localTel);
  }

  bool mediaChanged = (localMedia.playing != uiMedia.playing) ||
                      strcmp(localMedia.title, uiMedia.title) != 0 ||
                      strcmp(localMedia.artist, uiMedia.artist) != 0;

  // 7. Render isi layar sesuai mode aktif
  if (uiNavMode) {
    if (uiForceFull) {
      tft.fillRect(0, 18, 160, 110, COLOR_BG);
      drawNavIconArea(localNav.hasIcon);
      drawNavDistanceArea(localNav);
      drawNavSpeedArea(localTel.speedKmh);
      drawNavEtaArea(localNav);
      drawNavStreetArea(localNav);
    } else {
      if (localIconDirty || localNav.hasIcon != uiNav.hasIcon) drawNavIconArea(localNav.hasIcon);
      if (strcmp(localNav.turnDistance, uiNav.turnDistance) != 0) drawNavDistanceArea(localNav);
      if (localTel.speedKmh != uiTel.speedKmh) drawNavSpeedArea(localTel.speedKmh);
      if (strcmp(localNav.eta, uiNav.eta) != 0 || strcmp(localNav.tripInfo, uiNav.tripInfo) != 0) {
        drawNavEtaArea(localNav);
      }
      if (strcmp(localNav.street, uiNav.street) != 0) drawNavStreetArea(localNav);
    }
  } else if (uiStandbyMode == MODE_MOCHI) {
    if (uiForceFull) {
      tft.fillRect(0, 18, 160, 110, COLOR_BG);
      lastDrawnMochiMood = MOCHI_NONE;
      updateMochiAnimation(localConnected, localTel.speedKmh, localMedia.playing);
      drawMochiFooter(localConnected, localTel, localMedia);
    } else {
      updateMochiAnimation(localConnected, localTel.speedKmh, localMedia.playing);
      if (leanFooterDirty || mediaChanged || localTel.speedKmh != uiTel.speedKmh ||
          strcmp(localTel.dateStr, uiTel.dateStr) != 0) {
        drawMochiFooter(localConnected, localTel, localMedia);
      }
    }
  } else if (uiStandbyMode == MODE_LYRICS) {
    bool navActiveInLyrics = localConnected && localNav.active;
    bool lyricBodyChanged = (localLyrics.status != uiLyrics.status) ||
                            strcmp(localLyrics.currentLine, uiLyrics.currentLine) != 0 ||
                            strcmp(localLyrics.nextLine, uiLyrics.nextLine) != 0;
    bool lyricProgChanged = (localLyrics.progressPct != uiLyrics.progressPct);
    bool topBarChanged = mediaChanged ||
                         (localTel.speedKmh != uiTel.speedKmh) ||
                         (navActiveInLyrics && (localIconDirty ||
                                                localNav.hasIcon != uiNav.hasIcon ||
                                                strcmp(localNav.turnDistance, uiNav.turnDistance) != 0 ||
                                                strcmp(localNav.street, uiNav.street) != 0 ||
                                                strcmp(localNav.tripInfo, uiNav.tripInfo) != 0));
    if (uiForceFull) {
      tft.fillRect(0, 18, 160, 110, COLOR_BG);
      drawLyricsScreenFull(localConnected, localTel, localNav, localMedia, localLyrics);
    } else {
      if (topBarChanged) {
        drawLyricsTopBar(localConnected, localTel, localNav, localMedia);
      }
      if (mediaChanged || lyricBodyChanged) {
        drawLyricsBody(navActiveInLyrics, localConnected, localMedia, localLyrics);
      }
      if (mediaChanged || lyricProgChanged) {
        drawLyricsProgressBar(navActiveInLyrics, localConnected, localMedia, localLyrics);
      }
    }
  } else if (uiStandbyMode == MODE_CLOCK) {
    bool showingMusicCard = localConnected && localMedia.playing && strlen(localMedia.title) > 0;
    if (uiForceFull) {
      tft.fillRect(0, 18, 160, 110, COLOR_BG);
      drawStandbyClock(localTel);
      drawBottomMediaOrStatusCard(localConnected, localTel, localMedia, true);
    } else {
      if (strcmp(localTel.timeStr, uiTel.timeStr) != 0 ||
          strcmp(localTel.dateStr, uiTel.dateStr) != 0) {
        drawStandbyClock(localTel);
      }
      if (mediaChanged || (!showingMusicCard &&
          (localTel.speedKmh != uiTel.speedKmh || strcmp(localTel.dateStr, uiTel.dateStr) != 0))) {
        drawBottomMediaOrStatusCard(localConnected, localTel, localMedia, true);
      }
    }
  } else {
    bool showingMusicCard = localConnected && localMedia.playing && strlen(localMedia.title) > 0;
    if (uiForceFull) {
      tft.fillRect(0, 18, 160, 110, COLOR_BG);
      drawStandbySpeed(localTel.speedKmh);
      drawBottomMediaOrStatusCard(localConnected, localTel, localMedia, false);
    } else {
      if (localTel.speedKmh != uiTel.speedKmh) drawStandbySpeed(localTel.speedKmh);
      if (mediaChanged || (!showingMusicCard && strcmp(localTel.dateStr, uiTel.dateStr) != 0)) {
        drawBottomMediaOrStatusCard(localConnected, localTel, localMedia, false);
      }
    }
  }

  uiTel = localTel;
  uiNav = localNav;
  uiMedia = localMedia;
  uiLyrics = localLyrics;
  uiForceFull = false;
}
