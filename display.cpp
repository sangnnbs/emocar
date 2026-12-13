// display.cpp — panel driver backends; exactly one DISP_DRIVER_* is enabled in config.h.
#include <Arduino.h>
#include "config.h"
#include "display.h"

#if DISP_DRIVER_U8G2_SH1106_I2C
// SH1106 over I2C (U8g2). qgif mono1 bit 1 = dark, U8g2 bit 1 = lit: invert on copy.
#include <U8g2lib.h>
#include <Wire.h>

#define STATUS_OFF 0x40           // status byte, bit 6: the panel is switched off

static U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
static uint8_t scratch[DISP_FRAME_BYTES];

// U8g2's init waits 120 ms on a reset pin this panel doesn't have, long enough to overrun
// the gyro FIFO. Kept at boot, skipped when the panel is set up again.
static bool noWait;
static uint8_t gpioAndDelay(u8x8_t *u, uint8_t msg, uint8_t arg, void *p) {
  if (noWait && msg == U8X8_MSG_DELAY_MILLI) return 1;
  return u8x8_gpio_and_delay_arduino(u, msg, arg, p);
}

void displayBegin() {
  u8g2.setI2CAddress(OLED_ADDR << 1);   // U8g2 wants the 8-bit form
  u8g2.getU8x8()->gpio_and_delay_cb = gpioAndDelay;
  u8g2.begin();
  u8g2.getU8x8()->x_offset = 0;   // 128-col RAM: offset 2 wrapped the right edge onto the left
}

// A panel that lost power (pulled out and plugged back, a loose wire) wakes up switched
// off with its settings gone, and takes frames without showing them. Its status byte
// says so: set it up again and send the screen U8g2 still holds.
bool displayTick() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < DISP_CHECK_MS) return false;
  last = now;
  if (Wire.requestFrom((uint8_t)OLED_ADDR, (uint8_t)1) != 1) return false;   // not plugged in
  if (!(Wire.read() & STATUS_OFF)) return false;
  noWait = true;
  u8g2.initDisplay();
  noWait = false;
  u8g2.setPowerSave(0);
  u8g2.sendBuffer();
  return true;
}

void displayFrame(const uint8_t *frame) {
  for (uint32_t b = 0; b < DISP_FRAME_BYTES; b++) scratch[b] = ~frame[b];
  u8g2.clearBuffer();
  u8g2.drawBitmap(0, 0, DISP_W / 8, DISP_H, scratch);
  u8g2.sendBuffer();
}

void displayMessage(const char *l1, const char *l2, const char *l3) {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_7x14B_tr);
  u8g2.drawStr(0, 14, l1);
  u8g2.setFont(u8g2_font_6x12_tr);
  u8g2.drawStr(0, 32, l2);
  u8g2.drawStr(0, 46, l3);
  u8g2.sendBuffer();
}

#else
#error "config.h must enable exactly one DISP_DRIVER_* backend"
#endif
