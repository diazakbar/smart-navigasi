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

// ===================== POPUP NOTIFIKASI TELEPON & WA (BESAR + KONTRAS SIANG) =====================
#define ALERT_CARD_BG    0x0000  // Hitam pekat agar kontras maksimal di bawah matahari
#define ALERT_DIVIDER    0x39E7  // Garis pemisah halus tapi jelas
#define ALERT_WA_EMERALD 0x07EC  // Hijau emerald cerah khas WhatsApp
#define ALERT_CALL_RED   0xF800  // Merah terang telepon masuk
#define ALERT_BAR_TRACK  0x2124  // Track progress bar gelap

static char alertLines[9][32];
static int alertLineCount = 0;
static int alertTotalPages = 1;
static int alertCurPage = 0;
static int alertLastBarW = -1;
static char alertCurKind = 'W';

static void drawWhatsAppBadge(int cx, int cy) {
  tft.fillCircle(cx, cy, 8, ALERT_WA_EMERALD);
  // Ikon balon chat putih tegas di dalam lingkaran hijau
  tft.fillRoundRect(cx - 4, cy - 4, 8, 6, 2, COLOR_TEXT_MAIN);
  tft.fillTriangle(cx - 4, cy + 1, cx - 4, cy + 4, cx - 1, cy + 2, COLOR_TEXT_MAIN);
  tft.drawPixel(cx - 2, cy - 1, ALERT_WA_EMERALD);
  tft.drawPixel(cx,     cy - 1, ALERT_WA_EMERALD);
  tft.drawPixel(cx + 2, cy - 1, ALERT_WA_EMERALD);
}

static void drawCallBadge(int cx, int cy) {
  tft.fillCircle(cx, cy, 8, ALERT_CALL_RED);
  // Ikon gagang telepon putih tegas
  tft.fillCircle(cx - 2, cy - 2, 2, COLOR_TEXT_MAIN);
  tft.fillCircle(cx + 2, cy + 2, 2, COLOR_TEXT_MAIN);
  tft.drawLine(cx - 2, cy - 2, cx + 2, cy + 2, COLOR_TEXT_MAIN);
  tft.drawLine(cx - 3, cy - 1, cx + 1, cy + 3, COLOR_TEXT_MAIN);
}

