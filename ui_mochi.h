#pragma once

/*
 * MOCHI v2 - Animasi mata hidup & smooth
 *
 * Teknik yang dipakai:
 * - Double buffering: semua digambar dulu ke canvas RAM 160x80 (GFXcanvas16, ~25 KB),
 *   lalu dikirim sekaligus ke TFT -> TANPA flicker.
 * - Fisika pegas (spring): ukuran mata, arah lirikan, lompatan, & "pop" bergerak
 *   kenyal seperti mochi (ada sedikit overshoot), bukan ganti frame patah-patah.
 * - Squash & stretch: mata memipih/memanjang saat melompat.
 * - Kedip natural (tutup cepat, buka pelan, kadang kedip ganda) terpisah dari ekspresi.
 * - Lirikan mata acak (saccade) + napas halus saat diam.
 * - Partikel: not musik melayang, "Zzz" saat ngantuk, kilau saat senang/love,
 *   garis angin saat ngebut.
 * - Reaksi event: senang saat HP terhubung, sedih saat terputus,
 *   kaget saat kena polisi tidur, melotot saat ngerem, miring ikut nikung.
 */

#include <math.h>
#include "config.h"
#include "types.h"
#include "mpu_sensor.h"
#include "ui_screens.h"

// ===================== KONFIGURASI ANIMASI =====================
#define MOCHI_AREA_Y        18     // Area mata: y=18..97 (footer mulai y=99)
#define MOCHI_AREA_W        160
#define MOCHI_AREA_H        80
#define MOCHI_FOOTER_Y      99     // Area footer: y=99..127 (29 px, pakai buffer mochiCanvas)
#define MOCHI_FOOTER_H      29
#define MOCHI_LEAN_ENTER    10     // Mulai tampilkan indikator miring di >= 10 deg
#define MOCHI_LEAN_EXIT     6      // Kembali lurus baru di <= 6 deg (hysteresis anti-kedip)
#define MOCHI_FRAME_MS      28     // ~35 FPS (pakai canvas)
#define MOCHI_FRAME_MS_SLOW 80     // Fallback jika RAM canvas gagal dialokasi

#define MOCHI_EYE_LX        50     // Titik tengah mata kiri (koordinat canvas)
#define MOCHI_EYE_RX        110    // Titik tengah mata kanan
#define MOCHI_EYE_CY        40
#define MOCHI_EYE_W         36
#define MOCHI_EYE_H         42
#define MOCHI_LOOK_X_PX     16.0f  // Jangkauan lirikan horizontal
#define MOCHI_LOOK_Y_PX     8.0f   // Jangkauan lirikan vertikal
#define MOCHI_MAX_PARTICLES 12

enum MochiShape : uint8_t {
  MSHAPE_NORMAL,
  MSHAPE_HEART,
  MSHAPE_CROSS,  // > <  (kaget)
  MSHAPE_RING    // O O  (melotot)
};

enum MochiParticleType : uint8_t {
  MPART_NOTE,
  MPART_NOTE2,
  MPART_ZZZ,
  MPART_SPARKLE
};

struct MochiSpring {
  float x;
  float v;
};

struct MochiEye {
  MochiSpring w;
  MochiSpring h;
  float happy;
};

struct MochiTarget {
  float wL, hL, wR, hR;
  float happyL, happyR;
  float slant;  // + = marah/fokus (alis turun ke dalam), - = sedih
  float lid;    // 0..1 kelopak atas turun (ngantuk)
  float lookX, lookY;
  float tilt;   // beda tinggi mata kiri/kanan (kepala miring)
  uint16_t color;
  MochiShape shape;
};

struct MochiParticle {
  float x, y, vx, vy;
  float life, maxLife;
  uint8_t type;
  bool alive;
};

// ===================== STATE ANIMASI MOCHI =====================
MochiMood mochiMood = MOCHI_NORMAL;
MochiMood lastDrawnMochiMood = MOCHI_NONE;  // MOCHI_NONE = paksa gambar ulang segera

static GFXcanvas16* mochiCanvas = nullptr;
static bool mochiInitDone = false;

static MochiEye mEyeL = {{MOCHI_EYE_W, 0}, {MOCHI_EYE_H, 0}, 0};
static MochiEye mEyeR = {{MOCHI_EYE_W, 0}, {MOCHI_EYE_H, 0}, 0};
static MochiSpring mLookX = {0, 0};
static MochiSpring mLookY = {0, 0};
static MochiSpring mTilt = {0, 0};
static MochiSpring mBounce = {0, 0};
static MochiSpring mPop = {1, 0};
static float mSlant = 0.0f;
static float mLid = 0.0f;
static float mColR = 0.0f, mColG = 63.0f, mColB = 31.0f;  // RGB565 komponen (cyan)
static MochiShape mShape = MSHAPE_NORMAL;

static unsigned long mLastFrameMs = 0;
static float mTime = 0.0f;

// Kedip
static bool mBlinking = false;
static bool mDoubleBlinkPending = false;
static unsigned long mBlinkStart = 0;
static unsigned long mNextBlink = 0;

// Lirikan (saccade)
static float mGazeX = 0.0f, mGazeY = 0.0f;
static unsigned long mNextSaccade = 0;

// Aksi iseng saat diam
static MochiMood mIdleAction = MOCHI_NORMAL;
static unsigned long mIdleUntil = 0;
static unsigned long mNextIdle = 0;
static float mCuriousDir = 0.6f;

