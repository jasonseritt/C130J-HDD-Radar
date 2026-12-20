#pragma once
#include "app.h"

// One firmware, three Cheap Yellow Display variants, detected at boot:
//   ESP32-2432S024R : 2.4", XPT2046 resistive on the display's SPI bus, ILI9341, backlight 27
//   ESP32-2432S024C : 2.4", CST820 capacitive (I2C 0x15, SDA 33 / SCL 32), ILI9341 or ST7789, backlight 27
//   ESP32-2432S028R : 2.8", XPT2046 resistive on its own SPI bus (25/32/39/33), ILI9341 (some ST7789), backlight 21
enum BoardType { BOARD_24R, BOARD_24C, BOARD_28R, BOARD_WS35_35 };   // last: Waveshare 3.5" (ESP32-S3)
enum PanelType { PANEL_ILI9341, PANEL_ST7789 };
extern BoardType g_board;
extern PanelType g_panelType;
extern int       g_blPin;    // backlight GPIO for this board

void boardDetect();          // call BEFORE tft.init(): identifies the board, turns the backlight on
void boardPanelSetup();      // call AFTER  tft.init(): panel type, inversion, touch bus
bool boardReadTouch(int& x, int& y, uint16_t* rawX = nullptr, uint16_t* rawY = nullptr);
void boardBacklight(bool on);
#if BOARD_WS35
void boardSetBrightness(uint8_t pct);   // 3.5": PWM backlight, 10-100 %
#endif
const char* boardName();

// Resistive touch calibration (2.4" R and 2.8" R). Stored in flash per board,
// so every board variant maps correctly whatever its touch panel wiring.
bool boardNeedsCalibration();   // resistive board with no saved calibration
void boardCalibrate();          // 3-tap calibration screen; saves the result
bool boardTouchFault();         // touch never released during calibration: touch is ignored this power-up
bool boardTouchAdjusted();      // calibration just learned a raised pressure threshold for this panel
