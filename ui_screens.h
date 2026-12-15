#pragma once

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include "config.h"
#include "types.h"

// ===================== HELPER GAMBAR TEKS & IKON =====================
static void drawWrappedText(int x, int y, int maxWidthPx, int maxLines,
                            const String& text, uint16_t color, uint8_t textSize) {
  tft.setFont(NULL);
  tft.setTextColor(color);
  tft.setTextSize(textSize);
  tft.setTextWrap(false);

  int charWidth = 6 * textSize;
  int lineHeight = 8 * textSize + 2;
  int maxChars = maxWidthPx / charWidth;
  if (maxChars < 1) return;

  String remaining = text;
  remaining.trim();

  for (int line = 0; line < maxLines && remaining.length() > 0; line++) {
    String chunk;
    if ((int)remaining.length() <= maxChars) {
      chunk = remaining;
      remaining = "";
    } else {
      int splitIdx = remaining.lastIndexOf(' ', maxChars);
      if (splitIdx <= 0) splitIdx = maxChars;
      chunk = remaining.substring(0, splitIdx);
      remaining = remaining.substring(splitIdx);
      remaining.trim();

      if (line == maxLines - 1 && remaining.length() > 0) {
        if ((int)chunk.length() >= maxChars - 2) {
          chunk = chunk.substring(0, maxChars - 3);
        }
        chunk += "...";
      }
    }

    tft.setCursor(x, y + (line * lineHeight));
    tft.print(chunk);
  }
}

static void drawSmoothWrappedText(int x, int baselineY, int maxWidthPx, int maxLines,
                                  int lineHeight, const GFXfont* font,
                                  const String& text, uint16_t color) {
  tft.setFont(font);
  tft.setTextSize(1);
  tft.setTextColor(color);
  tft.setTextWrap(false);

  String remaining = text;
  remaining.trim();

  for (int line = 0; line < maxLines && remaining.length() > 0; line++) {
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds(remaining, 0, 0, &x1, &y1, &w, &h);

    String chunk;
    if ((int)w <= maxWidthPx) {
      chunk = remaining;
      remaining = "";
    } else {
      int bestEnd = 1;
      int lastSpace = -1;
      for (int i = 1; i <= (int)remaining.length(); i++) {
        String sub = remaining.substring(0, i);
        tft.getTextBounds(sub, 0, 0, &x1, &y1, &w, &h);
        if ((int)w > maxWidthPx) break;
        bestEnd = i;
        if (remaining[i - 1] == ' ') lastSpace = i - 1;
      }

      int splitIdx = (lastSpace > 0) ? lastSpace : bestEnd;
      chunk = remaining.substring(0, splitIdx);
      chunk.trim();
      remaining = remaining.substring(splitIdx);
      remaining.trim();

      if (line == maxLines - 1 && remaining.length() > 0) {
        while (chunk.length() > 1) {
          String testStr = chunk + "...";
          tft.getTextBounds(testStr, 0, 0, &x1, &y1, &w, &h);
          if ((int)w <= maxWidthPx) {
            chunk = testStr;
            break;
          }
          chunk.remove(chunk.length() - 1);
          chunk.trim();
        }
      }
    }

    tft.setCursor(x, baselineY + (line * lineHeight));
    tft.print(chunk);
  }

  tft.setFont(NULL);
}

static void drawMusicNoteIcon(int x, int y, uint16_t color) {
  tft.fillCircle(x + 2, y + 10, 2, color);
  tft.fillCircle(x + 9, y + 9, 2, color);
  tft.drawFastVLine(x + 4, y + 2, 8, color);
  tft.drawFastVLine(x + 11, y + 1, 8, color);
  tft.drawLine(x + 4, y + 2, x + 11, y + 1, color);
  tft.drawLine(x + 4, y + 3, x + 11, y + 2, color);
}

