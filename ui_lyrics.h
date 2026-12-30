#pragma once

#include "config.h"
#include "types.h"
#include "lyric_font.h"
#include "ui_mochi.h"

// ===================== MODE LIRIK LAGU + MINI BAR NAVIGASI =====================
#define COLOR_LYRIC_NEXT    0x8C71  // Abu kebiruan untuk preview baris berikutnya
#define COLOR_LYRIC_NAV_BG  0x0103  // Hijau-biru gelap kontras untuk mini bar Maps
#define COLOR_LYRIC_TRACK   0x2124  // Track progress bar lagu

// Helper bungkus teks presisi berbasis piksel untuk Adafruit_GFX (canvas / tft)
static int lyrWrapLines(Adafruit_GFX& g, const GFXfont* font, const char* raw,
                        int maxWidthPx, int maxLines, char outLines[][36]) {
  int count = 0;
  String rem = String(raw);
  rem.trim();
  if (rem.length() == 0) return 0;

  g.setFont(font);
  g.setTextSize(1);
  g.setTextWrap(false);

  int16_t x1, y1;
  uint16_t w, h;

  while (rem.length() > 0 && count < maxLines) {
    g.getTextBounds(rem, 0, 0, &x1, &y1, &w, &h);
    String chunk;
    if ((int)w <= maxWidthPx) {
      chunk = rem;
      rem = "";
    } else {
      int bestEnd = 1;
      int lastSpace = -1;
      int scanLimit = min((int)rem.length(), 34);
      for (int i = 1; i <= scanLimit; i++) {
        String sub = rem.substring(0, i);
        g.getTextBounds(sub, 0, 0, &x1, &y1, &w, &h);
        if ((int)w > maxWidthPx) break;
        bestEnd = i;
        if (rem[i - 1] == ' ') lastSpace = i - 1;
      }

      int splitIdx = (lastSpace > 0) ? lastSpace : bestEnd;
      chunk = rem.substring(0, splitIdx);
      chunk.trim();
      rem = rem.substring(splitIdx);
      rem.trim();

      if (count == maxLines - 1 && rem.length() > 0) {
        while (chunk.length() > 1) {
          String testStr = chunk + "...";
          g.getTextBounds(testStr, 0, 0, &x1, &y1, &w, &h);
          if ((int)w <= maxWidthPx) {
            chunk = testStr;
            break;
          }
          chunk.remove(chunk.length() - 1);
          chunk.trim();
        }
      }
    }

    strncpy(outLines[count], chunk.c_str(), 35);
    outLines[count][35] = '\0';
    count++;
  }

  g.setFont(NULL);
  return count;
}

// Downsample ikon panah navigasi 48x48 1-bit -> 18x18 agar tajam di Mini Bar Navigasi
static void drawMiniNavArrow18(int dstX, int dstY, bool hasIcon) {
  if (!hasIcon) {
    tft.fillRoundRect(dstX, dstY, 18, 18, 3, COLOR_CARD_BG);
    tft.drawRoundRect(dstX, dstY, 18, 18, 3, COLOR_ARROW);
    tft.setFont(NULL);
    tft.setTextSize(1);
    tft.setTextColor(COLOR_ARROW);
    tft.setCursor(dstX + 1, dstY + 5);
    tft.print("NAV");
    return;
  }

  for (int dy = 0; dy < 18; dy++) {
    int sy0 = (dy * ICON_HEIGHT) / 18;
    int sy1 = ((dy + 1) * ICON_HEIGHT) / 18;
    if (sy1 <= sy0) sy1 = sy0 + 1;
    for (int dx = 0; dx < 18; dx++) {
      int sx0 = (dx * ICON_WIDTH) / 18;
      int sx1 = ((dx + 1) * ICON_WIDTH) / 18;
      if (sx1 <= sx0) sx1 = sx0 + 1;

      bool on = false;
      for (int sy = sy0; sy < sy1 && !on; sy++) {
        for (int sx = sx0; sx < sx1; sx++) {
          int bitIdx = sy * ICON_WIDTH + sx;
          if (uiIconBuf[bitIdx >> 3] & (0x80 >> (bitIdx & 7))) {
            on = true;
            break;
          }
        }
      }
      if (on) {
        tft.drawPixel(dstX + dx, dstY + dy, COLOR_ARROW);
      }
    }
  }
}