// Event koneksi & reaksi sensor
static MochiMood mEventMood = MOCHI_NONE;
static unsigned long mEventUntil = 0;
static int mPrevConn = -1;
static unsigned long mSeenReactUntil = 0;

// Partikel
static MochiParticle mParticles[MOCHI_MAX_PARTICLES];
static unsigned long mNextNoteSpawn = 0;
static unsigned long mNextZSpawn = 0;
static unsigned long mNextSparkle = 0;
static float mSpeedPhase = 0.0f;

// ===================== HELPER MATEMATIKA & WARNA =====================
static inline void mSpringStep(MochiSpring& s, float target, float k, float d, float dt) {
  // Semi-implicit Euler + substep agar stabil walau frame telat
  int steps = (dt > 0.017f) ? ((dt > 0.04f) ? 4 : 2) : 1;
  float h = dt / steps;
  for (int i = 0; i < steps; i++) {
    float a = k * (target - s.x) - d * s.v;
    s.v += a * h;
    s.x += s.v * h;
  }
}

static inline float mApproach(float x, float target, float rate, float dt) {
  return x + (target - x) * (1.0f - expf(-rate * dt));
}

static inline float mRandF(float a, float b) {
  return a + (b - a) * (random(0, 10001) / 10000.0f);
}

static inline int mRound(float v) {
  return (int)lroundf(v);
}

static inline uint16_t mDim(uint16_t c, float f) {
  if (f < 0.0f) f = 0.0f;
  if (f > 1.0f) f = 1.0f;
  uint16_t r = (uint16_t)(((c >> 11) & 0x1F) * f);
  uint16_t g = (uint16_t)(((c >> 5) & 0x3F) * f);
  uint16_t b = (uint16_t)((c & 0x1F) * f);
  return (r << 11) | (g << 5) | b;
}

static inline uint16_t mPack565(float r, float g, float b) {
  int ri = constrain(mRound(r), 0, 31);
  int gi = constrain(mRound(g), 0, 63);
  int bi = constrain(mRound(b), 0, 31);
  return (uint16_t)((ri << 11) | (gi << 5) | bi);
}

// ===================== HELPER GAMBAR =====================
static void mThickLine(Adafruit_GFX& g, float x0, float y0, float x1, float y1,
                       float th, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = sqrtf(dx * dx + dy * dy);
  int rr = mRound(th * 0.5f);
  if (len < 0.5f) {
    g.fillCircle(mRound(x0), mRound(y0), rr, c);
    return;
  }
  float nx = -dy / len * th * 0.5f;
  float ny = dx / len * th * 0.5f;
  g.fillTriangle(mRound(x0 + nx), mRound(y0 + ny), mRound(x0 - nx), mRound(y0 - ny),
                 mRound(x1 - nx), mRound(y1 - ny), c);
  g.fillTriangle(mRound(x0 + nx), mRound(y0 + ny), mRound(x1 - nx), mRound(y1 - ny),
                 mRound(x1 + nx), mRound(y1 + ny), c);
  g.fillCircle(mRound(x0), mRound(y0), rr, c);
  g.fillCircle(mRound(x1), mRound(y1), rr, c);
}

static void mDrawEyeNormal(Adafruit_GFX& g, float cx, float cy, float w, float h,
                           float happy, float slant, float lid, bool isLeft,
                           uint16_t color, float lookX) {
  int iw = mRound(w);
  int ih = mRound(h);
  if (iw < 4) iw = 4;
  if (ih < 3) ih = 3;
  int x = mRound(cx - iw * 0.5f);
  int y = mRound(cy - ih * 0.5f);
  int r = min(iw, ih) / 2 - 1;
  if (r > 14) r = 14;
  if (r < 0) r = 0;

  // 1. Badan mata
  g.fillRoundRect(x, y, iw, ih, r, color);

  // 2. Kilau (glint) ikut sedikit arah lirikan
  if (ih >= 16) {
    int gr = (ih >= 30) ? 4 : 3;
    int gx = x + mRound(iw * 0.30f + lookX * 0.15f);
    int gy = y + mRound(ih * 0.27f);
    g.fillCircle(gx, gy, gr, COLOR_TEXT_MAIN);
    if (ih >= 30) g.fillCircle(gx + gr + 4, gy + gr + 3, 1, COLOR_TEXT_MAIN);
  }

  // 3. Kelopak atas (ngantuk)
  if (lid > 0.02f) {
    int lh = mRound(ih * lid);
    g.fillRect(x - 1, y - 1, iw + 2, lh + 1, COLOR_BG);
  }

  // 4. Alis miring (marah/fokus = turun ke dalam, sedih = turun ke luar)
  if (fabsf(slant) > 0.02f) {
    int drop = mRound(ih * 0.6f * fabsf(slant));
    bool innerDown = (slant > 0.0f);
    bool rightSideDown = isLeft ? innerDown : !innerDown;
    if (rightSideDown) {
      g.fillTriangle(x - 2, y - 2, x + iw + 2, y - 2, x + iw + 2, y - 2 + drop, COLOR_BG);
    } else {
      g.fillTriangle(x - 2, y - 2, x + iw + 2, y - 2, x - 2, y - 2 + drop, COLOR_BG);
    }
  }

  // 5. Pipi senang (^ ^): lengkungan gelap naik dari bawah
  if (happy > 0.02f) {
    int off = mRound(ih * 0.62f * happy);
    int cw = iw + 6;
    g.fillRoundRect(x - 3, y + ih - off, cw, cw, cw / 2, COLOR_BG);
  }
}