// ===================== SPLASH SCREEN & STATUS BAR =====================
static void drawSplashScreen() {
  tft.fillScreen(COLOR_BG);

  int16_t x1, y1;
  uint16_t w, h;
  tft.setFont(&FreeSansBold12pt7b);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_ARROW);
  tft.getTextBounds("SMART NAV", 0, 0, &x1, &y1, &w, &h);
  tft.setCursor((160 - (int)w) / 2 - x1, 58);
  tft.print("SMART NAV");

  tft.setFont(NULL);
  tft.setTextColor(COLOR_TEXT_MUTED);
  tft.setTextSize(1);
  tft.setCursor(18, 72);
  tft.print("Menyiapkan BLE v3...");
}

static void drawStatusBar(bool connected, const TelemetryState& tel) {
  tft.fillRect(0, 0, 160, 17, COLOR_HEADER_BG);
  tft.drawFastHLine(0, 17, 160, COLOR_DIVIDER);

  tft.setFont(NULL);
  tft.setTextSize(1);
  tft.setTextWrap(false);

  tft.setTextColor(COLOR_TEXT_MAIN);
  tft.setCursor(4, 5);
  tft.print(tel.timeStr);

  uint16_t bleColor = connected ? COLOR_OK : COLOR_WARN;
  tft.fillCircle(52, 8, 3, bleColor);
  tft.setTextColor(bleColor);
  tft.setCursor(58, 5);
  tft.print(connected ? "BLE" : "WAIT");

  if (connected) {
    uint16_t gpsColor = tel.gpsFix ? COLOR_OK : COLOR_TEXT_MUTED;
    tft.setTextColor(gpsColor);
    tft.setCursor(92, 5);
    tft.print("GPS");
  }

  if (connected && tel.battery >= 0) {
    uint16_t batColor = (tel.battery <= 20) ? COLOR_WARN : COLOR_SPEED_LOW;
    String batStr = String(tel.battery) + "%";
    int bx = 156 - (batStr.length() * 6);
    tft.setTextColor(batColor);
    tft.setCursor(bx, 5);
    tft.print(batStr);
  }
}

// ===================== KARTU BAWAH STANDBY (MUSIK / STATUS) =====================
static void drawBottomMediaOrStatusCard(bool connected, const TelemetryState& tel,
                                        const MediaState& media, bool showSpeedInStatus) {
  tft.fillRoundRect(8, 86, 144, 34, 5, COLOR_CARD_BG);

  if (connected && media.playing && strlen(media.title) > 0) {
    tft.drawRoundRect(8, 86, 144, 34, 5, COLOR_MUSIC);
    drawMusicNoteIcon(14, 96, COLOR_MUSIC);

    drawWrappedText(31, 92, 116, 1, String(media.title), COLOR_TEXT_MAIN, 1);
    String sub = (strlen(media.artist) > 0) ? String(media.artist) : "Now Playing";
    drawWrappedText(31, 105, 116, 1, sub, COLOR_MUSIC, 1);
    return;
  }

  tft.drawRoundRect(8, 86, 144, 34, 5, connected ? COLOR_OK : COLOR_DIVIDER);
  tft.setFont(NULL);
  tft.setTextSize(1);

  if (connected) {
    if (showSpeedInStatus) {
      String top = String(tel.speedKmh) + " km/h";
      int tx = (160 - (top.length() * 6)) / 2;
      tft.setTextColor(getSpeedColor(tel.speedKmh));
      tft.setCursor(tx, 93);
      tft.print(top);
    } else {
      tft.setTextColor(COLOR_OK);
      tft.setCursor(38, 93);
      tft.print("SIAP NAVIGASI");
    }

    String sub = String(tel.dateStr);
    int sx = (160 - (sub.length() * 6)) / 2;
    if (sx < 12) sx = 12;
    tft.setTextColor(COLOR_TEXT_MUTED);
    tft.setCursor(sx, 106);
    tft.print(sub);
  } else {
    tft.setTextColor(COLOR_DISTANCE);
    tft.setCursor(26, 93);
    tft.print("Buka APK SmartNav");
    tft.setTextColor(COLOR_TEXT_MUTED);
    tft.setCursor(38, 106);
    tft.print("BLE: " BLE_DEVICE_NAME);
  }
}

