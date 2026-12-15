/*
 * SMART NAVIGASI MOTOR - ESP32 DevKit V1 + 1.8" TFT ST7735 (128x160)
 *
 * Library yang perlu di-install lewat Arduino Library Manager:
 * 1. ChronosESP32 (oleh fbiego) -> pilih "Install all" jika diminta dependency
 * 2. Adafruit GFX Library
 * 3. Adafruit ST7735 and ST7789 Library
 *
 * Pinout (Layar 1.8" TFT -> ESP32 DevKit V1):
 *   VCC   -> 3V3 (atau VIN/5V jika layar redup)
 *   GND   -> GND
 *   CS    -> D5  (GPIO 5)
 *   RESET -> D22 (GPIO 22)
 *   A0    -> D21 (GPIO 21)  [A0 = DC / Data-Command]
 *   SDA   -> D23 (GPIO 23)  [SPI MOSI]
 *   SCK   -> D18 (GPIO 18)  [SPI Clock]
 *   LED   -> 3V3            [Backlight]
 *
 * Cara pakai di HP Android:
 * 1. Install aplikasi "Chronos" dari Google Play Store.
 * 2. Aktifkan izin Notification Access untuk Chronos.
 * 3. Buka Chronos -> tambah perangkat -> pilih "SmartNav".
 * 4. Aktifkan fitur Navigation di pengaturan Chronos.
 * 5. Mulai navigasi di Google Maps -> panah & jarak otomatis tampil di layar!
 */

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <ChronosESP32.h>

// ===================== KONFIGURASI PIN & LAYAR =====================
#define TFT_CS   5
#define TFT_RST  22
#define TFT_DC   21  // Pin A0 pada modul 1.8" TFT

// Ganti ke INITR_GREENTAB atau INITR_REDTAB jika warna merah/biru tertukar
#define TFT_TAB_TYPE INITR_BLACKTAB

// 1 = Landscape normal, 3 = Landscape terbalik 180 derajat
#define TFT_ROTATION 1

// Nama Bluetooth yang muncul di aplikasi Chronos
#define BLE_DEVICE_NAME "SmartNav"

// Warna kustom (RGB565)
#define COLOR_BG          0x0000  // Hitam pekat
#define COLOR_HEADER_BG   0x10A4  // Biru tua gelap
#define COLOR_DIVIDER     0x3186  // Abu gelap
#define COLOR_TEXT_MAIN   0xFFFF  // Putih
#define COLOR_TEXT_MUTED  0xAD55  // Abu terang
#define COLOR_ARROW       0x07E0  // Hijau terang (kontras tinggi di jalan)
#define COLOR_DISTANCE    0xFFE0  // Kuning terang
#define COLOR_INFO        0x07FF  // Cyan
#define COLOR_OK          0x05E0  // Hijau status
#define COLOR_WARN        0xF800  // Merah status
#define COLOR_CARD_BG     0x18E3  // Abu kebiruan gelap

// ===================== OBJEK GLOBAL =====================
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
ChronosESP32 watch(BLE_DEVICE_NAME);

// State cache untuk mencegah layar berkedip (flicker)
bool isNavMode = false;
bool forceFullRedraw = true;
bool lastConnected = false;
int lastMinute = -1;
int lastBattery = -1;

// Cache data navigasi
uint32_t lastIconCRC = 0;
bool lastHasIcon = false;
String lastTitle = "";
String lastDirections = "";
String lastDistance = "";
String lastDuration = "";
String lastEta = "";

unsigned long lastUiCheck = 0;

