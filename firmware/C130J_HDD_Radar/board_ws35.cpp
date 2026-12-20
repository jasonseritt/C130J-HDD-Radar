// Waveshare ESP32-S3-Touch-LCD-3.5 (3.5" desktop build). Built only for ESP32-S3;
// the 2.4" ornament boards are in board.cpp.
//
//   Display  ST7796 320x480 on SPI (SCLK 5, MOSI 1, DC 3, no CS) - TFT_eSPI, see User_Setup.h
//   Reset    TCA9554 IO expander (I2C 0x20) pin 1
//   Light    GPIO 6
//   Touch    FT6336 capacitive (I2C 0x38), shares the I2C bus (SDA 8 / SCL 7)
// Pins and start-up sequence follow Waveshare's own firmware for this board.
#include "board.h"
#if BOARD_WS35
#include <Wire.h>
#include "esp_ota_ops.h"

BoardType g_board     = BOARD_WS35_35;
PanelType g_panelType = PANEL_ILI9341;     // (unused on this board)
int       g_blPin     = WS35_BL_PIN;

using namespace ws35;

static int expRead(uint8_t reg) {
  Wire.beginTransmission(WS35_EXPANDER_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((int)WS35_EXPANDER_ADDR, 1) != 1) return -1;
  return Wire.read();
}

static void expWrite(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(WS35_EXPANDER_ADDR);
  Wire.write(reg);
  Wire.write(v);
  Wire.endTransmission();
}

static uint8_t s_bright = 100;                    // backlight percent
static const int BL_CH = 0;                         // LEDC channel for the backlight

void boardDetect() {
  ledcSetup(BL_CH, 5000, 8);
  ledcAttachPin(WS35_BL_PIN, BL_CH);
  ledcWrite(BL_CH, 0);                              // dark until the first picture
  Wire.begin(WS35_I2C_SDA, WS35_I2C_SCL, 400000);

  // LCD reset through the IO expander: EXIO1 low then high, EXIO7 high
  // (registers: 0x01 output, 0x03 direction, 1 = input).
  int out = expRead(0x01), dir = expRead(0x03);
  if (out < 0 || dir < 0) Serial.println("[board] IO expander not answering");
  out = (out < 0 ? 0xFF : out);
  dir = (dir < 0 ? 0xFF : dir);
  expWrite(0x01, (out & ~0x02) | 0x80);
  expWrite(0x03, dir & ~(0x02 | 0x80));
  delay(100);
  expWrite(0x01, out | 0x02 | 0x80);
  delay(100);

  // Waveshare restarts once after a cold power-up before starting the panel.
  // Skipped while new firmware is still on probation, where a restart would
  // count as a failed start and roll the update back.
  if (esp_reset_reason() == ESP_RST_POWERON) {
    esp_ota_img_states_t st;
    bool probation = esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
                     st == ESP_OTA_IMG_PENDING_VERIFY;
    if (!probation) { Serial.println("[board] cold start: restarting once for the panel"); ESP.restart(); }
  }
  Serial.println("[board] Waveshare ESP32-S3-Touch-LCD-3.5");
}

void boardPanelSetup() {
  g_panel.init();
  g_panel.setRotation(0);                         // portrait, as Waveshare configures it
  g_panel.fillScreen(TFT_BLACK);
  if (!psramFound()) Serial.println("[board] WARNING: no PSRAM - set PSRAM to OPI in the board options");
  if (!gfxInit()) Serial.println("[board] frame buffer allocation failed");
  ledcWrite(BL_CH, s_bright * 255 / 100);
  Serial.printf("[board] panel ST7796 320x480, PSRAM %u KB free\n", ESP.getFreePsram() / 1024);
}

void boardBacklight(bool on) { ledcWrite(BL_CH, on ? s_bright * 255 / 100 : 0); }

void boardSetBrightness(uint8_t pct) {
  s_bright = constrain(pct, 10, 100);
  ledcWrite(BL_CH, s_bright * 255 / 100);
}

const char* boardName() { return "3.5\" Waveshare S3"; }

// FT6336: register 0x02 = touch count, 0x03-0x06 = first point (12-bit X, Y).
bool boardReadTouch(int& sx, int& sy, uint16_t* rawX, uint16_t* rawY) {
  Wire.beginTransmission(WS35_TOUCH_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)WS35_TOUCH_ADDR, 5) != 5) return false;
  uint8_t b[5];
  for (int i = 0; i < 5; i++) b[i] = Wire.read();
  int n = b[0] & 0x0F;
  if (n < 1 || n > 2) return false;
  int px = ((b[1] & 0x0F) << 8) | b[2];
  int py = ((b[3] & 0x0F) << 8) | b[4];
  if (WS35_TOUCH_INVERT_X) px = PANEL_W - 1 - px;
  if (WS35_TOUCH_INVERT_Y) py = PANEL_H - 1 - py;
  if (rawX) *rawX = px;
  if (rawY) *rawY = py;
  // panel pixels -> the 240x320 layout the rest of the firmware uses
  sx = constrain((int)lroundf(px * 0.75f), 0, 239);
  sy = constrain((int)lroundf((py - OY) * 0.75f), 0, 319);
  return true;
}

// Capacitive glass: nothing to calibrate, nothing to get stuck.
bool boardNeedsCalibration() { return false; }
void boardCalibrate() {}
bool boardTouchFault() { return false; }
bool boardTouchAdjusted() { return false; }

#endif
