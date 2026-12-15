#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include <string.h>

namespace OledDisplay {
constexpr uint8_t WIDTH = 128;
constexpr uint8_t HEIGHT = 64;
uint8_t sdaPin = 8;
uint8_t sclPin = 9;

uint8_t address = 0x3C;
bool ready = false;
bool wireStarted = false;
uint8_t buffer[WIDTH * HEIGHT / 8];

inline void clear();
inline void show();

inline void writeCommand(uint8_t cmd) {
  Wire.beginTransmission(address);
  Wire.write(0x00);
  Wire.write(cmd);
  Wire.endTransmission();
}

inline bool probeAddress(uint8_t candidate) {
  Wire.beginTransmission(candidate);
  return Wire.endTransmission() == 0;
}

inline bool beginOnPins(uint8_t sda, uint8_t scl) {
  if (wireStarted) {
    Wire.end();
    delay(15);
  }
  Wire.begin(sda, scl, 100000);
  Wire.setTimeOut(30);
  wireStarted = true;
  delay(20);
  if (probeAddress(0x3C)) {
    address = 0x3C;
    sdaPin = sda;
    sclPin = scl;
    return true;
  }
  if (probeAddress(0x3D)) {
    address = 0x3D;
    sdaPin = sda;
    sclPin = scl;
    return true;
  }
  return false;
}

inline void init() {
  const bool found = beginOnPins(8, 9) || beginOnPins(9, 8);
  if (!found) {
    ready = false;
    Serial.println("OLED not found on SDA=8/SCL=9 or SDA=9/SCL=8");
    return;
  }

  const uint8_t initCommands[] = {
    0xAE, 0x20, 0x00, 0xB0, 0xC8, 0x00, 0x10, 0x40,
    0x81, 0x7F, 0xA1, 0xA6, 0xA8, 0x3F, 0xA4, 0xD3,
    0x00, 0xD5, 0x80, 0xD9, 0xF1, 0xDA, 0x12, 0xDB,
    0x40, 0x8D, 0x14, 0xAF
  };
  for (uint8_t cmd : initCommands) writeCommand(cmd);
  Wire.setClock(400000);
  ready = true;
  clear();
  show();
  Serial.printf("OLED found address=0x%02X SDA=%u SCL=%u\n", address, sdaPin, sclPin);
}

inline void clear() { memset(buffer, 0, sizeof(buffer)); }

inline void setPixel(int16_t x, int16_t y, bool on) {
  if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return;
  const uint16_t index = static_cast<uint16_t>(x) + (static_cast<uint16_t>(y / 8) * WIDTH);
  const uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
  if (on) buffer[index] |= mask;
  else buffer[index] &= static_cast<uint8_t>(~mask);
}

inline void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
  int16_t dx = abs(x1 - x0);
  int16_t sx = x0 < x1 ? 1 : -1;
  int16_t dy = -abs(y1 - y0);
  int16_t sy = y0 < y1 ? 1 : -1;
  int16_t error = dx + dy;
  while (true) {
    setPixel(x0, y0, true);
    if (x0 == x1 && y0 == y1) break;
    const int16_t e2 = 2 * error;
    if (e2 >= dy) { error += dy; x0 += sx; }
    if (e2 <= dx) { error += dx; y0 += sy; }
  }
}

inline void drawThickLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
  drawLine(x0, y0, x1, y1);
  drawLine(x0, y0 + 1, x1, y1 + 1);
  drawLine(x0 + 1, y0, x1 + 1, y1);
}

inline void fillRect(int16_t x, int16_t y, int16_t w, int16_t h) {
  for (int16_t yy = y; yy < y + h; ++yy) {
    for (int16_t xx = x; xx < x + w; ++xx) setPixel(xx, yy, true);
  }
}

inline void drawCircleOutline(int16_t cx, int16_t cy, int16_t r) {
  for (int16_t y = -r; y <= r; ++y) {
    for (int16_t x = -r; x <= r; ++x) {
      const int16_t d2 = x * x + y * y;
      if (d2 <= r * r && d2 >= (r - 1) * (r - 1)) setPixel(cx + x, cy + y, true);
    }
  }
}

inline void fillCircle(int16_t cx, int16_t cy, int16_t r) {
  for (int16_t y = -r; y <= r; ++y) {
    for (int16_t x = -r; x <= r; ++x) {
      if (x * x + y * y <= r * r) setPixel(cx + x, cy + y, true);
    }
  }
}

inline void show() {
  if (!ready) return;
  for (uint8_t page = 0; page < 8; ++page) {
    writeCommand(0xB0 | page);
    writeCommand(0x00);
    writeCommand(0x10);
    for (uint8_t offset = 0; offset < WIDTH; offset += 16) {
      Wire.beginTransmission(address);
      Wire.write(0x40);
      for (uint8_t i = 0; i < 16; ++i) {
        Wire.write(buffer[page * WIDTH + offset + i]);
      }
      Wire.endTransmission();
    }
    yield();  // Let Wi-Fi / LwIP stack service packets between I2C pages
  }
}

