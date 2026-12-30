#pragma once

// ===================== KONFIGURASI PIN LAYAR TFT & MPU6050 =====================
// Otomatis memilih pinout sesuai board yang dipilih (ESP32-C3 SuperMini vs ESP32 DevKit V1)
#if defined(CONFIG_IDF_TARGET_ESP32C3)
  // ESP32-C3 SuperMini -> 1.8" TFT SPI 128x160 (ST7735)
  #define TFT_SCK      4   // Pin SCK pada modul TFT
  #define TFT_MOSI     6   // Pin SDA pada modul TFT
  #define TFT_CS       7   // Pin CS pada modul TFT
  #define TFT_DC       3   // Pin A0 pada modul TFT
  #define TFT_RST      1   // Pin RESET pada modul TFT
  #define TFT_BL       5   // Pin LED pada modul TFT (PWM Backlight)

  // MPU6050 I2C (bebas strapping pin)
  #define MPU_SDA      0
  #define MPU_SCL      10

  // Sensor Touch TTP223 (3 pin: VCC->3.3, GND->G, I/O->20) — bebas strapping pin
  #define TOUCH_PIN    20

  // Buzzer Pasif 2-pin: GPIO 21 -> Resistor 100 Ohm -> kaki (+) | kaki (-) -> G
  #define BUZZER_PIN   21
#else
  // Default: ESP32 DevKit V1 -> 1.8" TFT SPI 128x160 (ST7735)
  #define TFT_SCK      18  // Pin SCK pada modul TFT
  #define TFT_MOSI     23  // Pin SDA pada modul TFT
  #define TFT_CS       5
  #define TFT_RST      22
  #define TFT_DC       21  // Pin A0 pada modul 1.8" TFT
  #define TFT_BL       19  // Pin LED pada modul 1.8" TFT (kontrol kecerahan PWM)

  // MPU6050 I2C
  #define MPU_SDA      26  // D26
  #define MPU_SCL      25  // D25

  // Sensor Touch TTP223 (3 pin: VCC->3V3, GND->GND, I/O->27)
  #define TOUCH_PIN    27

  // Buzzer Pasif 2-pin: GPIO 32 -> Resistor 100 Ohm -> kaki (+) | kaki (-) -> GND
  #define BUZZER_PIN   32
#endif

// ===================== KONFIGURASI BUZZER =====================
// 1 = Buzzer PASIF (melodi/nada PWM lembut via LEDC — direkomendasikan)
// 0 = Buzzer AKTIF (hanya bip ON/OFF)
#define BUZZER_IS_PASSIVE     1
// Hanya dipakai jika BUZZER_IS_PASSIVE = 0 (1 = active-HIGH, 0 = active-LOW)
#define BUZZER_ACTIVE_HIGH    1
#define BATTERY_LOW_THRESHOLD 15   // Peringatan baterai HP lemah (<= 15%)

// ===================== KONFIGURASI SENSOR TOUCH (TTP223) =====================
// 1 = TTP223 default (HIGH saat disentuh), 0 = active LOW
#define TOUCH_ACTIVE_HIGH   1
#define TOUCH_MIN_PRESS_MS  45UL   // Abaikan percikan/noise sangat singkat
#define TOUCH_MAX_PRESS_MS  450UL  // Abaikan air hujan menggenang / sentuhan panjang
#define TOUCH_DOUBLE_GAP_MS 550UL  // Jeda maks antar tap 1 & tap 2
#define TOUCH_COOLDOWN_MS   500UL  // Jeda setelah pindah mode agar tidak lompat 2x

// Ganti ke INITR_GREENTAB atau INITR_REDTAB jika warna merah/biru tertukar
#define TFT_TAB_TYPE INITR_BLACKTAB

// 1 = Landscape normal, 3 = Landscape terbalik 180 derajat
#define TFT_ROTATION 1

// Kecepatan SPI layar (animasi Mochi lebih smooth jika tinggi).
#if defined(CONFIG_IDF_TARGET_ESP32C3)
  #define TFT_SPI_HZ   12000000
#else
  #define TFT_SPI_HZ   27000000
#endif

// ===================== ARAH MPU6050 =====================
// Ubah jika kiri/kanan terbalik sesuai posisi tempel MPU6050 di casing:
// MPU_LEAN_AXIS: 0 = sumbu X (Roll), 1 = sumbu Y (Pitch)
// MPU_LEAN_INVERT: 1 = normal, -1 = balik arah kiri/kanan
#define MPU_LEAN_AXIS   0
#define MPU_LEAN_INVERT -1

// ===================== KONFIGURASI BLE SMARTNAV =====================
#define BLE_DEVICE_NAME "SmartNav"
#define SERVICE_UUID    "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define CHAR_DATA_UUID  "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define CHAR_ICON_UUID  "6e400003-b5a3-f393-e0a9-e50e24dcca9e"

#define ICON_WIDTH        48
#define ICON_HEIGHT       48
#define ICON_BYTES        ((ICON_WIDTH * ICON_HEIGHT) / 8)  // 288 bytes

#define MODE_SPEED        0
#define MODE_MOCHI        1
#define MODE_CLOCK        2
#define MODE_LYRICS       3
#define MODE_COUNT        4

#define LYRIC_NONE        0
#define LYRIC_SYNCED      1
#define LYRIC_LOADING     2
#define LYRIC_PLAIN       3
#define LYRIC_NOT_FOUND   4

#define POPUP_DURATION_MS 5000UL

// ===================== PALET WARNA KONTRAS TINGGI SIANG HARI (RGB565) =====================
#define COLOR_BG          0x0000  // Hitam pekat (kontras maksimal di matahari)
#define COLOR_HEADER_BG   0x0842  // Biru malam pekat
#define COLOR_DIVIDER     0x4A69  // Garis pemisah lebih tegas
#define COLOR_TEXT_MAIN   0xFFFF  // Putih murni
#define COLOR_TEXT_MUTED  0xDEDB  // Perak terang (tetap terbaca di siang terik)
#define COLOR_ARROW       0x07E0  // Hijau neon terang
#define COLOR_DISTANCE    0xFFE0  // Kuning terang
#define COLOR_SPEED_LOW   0x07FF  // Cyan (< 70 km/h)
#define COLOR_SPEED_MED   0xFFE0  // Kuning (70-99 km/h)
#define COLOR_SPEED_HIGH  0xF800  // Merah (>= 100 km/h)
#define COLOR_OK          0x07E0  // Hijau terang status
#define COLOR_WARN        0xF800  // Merah terang status
#define COLOR_CARD_BG     0x0841  // Hitam kebiruan pekat (anti pudar di siang hari)
#define COLOR_MUSIC       0x07FF  // Cyan musik
#define COLOR_MOCHI_EYE   0x07FF  // Cyan terang mata Mochi
#define COLOR_MOCHI_LOVE  0xF810  // Pink terang mata Love
#define COLOR_MOCHI_SHOCK 0xFD20  // Oranye/kuning kaget kena lubang
