#pragma once

/*
 * FastST7735 - Driver ringan ST7735 (Adafruit_GFX subclass) khusus ESP32-C3
 * Menggunakan Hardware SPI 16 MHz + toggle CS/DC yang stabil (DC diset sebelum CS LOW)
 * agar kompatibel penuh dengan ESP32-C3 SuperMini tanpa glitch init 32 MHz.
 */

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

class FastST7735 : public Adafruit_GFX {
 public:
  FastST7735(int8_t cs, int8_t dc, int8_t rst)
      : Adafruit_GFX(128, 160),
        _cs(cs),
        _dc(dc),
        _rst(rst),
        _spiSet(16000000, MSBFIRST, SPI_MODE0) {}

  void setSPISpeed(uint32_t freq) {
    _spiSet = SPISettings(freq, MSBFIRST, SPI_MODE0);
  }

  void initR(uint8_t options = INITR_BLACKTAB) {
    _tab = options;
    if (_tab == INITR_GREENTAB) {
      _colstart = 2;
      _rowstart = 1;
    } else {
      _colstart = 0;
      _rowstart = 0;
    }

    pinMode(_cs, OUTPUT);
    digitalWrite(_cs, HIGH);
    pinMode(_dc, OUTPUT);
    digitalWrite(_dc, HIGH);

    if (_rst >= 0) {
      pinMode(_rst, OUTPUT);
      digitalWrite(_rst, HIGH);
      delay(50);
      digitalWrite(_rst, LOW);
      delay(100);
      digitalWrite(_rst, HIGH);
      delay(200);
    }

    sendCmd(0x01); delay(150);                  // SWRESET
    sendCmd(0x11); delay(250);                  // SLPOUT
    // Init register power & framerate ST7735S (penting untuk modul 1.77" PCB biru)
    sendCmd(0xB1); sendData(0x01); sendData(0x2C); sendData(0x2D);
    sendCmd(0xB2); sendData(0x01); sendData(0x2C); sendData(0x2D);
    sendCmd(0xB3); sendData(0x01); sendData(0x2C); sendData(0x2D);
                   sendData(0x01); sendData(0x2C); sendData(0x2D);
    sendCmd(0xB4); sendData(0x07);
    sendCmd(0xC0); sendData(0xA2); sendData(0x02); sendData(0x84);
    sendCmd(0xC1); sendData(0xC5);
    sendCmd(0xC2); sendData(0x0A); sendData(0x00);
    sendCmd(0xC3); sendData(0x8A); sendData(0x2A);
    sendCmd(0xC4); sendData(0x8A); sendData(0xEE);
    sendCmd(0xC5); sendData(0x0E);
    sendCmd(0x20); delay(10);                   // INVOFF
    sendCmd(0x3A); sendData(0x05); delay(10);   // COLMOD: 16-bit RGB565
    sendCmd(0x13); delay(10);                   // NORON
    sendCmd(0x29); delay(100);                  // DISPON
    setRotation(0);
  }