static void mDrawHeart(Adafruit_GFX& g, float cx, float cy, float s, uint16_t color) {
  int r = mRound(9.0f * s);
  float dx = 8.0f * s, up = 4.0f * s;
  g.fillCircle(mRound(cx - dx), mRound(cy - up), r, color);
  g.fillCircle(mRound(cx + dx), mRound(cy - up), r, color);
  g.fillTriangle(mRound(cx - 17.0f * s), mRound(cy - 1.0f * s),
                 mRound(cx + 17.0f * s), mRound(cy - 1.0f * s),
                 mRound(cx), mRound(cy + 18.0f * s), color);
  g.fillCircle(mRound(cx - dx - 2.0f * s), mRound(cy - up - 3.0f * s),
               max(1, mRound(2.5f * s)), COLOR_TEXT_MAIN);
}

static void mDrawCross(Adafruit_GFX& g, float cx, float cy, float s, bool isLeft, uint16_t color) {
  float ax = isLeft ? -11.0f : 11.0f;  // Kiri ">" , Kanan "<"
  mThickLine(g, cx + ax * s, cy - 12.0f * s, cx - ax * s, cy, 6.0f * s, color);
  mThickLine(g, cx - ax * s, cy, cx + ax * s, cy + 12.0f * s, 6.0f * s, color);
}

static void mDrawRing(Adafruit_GFX& g, float cx, float cy, float s, float lookX, uint16_t color) {
  g.fillCircle(mRound(cx), mRound(cy), mRound(19.0f * s), color);
  g.fillCircle(mRound(cx), mRound(cy), mRound(12.0f * s), COLOR_BG);
  g.fillCircle(mRound(cx + lookX * 0.2f), mRound(cy), max(2, mRound(4.5f * s)), COLOR_TEXT_MAIN);
}

static void mDrawNote(Adafruit_GFX& g, int x, int y, bool dbl, uint16_t c) {
  if (dbl) {
    g.fillCircle(x + 1, y + 9, 2, c);
    g.fillCircle(x + 8, y + 8, 2, c);
    g.drawFastVLine(x + 3, y + 1, 8, c);
    g.drawFastVLine(x + 10, y, 8, c);
    g.drawLine(x + 3, y + 1, x + 10, y, c);
    g.drawLine(x + 3, y + 2, x + 10, y + 1, c);
  } else {
    g.fillCircle(x + 2, y + 8, 2, c);
    g.drawFastVLine(x + 4, y, 8, c);
    g.drawLine(x + 4, y, x + 7, y + 3, c);
    g.drawLine(x + 5, y, x + 8, y + 3, c);
  }
}

// ===================== PARTIKEL =====================
static void mSpawn(uint8_t type, float x, float y, float vx, float vy, float life) {
  for (int i = 0; i < MOCHI_MAX_PARTICLES; i++) {
    MochiParticle& p = mParticles[i];
    if (!p.alive) {
      p.x = x; p.y = y; p.vx = vx; p.vy = vy;
      p.life = life; p.maxLife = life;
      p.type = type; p.alive = true;
      return;
    }
  }
}

static void mUpdateParticles(float dt) {
  for (int i = 0; i < MOCHI_MAX_PARTICLES; i++) {
    MochiParticle& p = mParticles[i];
    if (!p.alive) continue;
    float age = p.maxLife - p.life;
    p.x += p.vx * dt + sinf(age * 5.0f + i) * 0.35f;  // goyang melayang
    p.y += p.vy * dt;
    p.life -= dt;
    if (p.life <= 0.0f || p.y < -16.0f) p.alive = false;
  }
}

static void mDrawParticles(Adafruit_GFX& g, int oy) {
  for (int i = 0; i < MOCHI_MAX_PARTICLES; i++) {
    MochiParticle& p = mParticles[i];
    if (!p.alive) continue;
    float age = p.maxLife - p.life;
    float fadeIn = constrain(age / 0.25f, 0.0f, 1.0f);
    float fadeOut = constrain(p.life / (p.maxLife * 0.45f), 0.0f, 1.0f);
    float fade = fadeIn * fadeOut;
    int x = mRound(p.x);
    int y = mRound(p.y) + oy;

    switch (p.type) {
      case MPART_NOTE:
      case MPART_NOTE2:
        mDrawNote(g, x, y, p.type == MPART_NOTE2, mDim(COLOR_MUSIC, fade));
        break;

      case MPART_ZZZ: {
        g.setFont(NULL);
        g.setTextWrap(false);
        g.setTextSize(age > p.maxLife * 0.45f ? 2 : 1);
        g.setTextColor(mDim(COLOR_TEXT_MUTED, fade));
        g.setCursor(x, y);
        g.print(age > p.maxLife * 0.45f ? "Z" : "z");
        break;
      }

      case MPART_SPARKLE: {
        int s = mRound(1.0f + 3.0f * sinf(PI * constrain(age / p.maxLife, 0.0f, 1.0f)));
        uint16_t c = (i & 1) ? COLOR_TEXT_MAIN : COLOR_DISTANCE;
        g.drawFastHLine(x - s, y, s * 2 + 1, c);
        g.drawFastVLine(x, y - s, s * 2 + 1, c);
        break;
      }
    }
  }
}