// ===================== MODE STANDBY 0: SPEEDOMETER =====================
static void drawStandbySpeed(int speedKmh) {
  tft.fillRect(0, 18, 160, 66, COLOR_BG);

  String spdStr = String(speedKmh);
  uint16_t spdColor = getSpeedColor(speedKmh);

  int16_t x1, y1;
  uint16_t w, h;
  tft.setFont(&FreeSansBold24pt7b);
  tft.setTextSize(1);
  tft.setTextWrap(false);
  tft.getTextBounds(spdStr, 0, 0, &x1, &y1, &w, &h);
  int startX = (160 - (int)w) / 2 - x1;

  tft.setTextColor(spdColor);
  tft.setCursor(startX, 58);
  tft.print(spdStr);

  tft.setFont(&FreeSans9pt7b);
  tft.getTextBounds("km/h", 0, 0, &x1, &y1, &w, &h);
  int unitX = (160 - (int)w) / 2 - x1;
  tft.setTextColor(COLOR_TEXT_MUTED);
  tft.setCursor(unitX, 77);
  tft.print("km/h");

  tft.setFont(NULL);
}

// ===================== MODE STANDBY 2: JAM DIGITAL =====================
static void drawStandbyClock(const TelemetryState& tel) {
  tft.fillRect(0, 18, 160, 66, COLOR_BG);

  String timeStr = String(tel.timeStr);
  int16_t x1, y1;
  uint16_t w, h;

  tft.setFont(&FreeSansBold24pt7b);
  tft.setTextSize(1);
  tft.setTextWrap(false);
  tft.getTextBounds(timeStr, 0, 0, &x1, &y1, &w, &h);
  int tx = (160 - (int)w) / 2 - x1;
  if (tx < 2) tx = 2;

  tft.setTextColor(COLOR_TEXT_MAIN);
  tft.setCursor(tx, 58);
  tft.print(timeStr);

  String dateStr = String(tel.dateStr);
  tft.setFont(&FreeSans9pt7b);
  tft.getTextBounds(dateStr, 0, 0, &x1, &y1, &w, &h);
  int dx = (160 - (int)w) / 2 - x1;
  if (dx < 4) dx = 4;
  tft.setTextColor(COLOR_SPEED_LOW);
  tft.setCursor(dx, 77);
  tft.print(dateStr);

  tft.setFont(NULL);
}

// ===================== MODE NAVIGASI AKTIF =====================
static void drawNavIconArea(bool hasIcon) {
  tft.fillRoundRect(5, 21, 52, 52, 5, COLOR_BG);
  tft.drawRoundRect(5, 21, 52, 52, 5, COLOR_DIVIDER);

  if (hasIcon) {
    tft.drawBitmap(7, 23, uiIconBuf, ICON_WIDTH, ICON_HEIGHT, COLOR_ARROW, COLOR_BG);
  } else {
    tft.setFont(NULL);
    tft.setTextSize(1);
    tft.setTextColor(COLOR_TEXT_MUTED);
    tft.setCursor(22, 43);
    tft.print("NAV");
  }
}