// Header atas Mode Lirik: Mini Navigasi (jika Maps aktif) atau Header Judul Lagu + Speed
static void drawLyricsTopBar(bool connected, const TelemetryState& tel,
                             const NavState& nav, const MediaState& media) {
  bool navActive = connected && nav.active;

  tft.setFont(NULL);
  tft.setTextSize(1);
  tft.setTextWrap(false);

  if (navActive) {
    // --- MINI BAR NAVIGASI (y = 18..40, 23 px) ---
    tft.fillRect(0, 18, 160, 22, COLOR_LYRIC_NAV_BG);
    tft.drawFastHLine(0, 40, 160, COLOR_ARROW);

    drawMiniNavArrow18(3, 20, nav.hasIcon);

    // Kanan atas: kecepatan km/h
    String spdStr = String(tel.speedKmh) + "km/h";
    int spdW = (int)spdStr.length() * 6;
    int spdX = 157 - spdW;
    tft.setTextColor(getSpeedColor(tel.speedKmh));
    tft.setCursor(spdX, 20);
    tft.print(spdStr);

    // Tengah atas: jarak belok (kuning terang)
    String dist = String(nav.turnDistance);
    dist.trim();
    if (dist.length() == 0) dist = "NAVIGASI";
    int maxDistW = spdX - 28;
    if (maxDistW > 12) {
      drawWrappedText(24, 20, maxDistW, 1, dist, COLOR_DISTANCE, 1);
    }

    // Bawah: nama jalan (putih terang)
    String street = String(nav.street);
    street.trim();
    if (street.length() == 0) {
      street = (strlen(nav.tripInfo) > 0) ? String(nav.tripInfo) : "Ikuti rute";
    }
    drawWrappedText(24, 30, 132, 1, street, COLOR_TEXT_MAIN, 1);
  } else {
    // --- HEADER JUDUL LAGU + SPEED (y = 18..36, 19 px) ---
    tft.fillRect(0, 18, 160, 18, COLOR_CARD_BG);
    tft.drawFastHLine(0, 36, 160, COLOR_DIVIDER);

    mDrawMiniMusicNote(tft, 5, 22, COLOR_MUSIC);

    int rightLimit = 156;
    if (connected) {
      String spdStr = String(tel.speedKmh) + " km/h";
      int spdW = (int)spdStr.length() * 6;
      int spdX = 156 - spdW;
      tft.setTextColor(tel.speedKmh >= 60 ? getSpeedColor(tel.speedKmh) : COLOR_TEXT_MUTED);
      tft.setCursor(spdX, 23);
      tft.print(spdStr);
      rightLimit = spdX - 4;
    }

    String title = (connected && media.playing && strlen(media.title) > 0)
                       ? String(media.title)
                       : "MODE LIRIK";
    int titleMaxW = rightLimit - 19;
    if (titleMaxW > 18) {
      drawWrappedText(19, 23, titleMaxW, 1, title, COLOR_MUSIC, 1);
    }
  }
}

// Progress bar tipis lagu di paling bawah layar
static void drawLyricsProgressBar(bool navActive, bool connected,
                                  const MediaState& media, const LyricsState& lyr) {
  int stripY = navActive ? 121 : 117;
  int stripH = navActive ? 7 : 11;
  int barY   = navActive ? 123 : 121;
  int barH   = navActive ? 3 : 4;

  tft.fillRect(0, stripY, 160, stripH, COLOR_BG);

  if (!connected || !media.playing) return;

  const int barX = 6;
  const int barW = 148;
  tft.fillRoundRect(barX, barY, barW, barH, 1, COLOR_LYRIC_TRACK);

  int pct = constrain(lyr.progressPct, 0, 100);
  int fillW = (pct * barW) / 100;
  if (fillW >= 2) {
    tft.fillRoundRect(barX, barY, fillW, barH, 1, COLOR_MUSIC);
  }
}

