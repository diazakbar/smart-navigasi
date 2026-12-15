/*
 * Test Layar 1.8" TFT SPI 128x160 (ST7735) + ESP32 DevKit V1
 *
 * Library yang perlu di-install lewat Arduino Library Manager:
 * - Adafruit GFX Library
 * - Adafruit ST7735 and ST7789 Library
 *
 * Pinout (Layar TFT -> ESP32 DevKit V1):
 *   VCC   -> 3V3 (atau VIN/5V jika layar redup)
 *   GND   -> GND
 *   CS    -> D5  (GPIO 5)
 *   RESET -> D22 (GPIO 22)
 *   A0    -> D21 (GPIO 21)  [A0 = DC / Data-Command]
 *   SDA   -> D23 (GPIO 23)  [SPI MOSI]
 *   SCK   -> D18 (GPIO 18)  [SPI Clock]
 *   LED   -> 3V3            [Backlight]
 */

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

#define TFT_CS   5
#define TFT_RST  22
#define TFT_DC   21  // Pin A0 pada modul TFT

// Menggunakan hardware SPI bawaan ESP32 (SCK = GPIO 18, MOSI/SDA = GPIO 23)
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("Memulai tes layar 1.8 TFT ST7735...");

  // Catatan penting untuk board 1.8" merah (ST7735):
  // Jika warna MERAH dan BIRU tertukar atau ada garis titik di pinggir layar,
  // coba ganti INITR_BLACKTAB menjadi INITR_GREENTAB atau INITR_REDTAB.
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);  // Mode Landscape (160 x 128)

  tft.fillScreen(ST77XX_BLACK);

  // Bingkai luar putih untuk cek apakah layar pas & tidak terpotong
  tft.drawRect(0, 0, 160, 128, ST77XX_WHITE);

  // Header
  tft.fillRect(1, 1, 158, 20, ST77XX_BLUE);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(1);
  tft.setCursor(18, 7);
  tft.print("SMART NAVIGASI - OK!");

  // Tes panah tiruan di kiri (simulasi ikon navigasi)
  tft.drawRoundRect(8, 28, 52, 52, 6, ST77XX_GREEN);
  tft.fillTriangle(34, 36, 20, 52, 48, 52, ST77XX_GREEN);
  tft.fillRect(29, 52, 10, 20, ST77XX_GREEN);

  // Tes teks jarak di kanan
  tft.setTextColor(ST77XX_YELLOW);
  tft.setTextSize(2);
  tft.setCursor(68, 34);
  tft.print("250 m");

  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(1);
  tft.setCursor(68, 58);
  tft.print("ETA 10:45");
  tft.setCursor(68, 70);
  tft.print("5.2 km");

  // Tes warna dasar (pastikan Merah = merah, Hijau = hijau, Biru = biru)
  tft.fillRect(8, 92, 44, 14, ST77XX_RED);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(16, 95);
  tft.print("RED");

  tft.fillRect(58, 92, 44, 14, ST77XX_GREEN);
  tft.setTextColor(ST77XX_BLACK);
  tft.setCursor(65, 95);
  tft.print("GREEN");

  tft.fillRect(108, 92, 44, 14, ST77XX_BLUE);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(118, 95);
  tft.print("BLUE");

  // Info bawah
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(14, 113);
  tft.print("Cek warna & bingkai!");

  Serial.println("Tes layar selesai digambar.");
}

void loop() {
  // Tidak perlu melakukan apa-apa di loop
}