// ===================== INISIALISASI =====================
static void initMochi() {
  if (mochiInitDone) return;
  mochiInitDone = true;

  mochiCanvas = new GFXcanvas16(MOCHI_AREA_W, MOCHI_AREA_H);
  if (mochiCanvas != nullptr && mochiCanvas->getBuffer() == nullptr) {
    delete mochiCanvas;
    mochiCanvas = nullptr;
  }
  if (mochiCanvas) {
    Serial.printf("[MOCHI] Canvas %dx%d siap (smooth mode). Free heap: %u\n",
                  MOCHI_AREA_W, MOCHI_AREA_H, ESP.getFreeHeap());
  } else {
    Serial.println("[MOCHI] RAM tidak cukup untuk canvas, pakai mode langsung (lebih lambat).");
  }

  for (int i = 0; i < MOCHI_MAX_PARTICLES; i++) mParticles[i].alive = false;

  unsigned long now = millis();
  mNextBlink = now + 1500;
  mNextSaccade = now + 1200;
  mNextIdle = now + 3500;
}

// ===================== OTAK MOCHI: PILIH EKSPRESI =====================
static void mUpdateBlink(unsigned long now) {
  if (mBlinking || now < mNextBlink) return;
  mBlinking = true;
  mBlinkStart = now;
  if (mDoubleBlinkPending) {
    mDoubleBlinkPending = false;
    mNextBlink = now + random(2200, 5200);
  } else if (random(0, 100) < 22) {
    mDoubleBlinkPending = true;
    mNextBlink = now + 320;
  } else {
    mNextBlink = now + random(2200, 5200);
  }
}

static float mBlinkAmount(unsigned long now) {
  if (!mBlinking) return 0.0f;
  unsigned long t = now - mBlinkStart;
  if (t < 70) {
    float p = t / 70.0f;
    return p * p;  // tutup cepat
  }
  if (t < 110) return 1.0f;
  if (t < 270) {
    float p = 1.0f - (t - 110) / 160.0f;
    return p * p * p;  // buka pelan (ease-out)
  }
  mBlinking = false;
  return 0.0f;
}

static void mUpdateSaccade(unsigned long now) {
  if (now < mNextSaccade) return;
  int r = random(0, 100);
  if (r < 35) {
    mGazeX = 0.0f;
    mGazeY = 0.0f;
  } else if (r < 75) {
    mGazeX = mRandF(-0.35f, 0.35f);
    mGazeY = mRandF(-0.3f, 0.3f);
  } else {
    mGazeX = mRandF(-1.0f, 1.0f);
    mGazeY = mRandF(-0.7f, 0.7f);
  }
  mNextSaccade = now + random(900, 3200);
}

static MochiMood mIdleMood(unsigned long now, bool music) {
  if (mIdleAction != MOCHI_NORMAL && now >= mIdleUntil) {
    mIdleAction = MOCHI_NORMAL;
    mNextIdle = now + random(2500, 6000);
  }

  if (mIdleAction == MOCHI_NORMAL && now >= mNextIdle) {
    int r = random(0, 100);
    int happyChance = music ? 40 : 22;
    unsigned long dur = 0;

    if (r < happyChance) {
      mIdleAction = MOCHI_HAPPY;
      dur = random(1300, 2300);
      mBounce.v -= 110.0f;  // lompat kecil kegirangan
    } else if (r < happyChance + 14) {
      mIdleAction = MOCHI_CURIOUS;
      mCuriousDir = random(0, 2) ? 0.6f : -0.6f;
      dur = random(1400, 2200);
    } else if (r < happyChance + 24) {
      mIdleAction = MOCHI_WINK;
      dur = 900;
    } else if (r < happyChance + 33) {
      mIdleAction = MOCHI_LOVE;
      dur = 1500;
    } else if (r < happyChance + 50) {
      mIdleAction = random(0, 2) ? MOCHI_LEFT : MOCHI_RIGHT;
      dur = random(900, 1500);
    } else {
      mNextIdle = now + random(2000, 5000);
      return MOCHI_NORMAL;
    }
    mIdleUntil = now + dur;
  }
  return mIdleAction;
}