// ===================== HELPER GAMBAR TEKS =====================
// Menggambar teks dengan bungkus baris rapi dalam area kotak tertentu
void drawWrappedText(int x, int y, int maxWidthPx, int maxLines,
                     const String& text, uint16_t color, uint8_t textSize) {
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
      // Cari spasi terakhir agar tidak memotong kata di tengah
      int splitIdx = remaining.lastIndexOf(' ', maxChars);
      if (splitIdx <= 0) {
        splitIdx = maxChars;
      }
      chunk = remaining.substring(0, splitIdx);
      remaining = remaining.substring(splitIdx);
      remaining.trim();

      // Jika ini baris terakhir dan masih ada sisa teks, beri "..."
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

// ===================== HEADER STATUS BAR =====================
void drawStatusBar(bool connected, int battery, const String& timeStr) {
  tft.fillRect(0, 0, 160, 17, COLOR_HEADER_BG);
  tft.drawFastHLine(0, 17, 160, COLOR_DIVIDER);

  // Kiri: Jam
  tft.setTextSize(1);
  tft.setTextColor(COLOR_TEXT_MAIN);
  tft.setCursor(4, 5);
  tft.print(timeStr);

  // Tengah: Status BLE
  uint16_t bleColor = connected ? COLOR_OK : COLOR_WARN;
  tft.fillCircle(66, 8, 3, bleColor);
  tft.setTextColor(bleColor);
  tft.setCursor(73, 5);
  tft.print(connected ? "BLE" : "WAIT");

  // Kanan: Baterai HP (tampil hanya saat terhubung)
  if (connected && battery >= 0) {
    uint16_t batColor = (battery <= 20) ? COLOR_WARN : COLOR_INFO;
    String batStr = String(battery) + "%";
    int bx = 156 - (batStr.length() * 6);
    tft.setTextColor(batColor);
    tft.setCursor(bx, 5);
    tft.print(batStr);
  }
}

// ===================== LAYAR STANDBY (JAM) =====================
void drawStandbyScreen(bool connected) {
  tft.fillRect(0, 18, 160, 110, COLOR_BG);

  // Jam digital besar (HH:MM)
  String timeStr = watch.getTime("%H:%M");
  tft.setTextSize(4);
  tft.setTextColor(COLOR_TEXT_MAIN);
  tft.setCursor(20, 30);
  tft.print(timeStr);

  // Tanggal di bawah jam
  String dateStr = watch.getTime("%a, %d %b");
  int dateX = (160 - (dateStr.length() * 6)) / 2;
  if (dateX < 4) dateX = 4;
  tft.setTextSize(1);
  tft.setTextColor(COLOR_TEXT_MUTED);
  tft.setCursor(dateX, 68);
  tft.print(dateStr);

  // Kartu status di bagian bawah
  tft.fillRoundRect(8, 86, 144, 34, 5, COLOR_CARD_BG);
  tft.drawRoundRect(8, 86, 144, 34, 5, connected ? COLOR_OK : COLOR_DIVIDER);

  tft.setTextSize(1);
  if (connected) {
    tft.setTextColor(COLOR_OK);
    tft.setCursor(38, 94);
    tft.print("SIAP NAVIGASI");
    tft.setTextColor(COLOR_TEXT_MUTED);
    tft.setCursor(28, 106);
    tft.print("Buka Google Maps");
  } else {
    tft.setTextColor(COLOR_DISTANCE);
    tft.setCursor(24, 94);
    tft.print("Hubungkan Chronos");
    tft.setTextColor(COLOR_TEXT_MUTED);
    tft.setCursor(38, 106);
    tft.print("BLE: " BLE_DEVICE_NAME);
  }
}

// ===================== LAYAR NAVIGASI AKTIF =====================
void drawNavIconArea(const Navigation& nav) {
  // Kotak ikon panah di kiri (x=6, y=22, ukuran 52x52; ikon 48x48 di tengah)
  tft.fillRoundRect(5, 21, 52, 52, 5, COLOR_BG);
  tft.drawRoundRect(5, 21, 52, 52, 5, COLOR_DIVIDER);

  if (nav.hasIcon) {
    tft.drawBitmap(7, 23, nav.icon, 48, 48, COLOR_ARROW, COLOR_BG);
  } else {
    // Placeholder sementara sebelum ikon panah masuk
    tft.setTextSize(1);
    tft.setTextColor(COLOR_TEXT_MUTED);
    tft.setCursor(22, 43);
    tft.print("NAV");
  }
}

void drawNavMetricsArea(const Navigation& nav) {
  // Bersihkan area kanan ikon (x=61..159, y=20..74)
  tft.fillRect(61, 20, 99, 55, COLOR_BG);

  // Teks utama (biasanya jarak belok dari Google Maps, misal "250 m" / "1,2 km")
  String primary = nav.title;
  primary.trim();
  if (primary.length() == 0) {
    primary = nav.distance;
    primary.trim();
  }

  if (primary.length() <= 7) {
    tft.setTextSize(2);
    tft.setTextColor(COLOR_DISTANCE);
    tft.setTextWrap(false);
    tft.setCursor(63, 24);
    tft.print(primary);
  } else {
    // Jika teks lebih panjang, pakai ukuran 1 (maks 2 baris)
    drawWrappedText(63, 23, 94, 2, primary, COLOR_DISTANCE, 1);
  }

  // Baris info perjalanan: durasi + sisa jarak total
  String tripInfo = "";
  if (nav.duration.length() > 0) tripInfo += nav.duration;
  if (nav.distance.length() > 0 && nav.distance != primary) {
    if (tripInfo.length() > 0) tripInfo += " ";
    tripInfo += nav.distance;
  }
  drawWrappedText(63, 47, 94, 1, tripInfo, COLOR_INFO, 1);

  // Baris ETA
  if (nav.eta.length() > 0) {
    drawWrappedText(63, 60, 94, 1, "ETA " + nav.eta, COLOR_TEXT_MUTED, 1);
  }
}

void drawNavDirectionsArea(const Navigation& nav) {
  // Garis pemisah & area bawah (y=77..127) untuk nama jalan / instruksi belok
  tft.drawFastHLine(0, 77, 160, COLOR_DIVIDER);
  tft.fillRect(0, 78, 160, 50, COLOR_BG);

  String instr = nav.directions;
  instr.trim();
  if (instr.length() == 0) {
    instr = "Ikuti rute";
  }

  drawWrappedText(6, 84, 148, 4, instr, COLOR_TEXT_MAIN, 1);
}

// ===================== CALLBACK CHRONOS =====================
void connectionCallback(bool state) {
  Serial.printf("[BLE] Status koneksi: %s\n", state ? "TERHUBUNG" : "TERPUTUS");
  forceFullRedraw = true;
}

// ===================== SETUP =====================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== SMART NAVIGASI MOTOR ===");

  // Inisialisasi layar 1.8" TFT ST7735
  tft.initR(TFT_TAB_TYPE);
  tft.setRotation(TFT_ROTATION);
  tft.fillScreen(COLOR_BG);

  // Splash screen singkat
  tft.setTextColor(COLOR_ARROW);
  tft.setTextSize(2);
  tft.setCursor(16, 42);
  tft.print("SMART NAV");
  tft.setTextColor(COLOR_TEXT_MUTED);
  tft.setTextSize(1);
  tft.setCursor(28, 68);
  tft.print("Menyiapkan BLE...");

  // Inisialisasi ChronosESP32
  watch.setConnectionCallback(connectionCallback);
  watch.begin();
  watch.setBattery(100);  // Status baterai perangkat ESP32 (opsional)

  delay(800);
  tft.fillScreen(COLOR_BG);
  Serial.println("[BLE] Aktif dengan nama: " BLE_DEVICE_NAME);
  Serial.println("Hubungkan dari aplikasi Chronos di HP Android.");
}