  void setRotation(uint8_t m) override {
    rotation = m & 3;
    uint8_t rgb = (_tab == INITR_BLACKTAB) ? 0x00 : 0x08;  // 0x00 = RGB, 0x08 = BGR
    uint8_t madctl = 0;
    switch (rotation) {
      case 0:
        madctl = 0xC0 | rgb;
        _width = 128; _height = 160;
        _xstart = _colstart; _ystart = _rowstart;
        break;
      case 1:
        madctl = 0xA0 | rgb;
        _width = 160; _height = 128;
        _xstart = _rowstart; _ystart = _colstart;
        break;
      case 2:
        madctl = 0x00 | rgb;
        _width = 128; _height = 160;
        _xstart = _colstart; _ystart = _rowstart;
        break;
      case 3:
        madctl = 0x60 | rgb;
        _width = 160; _height = 128;
        _xstart = _rowstart; _ystart = _colstart;
        break;
    }
    sendCmd(0x36);
    sendData(madctl);
  }

  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= _width || y >= _height) return;
    setAddrWindow(x, y, 1, 1);
    SPI.beginTransaction(_spiSet);
    digitalWrite(_dc, HIGH);
    digitalWrite(_cs, LOW);
    SPI.write16(color);
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
  }

  void writePixel(int16_t x, int16_t y, uint16_t color) override {
    drawPixel(x, y, color);
  }

  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override {
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > _width) w = _width - x;
    if (y + h > _height) h = _height - y;
    if (w <= 0 || h <= 0) return;

    setAddrWindow(x, y, w, h);

    static uint16_t buf[160];
    uint32_t total = (uint32_t)w * (uint32_t)h;
    uint32_t fillLen = (total < 160) ? total : 160;
    for (uint32_t i = 0; i < fillLen; i++) buf[i] = color;

    SPI.beginTransaction(_spiSet);
    digitalWrite(_dc, HIGH);
    digitalWrite(_cs, LOW);
    while (total > 0) {
      uint32_t chunk = (total > 160) ? 160 : total;
      SPI.writePixels(buf, chunk * 2);
      total -= chunk;
    }
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
  }

  void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override {
    fillRect(x, y, w, h, color);
  }

  void fillScreen(uint16_t color) override {
    fillRect(0, 0, _width, _height, color);
  }

  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override {
    fillRect(x, y, w, 1, color);
  }

  void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override {
    fillRect(x, y, w, 1, color);
  }

  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override {
    fillRect(x, y, 1, h, color);
  }

  void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override {
    fillRect(x, y, 1, h, color);
  }

  void drawRGBBitmap(int16_t x, int16_t y, uint16_t* pcolors, int16_t w, int16_t h) {
    if (!pcolors || w <= 0 || h <= 0) return;
    int16_t saveW = w;
    int16_t bx = 0, by = 0;
    if (x < 0) { bx = -x; w += x; x = 0; }
    if (y < 0) { by = -y; h += y; y = 0; }
    if (x + w > _width) w = _width - x;
    if (y + h > _height) h = _height - y;
    if (w <= 0 || h <= 0) return;

    setAddrWindow(x, y, w, h);
    uint16_t* row = pcolors + (by * saveW) + bx;

    SPI.beginTransaction(_spiSet);
    digitalWrite(_dc, HIGH);
    digitalWrite(_cs, LOW);
    for (int16_t r = 0; r < h; r++) {
      SPI.writePixels(row, (uint32_t)w * 2);
      row += saveW;
    }
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
  }

  using Adafruit_GFX::drawBitmap;
  void drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[],
                  int16_t w, int16_t h, uint16_t color, uint16_t bg) {
    if (!bitmap || w <= 0 || h <= 0) return;
    if (x >= 0 && y >= 0 && x + w <= _width && y + h <= _height && w <= 160) {
      setAddrWindow(x, y, w, h);
      static uint16_t line[160];
      int16_t byteWidth = (w + 7) / 8;
      SPI.beginTransaction(_spiSet);
      digitalWrite(_dc, HIGH);
      digitalWrite(_cs, LOW);
      for (int16_t j = 0; j < h; j++) {
        uint8_t b = 0;
        for (int16_t i = 0; i < w; i++) {
          if (i & 7) b <<= 1;
          else b = bitmap[j * byteWidth + i / 8];
          line[i] = (b & 0x80) ? color : bg;
        }
        SPI.writePixels(line, (uint32_t)w * 2);
      }
      digitalWrite(_cs, HIGH);
      SPI.endTransaction();
    } else {
      Adafruit_GFX::drawBitmap(x, y, bitmap, w, h, color, bg);
    }
  }

 private:
  int8_t _cs, _dc, _rst;
  uint8_t _tab = INITR_BLACKTAB;
  int16_t _colstart = 0, _rowstart = 0;
  int16_t _xstart = 0, _ystart = 0;
  SPISettings _spiSet;

  void sendCmd(uint8_t c) {
    SPI.beginTransaction(_spiSet);
    digitalWrite(_dc, LOW);
    digitalWrite(_cs, LOW);
    SPI.write(c);
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
  }

  void sendData(uint8_t d) {
    SPI.beginTransaction(_spiSet);
    digitalWrite(_dc, HIGH);
    digitalWrite(_cs, LOW);
    SPI.write(d);
    digitalWrite(_cs, HIGH);
    SPI.endTransaction();
  }

  void setAddrWindow(int16_t x, int16_t y, int16_t w, int16_t h) {
    uint16_t x0 = x + _xstart, x1 = x0 + w - 1;
    uint16_t y0 = y + _ystart, y1 = y0 + h - 1;
    sendCmd(0x2A);
    sendData(x0 >> 8); sendData(x0 & 0xFF);
    sendData(x1 >> 8); sendData(x1 & 0xFF);
    sendCmd(0x2B);
    sendData(y0 >> 8); sendData(y0 & 0xFF);
    sendData(y1 >> 8); sendData(y1 & 0xFF);
    sendCmd(0x2C);
  }
};