static void mBuildTarget(MochiMood mood, int speedKmh, int leanDeg, bool music, MochiTarget& t) {
  t.wL = t.wR = MOCHI_EYE_W;
  t.hL = t.hR = MOCHI_EYE_H;
  t.happyL = t.happyR = 0.0f;
  t.slant = 0.0f;
  t.lid = 0.0f;
  t.tilt = 0.0f;
  t.lookX = mGazeX * MOCHI_LOOK_X_PX;
  t.lookY = mGazeY * MOCHI_LOOK_Y_PX;
  t.color = COLOR_MOCHI_EYE;
  t.shape = MSHAPE_NORMAL;

  switch (mood) {
    case MOCHI_HAPPY:
      t.wL = t.wR = 38;
      t.hL = t.hR = 40;
      t.happyL = t.happyR = 1.0f;
      t.lookX *= 0.3f;
      t.lookY = -3.0f;
      t.color = COLOR_ARROW;
      break;

    case MOCHI_WINK:
      t.wR = 38;
      t.hR = 16;
      t.happyR = 1.0f;
      t.happyL = 0.15f;
      t.lookX = 3.0f;
      t.lookY = -1.0f;
      t.tilt = -2.0f;
      t.color = COLOR_ARROW;
      break;

    case MOCHI_LOVE:
      t.shape = MSHAPE_HEART;
      t.lookX = 0.0f;
      t.lookY = 0.0f;
      t.color = COLOR_MOCHI_LOVE;
      break;

    case MOCHI_LEFT:
      t.lookX = -0.95f * MOCHI_LOOK_X_PX;
      t.lookY = mGazeY * 0.3f * MOCHI_LOOK_Y_PX;
      break;

    case MOCHI_RIGHT:
      t.lookX = 0.95f * MOCHI_LOOK_X_PX;
      t.lookY = mGazeY * 0.3f * MOCHI_LOOK_Y_PX;
      break;

    case MOCHI_CURIOUS:
      t.wL = 40; t.hL = 48;
      t.wR = 34; t.hR = 30;
      t.tilt = -3.0f;
      t.lookX = mCuriousDir * MOCHI_LOOK_X_PX;
      t.lookY = -2.0f;
      break;

    case MOCHI_SAD:
      t.hL = t.hR = 36;
      t.slant = -0.6f;
      t.lookX = 0.0f;
      t.lookY = 5.0f;
      t.color = mDim(COLOR_MOCHI_EYE, 0.65f);
      break;

    case MOCHI_SPEED:
      t.wL = t.wR = 40;
      t.hL = t.hR = 26;
      t.slant = 0.5f;
      t.lookX = 0.0f;
      t.lookY = -2.0f;
      t.color = (speedKmh >= 60) ? getSpeedColor(speedKmh) : COLOR_DISTANCE;
      break;

    case MOCHI_LEAN: {
      float ln = constrain(leanDeg / 30.0f, -1.0f, 1.0f);
      float a = fabsf(ln);
      t.lookX = ln * MOCHI_LOOK_X_PX;
      t.lookY = 1.0f;
      t.tilt = ln * 7.0f;
      t.slant = 0.35f * a;
      t.hL = t.hR = MOCHI_EYE_H - 6.0f * a;
      if (abs(leanDeg) >= 25) t.color = COLOR_DISTANCE;
      break;
    }

    case MOCHI_SHOCK:
      t.shape = MSHAPE_CROSS;
      t.lookX = 0.0f;
      t.lookY = 0.0f;
      t.color = COLOR_MOCHI_SHOCK;
      break;

    case MOCHI_BRAKE:
      t.shape = MSHAPE_RING;
      t.lookX = 0.0f;
      t.lookY = 2.0f;
      t.color = COLOR_WARN;
      break;

    case MOCHI_SLEEPY: {
      t.lid = 0.55f + 0.08f * sinf(mTime * 1.3f);
      float nod = fmodf(mTime, 9.0f);
      if (nod > 7.0f && nod < 8.4f) t.lid = 0.93f;  // sesekali "ketiduran"
      t.lookX *= 0.2f;
      t.lookY = 4.0f;
      t.color = COLOR_TEXT_MUTED;
      break;
    }

    default:
      break;
  }

  if (music && t.shape == MSHAPE_NORMAL && mood != MOCHI_SPEED && mood != MOCHI_LEAN) {
    t.lookX += sinf(mTime * PI) * 3.0f;  // goyang kiri-kanan ikut lagu
  }
}