// ===================== LOOP UTAMA =====================
void loop() {
  watch.loop();

  unsigned long now = millis();
  if (now - lastUiCheck < 200) {
    return;
  }
  lastUiCheck = now;

  bool connected = watch.isConnected();
  int currentMinute = watch.getMinute();
  int phoneBattery = connected ? (int)watch.getPhoneBattery() : -1;
  String timeStr = watch.getTime("%H:%M");

  Navigation nav = watch.getNavigation();
  bool navActive = connected && nav.active;

  // Cek apakah pindah mode (Standby <-> Navigasi)
  if (navActive != isNavMode) {
    isNavMode = navActive;
    forceFullRedraw = true;
    // Reset cache navigasi saat baru masuk mode navigasi
    lastIconCRC = 0;
    lastHasIcon = false;
    lastTitle = "";
    lastDirections = "";
    lastDistance = "";
    lastDuration = "";
    lastEta = "";
    Serial.println(isNavMode ? "[NAV] Mode Navigasi AKTIF" : "[NAV] Kembali ke Mode Standby");
  }

  // Update Header Status Bar jika ada perubahan
  if (forceFullRedraw || connected != lastConnected ||
      currentMinute != lastMinute || phoneBattery != lastBattery) {
    drawStatusBar(connected, phoneBattery, timeStr);
    lastConnected = connected;
    lastBattery = phoneBattery;

    // Jika sedang standby dan menit berubah, ikut refresh jam besar
    if (!isNavMode) {
      drawStandbyScreen(connected);
    }
    lastMinute = currentMinute;
  }

  // Mode Navigasi Aktif: hanya gambar ulang bagian yang berubah
  if (isNavMode) {
    if (forceFullRedraw) {
      tft.fillRect(0, 18, 160, 110, COLOR_BG);
      drawNavIconArea(nav);
      drawNavMetricsArea(nav);
      drawNavDirectionsArea(nav);

      lastHasIcon = nav.hasIcon;
      lastIconCRC = nav.iconCRC;
      lastTitle = nav.title;
      lastDistance = nav.distance;
      lastDuration = nav.duration;
      lastEta = nav.eta;
      lastDirections = nav.directions;
    } else {
      // 1. Cek perubahan ikon panah
      if (nav.hasIcon != lastHasIcon || (nav.hasIcon && nav.iconCRC != lastIconCRC)) {
        drawNavIconArea(nav);
        lastHasIcon = nav.hasIcon;
        lastIconCRC = nav.iconCRC;
      }

      // 2. Cek perubahan jarak / durasi / ETA
      if (nav.title != lastTitle || nav.distance != lastDistance ||
          nav.duration != lastDuration || nav.eta != lastEta) {
        drawNavMetricsArea(nav);
        lastTitle = nav.title;
        lastDistance = nav.distance;
        lastDuration = nav.duration;
        lastEta = nav.eta;

        // Log ke Serial Monitor untuk debugging format Google Maps
        Serial.printf("[NAV] Title: %s | Dist: %s | Dur: %s | ETA: %s\n",
                      nav.title.c_str(), nav.distance.c_str(),
                      nav.duration.c_str(), nav.eta.c_str());
      }

      // 3. Cek perubahan nama jalan / instruksi
      if (nav.directions != lastDirections) {
        drawNavDirectionsArea(nav);
        lastDirections = nav.directions;
        Serial.printf("[NAV] Directions: %s\n", nav.directions.c_str());
      }
    }
  }

  forceFullRedraw = false;
}