inline void drawEyes(int8_t pupilX, int8_t pupilY, bool blinking) {
  const int16_t leftX = 42;
  const int16_t rightX = 86;
  const int16_t eyeY = 34;
  const int16_t eyeR = 15;
  if (blinking) {
    fillRect(leftX - 13, eyeY - 1, 26, 3);
    fillRect(rightX - 13, eyeY - 1, 26, 3);
    return;
  }
  drawCircleOutline(leftX, eyeY, eyeR);
  drawCircleOutline(rightX, eyeY, eyeR);
  fillCircle(leftX + pupilX, eyeY + pupilY, 4);
  fillCircle(rightX + pupilX, eyeY + pupilY, 4);
}

inline void drawHappyArcEyes(int8_t offsetX, int8_t offsetY) {
  const int16_t leftX = 42 + offsetX;
  const int16_t rightX = 86 + offsetX;
  const int16_t eyeY = 34 + offsetY;
  // Cute ^_^ arc eyes
  drawThickLine(leftX - 12, eyeY + 4, leftX, eyeY - 6);
  drawThickLine(leftX, eyeY - 6, leftX + 12, eyeY + 4);
  drawThickLine(rightX - 12, eyeY + 4, rightX, eyeY - 6);
  drawThickLine(rightX, eyeY - 6, rightX + 12, eyeY + 4);
  // Smile
  drawLine(56 + offsetX, 52, 64 + offsetX, 55);
  drawLine(64 + offsetX, 55, 72 + offsetX, 52);
}

inline void drawDizzyEyes() {
  const int16_t leftX = 42;
  const int16_t rightX = 86;
  const int16_t eyeY = 32;
  const int16_t s = 10;
  // Bold X_X eyes for E-Stop / Failsafe
  drawThickLine(leftX - s, eyeY - s, leftX + s, eyeY + s);
  drawThickLine(leftX + s, eyeY - s, leftX - s, eyeY + s);
  drawThickLine(rightX - s, eyeY - s, rightX + s, eyeY + s);
  drawThickLine(rightX + s, eyeY - s, rightX - s, eyeY + s);
  // Wavy dizzy mouth
  drawLine(50, 53, 57, 50);
  drawLine(57, 50, 64, 53);
  drawLine(64, 53, 71, 50);
  drawLine(71, 50, 78, 53);
}

inline void drawSearchIcon() {
  drawCircleOutline(108, 13, 5);
  drawLine(112, 17, 119, 24);
}

inline void drawExploreIcon() {
  drawCircleOutline(108, 13, 5);
  drawLine(108, 6, 108, 20);
  drawLine(101, 13, 115, 13);
  drawLine(103, 8, 113, 18);
  drawLine(113, 8, 103, 18);
}

inline void drawManualIcon() {
  drawCircleOutline(108, 13, 5);
  drawLine(108, 6, 108, 20);
  drawLine(101, 13, 115, 13);
}

inline void drawDanceIcon(uint32_t now) {
  const int8_t bounce = ((now / 220) % 2 == 0) ? 0 : -2;
  drawLine(108, 8 + bounce, 108, 19 + bounce);
  drawLine(108, 8 + bounce, 115, 6 + bounce);
  fillCircle(105, 19 + bounce, 3);
}

inline void render(uint8_t mode,
                   bool remote,
                   float joyX,
                   float joyY,
                   bool dizzy,
                   bool dancing,
                   uint32_t now) {
  if (!ready) return;
  clear();

  if (dizzy) {
    drawDizzyEyes();
  } else if (dancing) {
    const int8_t ox = static_cast<int8_t>(4.0f * sinf(now / 160.0f));
    const int8_t oy = static_cast<int8_t>(2.0f * cosf(now / 160.0f));
    drawHappyArcEyes(ox, oy);
    drawDanceIcon(now);
  } else if (mode == 1 && !remote) {
    // Sleep: calm closed eyes (static to avoid unnecessary I2C traffic)
    fillRect(29, 33, 26, 3);
    fillRect(73, 33, 26, 3);
  } else {
    const bool blinking = ((now % 3600) < 150);
    int8_t pupilX = 0;
    int8_t pupilY = 0;
    if (remote) {
      pupilX = static_cast<int8_t>(roundf(joyX * 7.0f));
      pupilY = static_cast<int8_t>(roundf(-joyY * 5.0f));
    } else if (mode == 2) {
      pupilX = static_cast<int8_t>(6.0f * sinf(now / 420.0f));
      pupilY = 0;
    } else {
      static uint32_t lastRandomMs = 0;
      static int8_t randomX = 0;
      static int8_t randomY = 0;
      if (now - lastRandomMs > 600) {
        lastRandomMs = now;
        randomX = static_cast<int8_t>(random(-6, 7));
        randomY = static_cast<int8_t>(random(-4, 5));
      }
      pupilX = randomX;
      pupilY = randomY;
    }
    drawEyes(pupilX, pupilY, blinking);
    if (mode == 3 && !remote) {
      // Subtle happy smile during explore
      drawLine(56, 54, 64, 57);
      drawLine(64, 57, 72, 54);
    }
    if (remote) drawManualIcon();
    else if (mode == 2) drawSearchIcon();
    else if (mode == 3) drawExploreIcon();
    else drawManualIcon();
  }

  show();
}
}