// ===================== RENDER FRAME =====================
static void updateMochiAnimation(bool connected, int speedKmh, bool musicPlaying) {
  if (!mochiInitDone) initMochi();

  unsigned long now = millis();
  bool force = (lastDrawnMochiMood == MOCHI_NONE);
  unsigned long frameMs = mochiCanvas ? MOCHI_FRAME_MS : MOCHI_FRAME_MS_SLOW;
  if (!force && (now - mLastFrameMs) < frameMs) return;

  float dt = (mLastFrameMs == 0) ? 0.03f : (now - mLastFrameMs) / 1000.0f;
  if (dt > 0.08f) dt = 0.08f;  // cegah lompatan setelah popup / mode navigasi
  mLastFrameMs = now;
  mTime += dt;

  int leanInt = (int)roundf(mpuSmoothLean);

  // --- Event koneksi HP ---
  int connNow = connected ? 1 : 0;
  if (mPrevConn >= 0 && connNow != mPrevConn) {
    if (connNow) {
      mEventMood = MOCHI_HAPPY;
      mEventUntil = now + 2000;
      mBounce.v -= 170.0f;
      for (int i = 0; i < 5; i++) mSpawn(MPART_SPARKLE, mRandF(14, 146), mRandF(6, 72), 0, 0, mRandF(0.5f, 0.9f));
    } else {
      mEventMood = MOCHI_SAD;
      mEventUntil = now + 2200;
    }
  }
  mPrevConn = connNow;

  // --- Impuls fisik dari sensor MPU6050 ---
  if (mpuAvailable && mpuReactUntilMs != mSeenReactUntil && now < mpuReactUntilMs) {
    mSeenReactUntil = mpuReactUntilMs;
    if (mpuReactMood == MOCHI_SHOCK) {
      mBounce.v -= 180.0f;   // terlonjak
    } else if (mpuReactMood == MOCHI_BRAKE) {
      mLookY.v += 140.0f;    // mata "terdorong" ke depan
    } else if (mpuReactMood == MOCHI_SPEED) {
      mBounce.v += 60.0f;    // tertekan ke belakang saat tarik gas
    }
  }

  // --- Pilih ekspresi (prioritas) ---
  MochiMood target;
  if (mpuAvailable && now < mpuReactUntilMs && mpuReactMood != MOCHI_NONE) {
    target = mpuReactMood;
  } else if (mEventMood != MOCHI_NONE && now < mEventUntil) {
    target = mEventMood;
  } else if (mpuAvailable && abs(leanInt) >= 10) {
    target = MOCHI_LEAN;
  } else if (connected && speedKmh >= 60) {
    target = MOCHI_SPEED;
  } else if (!connected && !mpuAvailable) {
    target = MOCHI_SLEEPY;
  } else {
    target = mIdleMood(now, musicPlaying);
  }
  mochiMood = target;

  mUpdateBlink(now);
  mUpdateSaccade(now);

  MochiTarget t;
  mBuildTarget(mochiMood, speedKmh, leanInt, musicPlaying, t);

  // --- Fisika pegas & smoothing ---
  if (t.shape != mShape) {
    mShape = t.shape;
    mPop.x = 0.55f;  // efek "pop" kenyal saat ganti bentuk
    mPop.v = 0.0f;
  }

  mSpringStep(mEyeL.w, t.wL, 220.0f, 20.0f, dt);
  mSpringStep(mEyeL.h, t.hL, 220.0f, 20.0f, dt);
  mSpringStep(mEyeR.w, t.wR, 220.0f, 20.0f, dt);
  mSpringStep(mEyeR.h, t.hR, 220.0f, 20.0f, dt);
  mEyeL.happy = mApproach(mEyeL.happy, t.happyL, 12.0f, dt);
  mEyeR.happy = mApproach(mEyeR.happy, t.happyR, 12.0f, dt);
  mSlant = mApproach(mSlant, t.slant, 10.0f, dt);
  mLid = mApproach(mLid, t.lid, 9.0f, dt);
  mSpringStep(mLookX, t.lookX, 260.0f, 26.0f, dt);
  mSpringStep(mLookY, t.lookY, 260.0f, 26.0f, dt);
  mSpringStep(mTilt, t.tilt, 140.0f, 18.0f, dt);
  mSpringStep(mBounce, 0.0f, 180.0f, 11.0f, dt);
  mSpringStep(mPop, 1.0f, 320.0f, 14.0f, dt);

  mColR = mApproach(mColR, (float)((t.color >> 11) & 0x1F), 8.0f, dt);
  mColG = mApproach(mColG, (float)((t.color >> 5) & 0x3F), 8.0f, dt);
  mColB = mApproach(mColB, (float)(t.color & 0x1F), 8.0f, dt);
  uint16_t eyeColor = mPack565(mColR, mColG, mColB);

  // --- Napas / goyang ikut musik ---
  bool idleish = (mochiMood == MOCHI_NORMAL || mochiMood == MOCHI_HAPPY ||
                  mochiMood == MOCHI_WINK || mochiMood == MOCHI_LOVE ||
                  mochiMood == MOCHI_CURIOUS || mochiMood == MOCHI_LEFT ||
                  mochiMood == MOCHI_RIGHT);
  float breath;
  if (mochiMood == MOCHI_SLEEPY) {
    breath = sinf(mTime * 1.3f) * 2.0f;
  } else if (musicPlaying && idleish) {
    breath = -fabsf(sinf(mTime * PI * 2.0f)) * 3.0f;  // bounce ~120 BPM
  } else {
    breath = sinf(mTime * 1.85f) * 1.2f;
  }

  // --- Spawn partikel ---
  bool calm = !(mochiMood == MOCHI_SHOCK || mochiMood == MOCHI_BRAKE ||
                mochiMood == MOCHI_SLEEPY || mochiMood == MOCHI_SPEED);
  if (musicPlaying && connected && calm && now >= mNextNoteSpawn) {
    float nx = random(0, 2) ? mRandF(138, 150) : mRandF(4, 14);
    mSpawn(random(0, 2) ? MPART_NOTE : MPART_NOTE2, nx, 66, mRandF(-5, 5), mRandF(-26, -18), 2.6f);
    mNextNoteSpawn = now + random(700, 1400);
  }
  if (mochiMood == MOCHI_SLEEPY && now >= mNextZSpawn) {
    mSpawn(MPART_ZZZ, 130, 24, 9, -10, 2.4f);
    mNextZSpawn = now + 1300;
  }
  bool sparkly = (mochiMood == MOCHI_LOVE) || (mEventMood == MOCHI_HAPPY && now < mEventUntil);
  if (sparkly && now >= mNextSparkle) {
    mSpawn(MPART_SPARKLE, mRandF(10, 150), mRandF(4, 74), 0, 0, mRandF(0.5f, 0.8f));
    mNextSparkle = now + random(120, 260);
  }
  mUpdateParticles(dt);

  // --- Hitung geometri akhir mata ---
  float blink = (mShape == MSHAPE_NORMAL) ? mBlinkAmount(now) : 0.0f;
  float stretch = constrain(-mBounce.v * 0.0022f, -0.18f, 0.18f);  // squash & stretch
  float persp = constrain(mLookX.x / MOCHI_LOOK_X_PX, -1.0f, 1.0f) * 0.07f;
  float pop = mPop.x;

  float wl = mEyeL.w.x * (1.0f - stretch * 0.6f) * (1.0f + 0.12f * blink) * pop;
  float wr = mEyeR.w.x * (1.0f - stretch * 0.6f) * (1.0f + 0.12f * blink) * pop;
  float hl = mEyeL.h.x * (1.0f + stretch) * (1.0f - persp) * (1.0f - blink) * pop;
  float hr = mEyeR.h.x * (1.0f + stretch) * (1.0f + persp) * (1.0f - blink) * pop;
  if (hl < 3.0f) hl = 3.0f;
  if (hr < 3.0f) hr = 3.0f;

  float jx = (mShape == MSHAPE_CROSS) ? mRandF(-2.0f, 2.0f) : 0.0f;  // gemetar kaget
  float baseY = MOCHI_EYE_CY + mLookY.x + mBounce.x + breath;
  float lx = MOCHI_EYE_LX + mLookX.x + jx;
  float rx = MOCHI_EYE_RX + mLookX.x + jx;
  float ly = baseY - mTilt.x;
  float ry = baseY + mTilt.x;

  // --- Gambar ke canvas (atau langsung ke TFT jika fallback) ---
  Adafruit_GFX* g;
  int oy;
  if (mochiCanvas) {
    g = mochiCanvas;
    oy = 0;
    mochiCanvas->fillScreen(COLOR_BG);
  } else {
    g = &tft;
    oy = MOCHI_AREA_Y;
    tft.fillRect(0, MOCHI_AREA_Y, MOCHI_AREA_W, MOCHI_AREA_H, COLOR_BG);
  }

  // Garis angin saat ngebut (digambar di belakang mata)
  if (mochiMood == MOCHI_SPEED) {
    mSpeedPhase += dt * (90.0f + speedKmh * 1.5f);
    uint16_t lc = mDim(eyeColor, 0.45f);
    for (int i = 0; i < 7; i++) {
      float x = 180.0f - fmodf(mSpeedPhase + i * 53.0f, 200.0f);
      int y = 6 + i * 11 + (i % 2) * 3;
      int len = 10 + (i * 7) % 16;
      g->drawFastHLine(mRound(x), oy + y, len, lc);
    }
  }

  switch (mShape) {
    case MSHAPE_HEART: {
      float s = pop * (1.0f + 0.1f * sinf(mTime * 10.0f));  // detak jantung
      mDrawHeart(*g, lx, ly + oy, s, eyeColor);
      mDrawHeart(*g, rx, ry + oy, s, eyeColor);
      break;
    }
    case MSHAPE_CROSS:
      mDrawCross(*g, lx, ly + oy, pop, true, eyeColor);
      mDrawCross(*g, rx, ry + oy, pop, false, eyeColor);
      break;
    case MSHAPE_RING:
      mDrawRing(*g, lx, ly + oy, pop, mLookX.x, eyeColor);
      mDrawRing(*g, rx, ry + oy, pop, mLookX.x, eyeColor);
      break;
    default:
      mDrawEyeNormal(*g, lx, ly + oy, wl, hl, mEyeL.happy, mSlant, mLid, true, eyeColor, mLookX.x);
      mDrawEyeNormal(*g, rx, ry + oy, wr, hr, mEyeR.happy, mSlant, mLid, false, eyeColor, mLookX.x);
      break;
  }

  mDrawParticles(*g, oy);

  // --- Kirim 1 frame utuh ke layar (tanpa flicker) ---
  if (mochiCanvas) {
    tft.drawRGBBitmap(0, MOCHI_AREA_Y, mochiCanvas->getBuffer(), MOCHI_AREA_W, MOCHI_AREA_H);
  }

  lastDrawnMochiMood = mochiMood;
}