static void drawNavDistanceArea(const NavState& nav) {
  tft.fillRect(61, 19, 99, 23, COLOR_BG);

  String dist = String(nav.turnDistance);
  dist.trim();
  if (dist.length() == 0) dist = "NAV";

  int16_t x1, y1;
  uint16_t w, h;
  tft.setTextSize(1);
  tft.setTextWrap(false);
  tft.setTextColor(COLOR_DISTANCE);

  tft.setFont(&FreeSansBold12pt7b);
  tft.getTextBounds(dist, 0, 0, &x1, &y1, &w, &h);
  if ((int)w <= 94) {
    tft.setCursor(63 - x1, 38);
    tft.print(dist);
    tft.setFont(NULL);
    return;
  }

  tft.setFont(&FreeSansBold9pt7b);
  tft.getTextBounds(dist, 0, 0, &x1, &y1, &w, &h);
  if ((int)w <= 94) {
    tft.setCursor(63 - x1, 36);
    tft.print(dist);
    tft.setFont(NULL);
    return;
  }

  drawWrappedText(63, 21, 94, 2, dist, COLOR_DISTANCE, 1);
}

static void drawNavSpeedArea(int speedKmh) {
  tft.fillRect(61, 42, 99, 20, COLOR_BG);

  String spdStr = String(speedKmh);
  uint16_t spdColor = getSpeedColor(speedKmh);

  int16_t x1, y1;
  uint16_t w, h;
  tft.setFont(&FreeSansBold12pt7b);
  tft.setTextSize(1);
  tft.setTextWrap(false);
  tft.getTextBounds(spdStr, 0, 0, &x1, &y1, &w, &h);

  tft.setTextColor(spdColor);
  tft.setCursor(63 - x1, 59);
  tft.print(spdStr);

  tft.setFont(NULL);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_TEXT_MUTED);
  tft.setCursor(63 + (int)w + 5, 51);
  tft.print("km/h");
}

static void drawNavEtaArea(const NavState& nav) {
  tft.fillRect(61, 63, 99, 13, COLOR_BG);

  String meta = "";
  if (strlen(nav.eta) > 0) {
    meta = "ETA " + String(nav.eta);
  } else if (strlen(nav.tripInfo) > 0) {
    meta = String(nav.tripInfo);
  }

  if (meta.length() > 0) {
    drawWrappedText(63, 65, 94, 1, meta, COLOR_TEXT_MUTED, 1);
  }
}

static void drawNavStreetArea(const NavState& nav) {
  tft.drawFastHLine(0, 77, 160, COLOR_DIVIDER);
  tft.fillRect(0, 78, 160, 50, COLOR_BG);

  String instr = String(nav.street);
  instr.trim();
  if (instr.length() == 0) {
    instr = (strlen(nav.tripInfo) > 0) ? String(nav.tripInfo) : "Ikuti rute";
  }

  drawSmoothWrappedText(6, 96, 148, 2, 20, &FreeSans9pt7b, instr, COLOR_TEXT_MAIN);
}

// ===================== POPUP NOTIFIKASI TELEPON & WA =====================
static void drawAlertPopup(const AlertState& alert) {
  bool isCall = (alert.kind == 'C');
  uint16_t accent = isCall ? COLOR_WARN : COLOR_OK;

  tft.fillRect(0, 18, 160, 110, COLOR_BG);
  tft.fillRoundRect(5, 22, 150, 102, 7, COLOR_CARD_BG);
  tft.drawRoundRect(5, 22, 150, 102, 7, accent);
  tft.drawRoundRect(6, 23, 148, 100, 6, accent);

  tft.fillRoundRect(12, 28, 136, 16, 4, accent);
  tft.setFont(NULL);
  tft.setTextSize(1);
  tft.setTextColor(isCall ? COLOR_TEXT_MAIN : COLOR_BG);
  String label = isCall ? "TELEPON MASUK" : "WHATSAPP";
  int lx = (160 - (label.length() * 6)) / 2;
  tft.setCursor(lx, 32);
  tft.print(label);

  drawSmoothWrappedText(12, 64, 136, 1, 18, &FreeSansBold9pt7b,
                        String(alert.sender), COLOR_TEXT_MAIN);

  drawSmoothWrappedText(12, 86, 136, 2, 18, &FreeSans9pt7b,
                        String(alert.message), COLOR_TEXT_MUTED);
}