// Memecah isi pesan menjadi baris-baris presisi menggunakan lebar piksel font FreeSans9pt7b
static void splitAlertMessageLines(const char* rawMsg) {
  alertLineCount = 0;
  String rem = String(rawMsg);
  rem.trim();
  if (rem.length() == 0) rem = "Pesan baru";

  const int maxWidthPx = 140;
  const int maxTotalLines = 9;  // Maks 3 halaman x 3 baris besar

  tft.setFont(&FreeSans9pt7b);
  tft.setTextSize(1);
  tft.setTextWrap(false);

  int16_t x1, y1;
  uint16_t w, h;

  while (rem.length() > 0 && alertLineCount < maxTotalLines) {
    tft.getTextBounds(rem, 0, 0, &x1, &y1, &w, &h);
    String chunk;

    if ((int)w <= maxWidthPx) {
      chunk = rem;
      rem = "";
    } else {
      int bestEnd = 1;
      int lastSpace = -1;
      int maxScan = min((int)rem.length(), 30);
      for (int i = 1; i <= maxScan; i++) {
        String sub = rem.substring(0, i);
        tft.getTextBounds(sub, 0, 0, &x1, &y1, &w, &h);
        if ((int)w > maxWidthPx) break;
        bestEnd = i;
        if (rem[i - 1] == ' ') lastSpace = i - 1;
      }

      int splitIdx = (lastSpace > 0) ? lastSpace : bestEnd;
      chunk = rem.substring(0, splitIdx);
      chunk.trim();
      rem = rem.substring(splitIdx);
      rem.trim();

      if (alertLineCount == maxTotalLines - 1 && rem.length() > 0) {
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

    strncpy(alertLines[alertLineCount], chunk.c_str(), 31);
    alertLines[alertLineCount][31] = '\0';
    alertLineCount++;
  }

  tft.setFont(NULL);
  alertTotalPages = (alertLineCount + 2) / 3;  // 3 baris besar per halaman
  if (alertTotalPages < 1) alertTotalPages = 1;
  if (alertTotalPages > 3) alertTotalPages = 3;
}

static void drawAlertPageBadge(int page, int totalPages) {
  tft.fillRect(128, 25, 26, 13, ALERT_CARD_BG);
  if (totalPages <= 1) return;
  uint16_t badgeColor = (alertCurKind == 'C') ? ALERT_CALL_RED : ALERT_WA_EMERALD;
  tft.fillRoundRect(129, 26, 24, 11, 3, badgeColor);
  tft.setFont(NULL);
  tft.setTextSize(1);
  tft.setTextColor(COLOR_BG);
  tft.setCursor(132, 28);
  tft.print(page + 1);
  tft.print("/");
  tft.print(totalPages);
}

static void drawAlertBodyPage(int page) {
  tft.fillRect(10, 47, 146, 69, ALERT_CARD_BG);

  int startIdx = page * 3;
  int linesOnPage = alertLineCount - startIdx;
  if (linesOnPage > 3) linesOnPage = 3;
  if (linesOnPage < 0) linesOnPage = 0;

  if (alertCurKind == 'C' && page == 0) {
    // Tampilan khusus Telepon Masuk: tegas & mudah dilihat sekilas di jalan
    drawSmoothWrappedText(13, 72, 140, 1, 18, &FreeSansBold9pt7b,
                          "TELEPON MASUK", ALERT_CALL_RED);
    String callText = (alertLineCount > 0) ? String(alertLines[0]) : "Panggilan masuk...";
    drawSmoothWrappedText(13, 98, 140, 1, 18, &FreeSans9pt7b,
                          callText, COLOR_TEXT_MAIN);
    return;
  }

  // Baseline vertikal seimbang (1 baris: tengah, 2 baris: atas-bawah tengah, 3 baris: penuh lega)
  int baseY;
  if (linesOnPage == 1) {
    baseY = 86;
  } else if (linesOnPage == 2) {
    baseY = 74;
  } else {
    baseY = 64;
  }

  tft.setFont(&FreeSans9pt7b);
  tft.setTextSize(1);
  tft.setTextWrap(false);
  tft.setTextColor(COLOR_TEXT_MAIN);  // Putih murni agar maksimal terbaca siang hari

  for (int i = 0; i < linesOnPage; i++) {
    tft.setCursor(13, baseY + (i * 20));
    tft.print(alertLines[startIdx + i]);
  }
  tft.setFont(NULL);
}

static unsigned long prepareAlertPopup(const AlertState& alert) {
  alertCurKind = alert.kind;
  alertCurPage = 0;
  alertLastBarW = -1;
  splitAlertMessageLines(alert.message);

  if (alert.kind == 'C') return 6500UL;
  if (alertTotalPages >= 3) return 11500UL;  // 3 halaman: ~3.8 detik per halaman
  if (alertTotalPages == 2) return 8500UL;   // 2 halaman: ~4.25 detik per halaman
  return 5500UL;                             // 1 halaman: 5.5 detik
}

static void drawAlertPopup(const AlertState& alert) {
  bool isCall = (alert.kind == 'C');
  uint16_t accent = isCall ? ALERT_CALL_RED : ALERT_WA_EMERALD;

  // Kartu hitam pekat kontras tinggi + border aksen modern
  tft.fillRect(0, 18, 160, 110, COLOR_BG);
  tft.fillRoundRect(2, 20, 156, 106, 7, ALERT_CARD_BG);
  tft.drawRoundRect(2, 20, 156, 106, 7, accent);

  // Strip aksen vertikal tegas di kiri kartu
  tft.fillRoundRect(5, 25, 3, 90, 1, accent);

  // Ikon bulat WhatsApp / Telepon
  if (isCall) {
    drawCallBadge(19, 33);
  } else {
    drawWhatsAppBadge(19, 33);
  }

  // Nama pengirim besar tebal (warna aksen cerah agar langsung terbedakan dari isi pesan putih)
  int senderMaxW = (alertTotalPages > 1) ? 94 : 122;
  drawSmoothWrappedText(32, 39, senderMaxW, 1, 14, &FreeSansBold9pt7b,
                        String(alert.sender), accent);

  drawAlertPageBadge(0, alertTotalPages);

  // Garis pemisah tipis antara header dan isi pesan besar
  tft.drawFastHLine(12, 45, 141, ALERT_DIVIDER);

  // Isi pesan besar (FreeSans9pt7b, 3 baris per halaman)
  drawAlertBodyPage(0);

  // Progress bar countdown tebal (4px) agar tetap jelas di siang hari
  tft.fillRoundRect(12, 119, 138, 4, 2, ALERT_BAR_TRACK);
  tft.fillRoundRect(12, 119, 138, 4, 2, accent);
  alertLastBarW = 138;
}

static void updateAlertPopupLive(unsigned long elapsedMs, unsigned long totalMs) {
  if (totalMs == 0) return;

  // Pindah halaman otomatis (mendukung 1, 2, atau 3 halaman)
  if (alertTotalPages > 1) {
    int targetPage = (int)((elapsedMs * (unsigned long)alertTotalPages) / totalMs);
    if (targetPage >= alertTotalPages) targetPage = alertTotalPages - 1;
    if (targetPage != alertCurPage) {
      alertCurPage = targetPage;
      drawAlertPageBadge(alertCurPage, alertTotalPages);
      drawAlertBodyPage(alertCurPage);
    }
  }

  // Update progress bar countdown secara halus tanpa flicker
  const int barMaxW = 138;
  long remain = (long)totalMs - (long)elapsedMs;
  if (remain < 0) remain = 0;
  int barW = (int)((remain * barMaxW) / (long)totalMs);
  if (barW < 0) barW = 0;
  if (barW > barMaxW) barW = barMaxW;

  if (alertLastBarW < 0 || barW < alertLastBarW) {
    int clearStart = 12 + barW;
    int clearW = (alertLastBarW < 0 ? barMaxW : alertLastBarW) - barW;
    if (clearW > 0) {
      tft.fillRect(clearStart, 119, clearW, 4, ALERT_BAR_TRACK);
    }
    alertLastBarW = barW;
  }
}