// ===================== FOOTER MOCHI (DOUBLE-BUFFERED, ANTI-BENTROK) =====================
static bool mFooterLeaning = false;

static bool updateMochiFooterLeanState(int leanNow) {
  if (!mpuAvailable) {
    bool changed = mFooterLeaning;
    mFooterLeaning = false;
    return changed;
  }
  bool prev = mFooterLeaning;
  int absLean = abs(leanNow);
  if (!mFooterLeaning && absLean >= MOCHI_LEAN_ENTER) {
    mFooterLeaning = true;
  } else if (mFooterLeaning && absLean <= MOCHI_LEAN_EXIT) {
    mFooterLeaning = false;
  }
  if (prev != mFooterLeaning) return true;
  if (mFooterLeaning && abs(leanNow - lastDisplayedLean) >= 2) return true;
  return false;
}

static void mDrawMiniMusicNote(Adafruit_GFX& g, int x, int y, uint16_t color) {
  g.fillCircle(x + 2, y + 7, 2, color);
  g.fillCircle(x + 8, y + 6, 2, color);
  g.drawFastVLine(x + 4, y + 1, 6, color);
  g.drawFastVLine(x + 10, y, 6, color);
  g.drawLine(x + 4, y + 1, x + 10, y, color);
  g.drawLine(x + 4, y + 2, x + 10, y + 1, color);
}

static void mDrawSingleLineText(Adafruit_GFX& g, int x, int y, int maxWidthPx,
                                const String& text, uint16_t color) {
  int maxChars = maxWidthPx / 6;
  if (maxChars < 1) return;
  String out = text;
  out.trim();
  if ((int)out.length() > maxChars) {
    if (maxChars > 3) {
      out = out.substring(0, maxChars - 3) + "...";
    } else {
      out = out.substring(0, maxChars);
    }
  }
  g.setTextColor(color);
  g.setCursor(x, y);
  g.print(out);
}

static int mMeasureLeanLabel(int leanInt) {
  int degLen = String(abs(leanInt)).length();
  // "< KIRI XX" + deg(4px)  atau  "KANAN XX" + deg(4px) + " >"
  int chars = (leanInt < 0) ? (7 + degLen) : (8 + degLen);
  return chars * 6 + 4;
}

static void mDrawLeanLabel(Adafruit_GFX& g, int x, int y, int leanInt, uint16_t color) {
  String degStr = String(abs(leanInt));
  g.setTextColor(color);
  g.setCursor(x, y);
  if (leanInt < 0) {
    String prefix = "< KIRI " + degStr;
    g.print(prefix);
    int dx = x + (int)prefix.length() * 6 + 1;
    g.drawCircle(dx, y + 1, 1, color);
  } else {
    String prefix = "KANAN " + degStr;
    g.print(prefix);
    int dx = x + (int)prefix.length() * 6 + 1;
    g.drawCircle(dx, y + 1, 1, color);
    g.setCursor(dx + 3, y);
    g.print(" >");
  }
}