// Area utama lirik 160x80 (double-buffered pakai mochiCanvas -> NOL flicker & 0 byte RAM ekstra!)
static void drawLyricsBody(bool navActive, bool connected,
                           const MediaState& media, const LyricsState& lyr) {
  if (!mochiInitDone) initMochi();

  int areaY = navActive ? 41 : 37;
  Adafruit_GFX* g;
  int oy;
  if (mochiCanvas) {
    g = mochiCanvas;
    oy = 0;
    mochiCanvas->fillScreen(COLOR_BG);
  } else {
    g = &tft;
    oy = areaY;
    tft.fillRect(0, areaY, MOCHI_AREA_W, MOCHI_AREA_H, COLOR_BG);
  }

  g->setTextWrap(false);

  // --- Kasus 1: BLE belum terhubung ---
  if (!connected) {
    g->setFont(&LyricFont7pt);
    g->setTextSize(1);
    int16_t x1, y1;
    uint16_t w, h;
    String s1 = "Buka APK SmartNav";
    g->getTextBounds(s1, 0, 0, &x1, &y1, &w, &h);
    g->setTextColor(COLOR_MUSIC);
    g->setCursor((160 - (int)w) / 2 - x1, oy + 36);
    g->print(s1);

    g->setFont(NULL);
    String s2 = "untuk tampilkan lirik";
    g->setTextColor(COLOR_TEXT_MUTED);
    g->setCursor((160 - ((int)s2.length() * 6)) / 2, oy + 49);
    g->print(s2);

    if (mochiCanvas) tft.drawRGBBitmap(0, areaY, mochiCanvas->getBuffer(), MOCHI_AREA_W, MOCHI_AREA_H);
    return;
  }

  // --- Kasus 2: Tidak ada lagu yang diputar ---
  if (!media.playing || strlen(media.title) == 0) {
    mDrawMiniMusicNote(*g, 74, oy + 14, COLOR_MUSIC);
    g->setFont(&LyricFont7pt);
    g->setTextSize(1);
    int16_t x1, y1;
    uint16_t w, h;
    String s1 = "Putar Lagu di HP";
    g->getTextBounds(s1, 0, 0, &x1, &y1, &w, &h);
    g->setTextColor(COLOR_TEXT_MAIN);
    g->setCursor((160 - (int)w) / 2 - x1, oy + 44);
    g->print(s1);

    g->setFont(NULL);
    String s2 = "Spotify / YT Music";
    g->setTextColor(COLOR_TEXT_MUTED);
    g->setCursor((160 - ((int)s2.length() * 6)) / 2, oy + 56);
    g->print(s2);

    if (mochiCanvas) tft.drawRGBBitmap(0, areaY, mochiCanvas->getBuffer(), MOCHI_AREA_W, MOCHI_AREA_H);
    return;
  }

  // --- Kasus 3: Sedang mencari lirik di LRCLIB ---
  if (lyr.status == LYRIC_LOADING) {
    char titleLines[2][36];
    int tc = lyrWrapLines(*g, &LyricFont7pt, media.title, 144, 2, titleLines);
    g->setFont(&LyricFont7pt);
    g->setTextSize(1);
    g->setTextColor(COLOR_TEXT_MAIN);
    int baseY = (tc == 1) ? 30 : 22;
    for (int i = 0; i < tc; i++) {
      int16_t x1, y1; uint16_t w, h;
      g->getTextBounds(titleLines[i], 0, 0, &x1, &y1, &w, &h);
      g->setCursor((160 - (int)w) / 2 - x1, oy + baseY + i * 15);
      g->print(titleLines[i]);
    }
    g->setFont(NULL);
    String msg = "Mencari lirik...";
    g->setTextColor(COLOR_MUSIC);
    g->setCursor((160 - ((int)msg.length() * 6)) / 2, oy + 56);
    g->print(msg);

    if (mochiCanvas) tft.drawRGBBitmap(0, areaY, mochiCanvas->getBuffer(), MOCHI_AREA_W, MOCHI_AREA_H);
    return;
  }

  // --- Kasus 4: Lirik tidak tersedia / instrumental ---
  if (lyr.status == LYRIC_NOT_FOUND || lyr.status == LYRIC_NONE) {
    char titleLines[2][36];
    int tc = lyrWrapLines(*g, &LyricFont7pt, media.title, 144, 2, titleLines);
    g->setFont(&LyricFont7pt);
    g->setTextSize(1);
    g->setTextColor(COLOR_TEXT_MAIN);
    int baseY = (tc == 1) ? 26 : 19;
    for (int i = 0; i < tc; i++) {
      int16_t x1, y1; uint16_t w, h;
      g->getTextBounds(titleLines[i], 0, 0, &x1, &y1, &w, &h);
      g->setCursor((160 - (int)w) / 2 - x1, oy + baseY + i * 15);
      g->print(titleLines[i]);
    }
    g->setFont(NULL);
    if (strlen(media.artist) > 0) {
      String art = String(media.artist);
      if ((int)art.length() > 24) art = art.substring(0, 21) + "...";
      g->setTextColor(COLOR_MUSIC);
      g->setCursor((160 - ((int)art.length() * 6)) / 2, oy + 47);
      g->print(art);
    }
    String info = (strlen(lyr.currentLine) > 0) ? String(lyr.currentLine) : "Lirik tidak tersedia";
    if ((int)info.length() > 24) info = info.substring(0, 21) + "...";
    g->setTextColor(COLOR_TEXT_MUTED);
    g->setCursor((160 - ((int)info.length() * 6)) / 2, oy + 62);
    g->print(info);

    if (mochiCanvas) tft.drawRGBBitmap(0, areaY, mochiCanvas->getBuffer(), MOCHI_AREA_W, MOCHI_AREA_H);
    return;
  }

  // --- Kasus 5: Lirik aktif (Synced / Auto-Scroll Plain) ---
  char curLines[4][36];
  char nxtLines[2][36];

  const char* activeText = (strlen(lyr.currentLine) > 0) ? lyr.currentLine : "~ ~ ~";
  int curCount = lyrWrapLines(*g, &LyricFont7pt, activeText, 144, 4, curLines);
  if (curCount < 1) {
    strcpy(curLines[0], "~ ~ ~");
    curCount = 1;
  }

  int maxNextLines = 0;
  if (curCount <= 2) maxNextLines = 2;
  else if (curCount == 3) maxNextLines = 1;

  int nxtCount = 0;
  if (maxNextLines > 0 && strlen(lyr.nextLine) > 0) {
    nxtCount = lyrWrapLines(*g, &LyricFont7pt, lyr.nextLine, 144, maxNextLines, nxtLines);
  }

  const int lineStep = 15;
  int curBlockH = curCount * lineStep;
  int gapH = (nxtCount > 0) ? 5 : 0;
  int nxtBlockH = nxtCount * lineStep;
  int totalH = curBlockH + gapH + nxtBlockH;

  int topY = (MOCHI_AREA_H - totalH) / 2;
  if (topY < 3) topY = 3;

  // Strip aksen vertikal cyan di sisi kiri baris aktif
  uint16_t accent = (lyr.status == LYRIC_PLAIN) ? COLOR_DISTANCE : COLOR_MUSIC;
  int barTop = oy + topY + 1;
  int barHeight = curBlockH - 3;
  if (barHeight < 10) barHeight = 10;
  g->fillRoundRect(4, barTop, 3, barHeight, 1, accent);

  // Gambar baris lirik aktif (Putih terang, font LyricFont7pt ~10px)
  g->setFont(&LyricFont7pt);
  g->setTextSize(1);
  g->setTextColor(COLOR_TEXT_MAIN);
  for (int i = 0; i < curCount; i++) {
    int baseY = oy + topY + 11 + (i * lineStep);
    g->setCursor(11, baseY);
    g->print(curLines[i]);
  }

  // Gambar preview baris berikutnya (Abu kebiruan lembut agar tidak menyaingi baris aktif)
  if (nxtCount > 0) {
    g->setTextColor(COLOR_LYRIC_NEXT);
    int nxtTopY = topY + curBlockH + gapH;
    for (int i = 0; i < nxtCount; i++) {
      int baseY = oy + nxtTopY + 11 + (i * lineStep);
      if (baseY <= oy + MOCHI_AREA_H - 2) {
        g->setCursor(11, baseY);
        g->print(nxtLines[i]);
      }
    }
  }

  g->setFont(NULL);

  if (mochiCanvas) {
    tft.drawRGBBitmap(0, areaY, mochiCanvas->getBuffer(), MOCHI_AREA_W, MOCHI_AREA_H);
  }
}

static void drawLyricsScreenFull(bool connected, const TelemetryState& tel,
                                 const NavState& nav, const MediaState& media,
                                 const LyricsState& lyr) {
  bool navActive = connected && nav.active;
  drawLyricsTopBar(connected, tel, nav, media);
  drawLyricsBody(navActive, connected, media, lyr);
  drawLyricsProgressBar(navActive, connected, media, lyr);
}