static void drawMochiFooter(bool connected, const TelemetryState& tel, const MediaState& media) {
  if (!mochiInitDone) initMochi();

  int leanInt = (int)roundf(mpuSmoothLean);
  if (!mpuAvailable) {
    mFooterLeaning = false;
  } else if (abs(leanInt) >= MOCHI_LEAN_ENTER) {
    mFooterLeaning = true;
  } else if (abs(leanInt) <= MOCHI_LEAN_EXIT) {
    mFooterLeaning = false;
  }
  lastDisplayedLean = leanInt;

  // Pakai 29 baris pertama mochiCanvas sebagai double buffer footer (0 byte RAM tambahan, nol flicker!)
  Adafruit_GFX* g;
  int oy;
  if (mochiCanvas) {
    g = mochiCanvas;
    oy = 0;
    mochiCanvas->fillRect(0, 0, MOCHI_AREA_W, MOCHI_FOOTER_H, COLOR_BG);
  } else {
    g = &tft;
    oy = MOCHI_FOOTER_Y;
    tft.fillRect(0, MOCHI_FOOTER_Y, MOCHI_AREA_W, MOCHI_FOOTER_H, COLOR_BG);
  }

  g->setFont(NULL);
  g->setTextSize(1);
  g->setTextWrap(false);

  bool hasMusic = connected && media.playing && strlen(media.title) > 0;

  if (hasMusic) {
    // --- LAYOUT 2 BARIS: Speed & Kemiringan di atas, Kartu Lagu tetap tenang di bawah ---
    String spdStr = String(tel.speedKmh) + " km/h";
    uint16_t spdCol = (tel.speedKmh >= 60) ? getSpeedColor(tel.speedKmh) : COLOR_TEXT_MAIN;
    g->setTextColor(spdCol);
    g->setCursor(5, oy + 1);
    g->print(spdStr);

    if (mpuAvailable && mFooterLeaning) {
      uint16_t leanCol = (abs(leanInt) >= 25) ? COLOR_DISTANCE : COLOR_MOCHI_EYE;
      int lw = mMeasureLeanLabel(leanInt);
      int lx = 155 - lw;
      if (lx < 58) lx = 58;
      mDrawLeanLabel(*g, lx, oy + 1, leanInt, leanCol);
    } else if (strlen(tel.dateStr) > 0) {
      String dateStr = String(tel.dateStr);
      int dw = (int)dateStr.length() * 6;
      int dx = 155 - dw;
      int minX = 5 + (int)spdStr.length() * 6 + 6;
      if (dx >= minX) {
        g->setTextColor(COLOR_TEXT_MUTED);
        g->setCursor(dx, oy + 1);
        g->print(dateStr);
      }
    }

    // Kartu lagu permanen di baris bawah (y = oy+11..oy+27, tinggi 17px)
    g->fillRoundRect(4, oy + 11, 152, 17, 4, COLOR_CARD_BG);
    g->drawRoundRect(4, oy + 11, 152, 17, 4, COLOR_MUSIC);
    mDrawMiniMusicNote(*g, 9, oy + 14, COLOR_MUSIC);
    mDrawSingleLineText(*g, 24, oy + 16, 128, String(media.title), COLOR_TEXT_MAIN);
  } else if (mpuAvailable && mFooterLeaning) {
    // --- Tidak ada lagu, sedang miring: pill kemiringan kontras tinggi ---
    uint16_t accent = (abs(leanInt) >= 25) ? COLOR_DISTANCE : COLOR_MOCHI_EYE;
    g->fillRoundRect(4, oy + 3, 152, 23, 5, COLOR_CARD_BG);
    g->drawRoundRect(4, oy + 3, 152, 23, 5, accent);

    if (connected) {
      mDrawLeanLabel(*g, 10, oy + 11, leanInt, accent);
      String spdStr = String(tel.speedKmh) + " km/h";
      int sx = 150 - (int)spdStr.length() * 6;
      g->setTextColor((tel.speedKmh >= 60) ? getSpeedColor(tel.speedKmh) : COLOR_TEXT_MAIN);
      g->setCursor(sx, oy + 11);
      g->print(spdStr);
    } else {
      int lw = mMeasureLeanLabel(leanInt);
      int lx = (160 - lw) / 2;
      if (lx < 8) lx = 8;
      mDrawLeanLabel(*g, lx, oy + 11, leanInt, accent);
    }
  } else {
    // --- Tidak ada lagu & lurus: status standby bersih ---
    if (connected) {
      String info = String(tel.speedKmh) + " km/h  |  " + String(tel.dateStr);
      int ix = (160 - ((int)info.length() * 6)) / 2;
      if (ix < 4) ix = 4;
      g->setTextColor(tel.speedKmh >= 60 ? getSpeedColor(tel.speedKmh) : COLOR_TEXT_MUTED);
      g->setCursor(ix, oy + 11);
      g->print(info);
    } else if (mpuAvailable) {
      g->setTextColor(COLOR_MOCHI_EYE);
      g->setCursor(16, oy + 11);
      g->print("MPU Aktif | Buka APK");
    } else {
      g->setTextColor(COLOR_TEXT_MUTED);
      g->setCursor(26, oy + 11);
      g->print("Buka APK SmartNav");
    }
  }

  if (mochiCanvas) {
    tft.drawRGBBitmap(0, MOCHI_FOOTER_Y, mochiCanvas->getBuffer(), MOCHI_AREA_W, MOCHI_FOOTER_H);
  }
}
