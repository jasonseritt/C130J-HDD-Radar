// =====================================================================
//  TFT_eSPI settings for the C-130J HDD Radar firmware. Covers both builds and
//  picks by the chip you compile for:
//    ESP32    -> 2.4" ornament (ESP32-2432S024R / 024C / 028R "Cheap Yellow Display")
//    ESP32-S3 -> 3.5" desktop  (Waveshare ESP32-S3-Touch-LCD-3.5)
//
//  Copy this file over the one in your TFT_eSPI library folder:
//    Windows: Documents\Arduino\libraries\TFT_eSPI\User_Setup.h
//    Mac:     ~/Documents/Arduino/libraries/TFT_eSPI/User_Setup.h
//  (Updating the TFT_eSPI library overwrites it - copy it again afterwards.)
// =====================================================================

#if defined(CONFIG_IDF_TARGET_ESP32S3)
// ---------------- 3.5" desktop: Waveshare ESP32-S3-Touch-LCD-3.5 ----------------
#define ST7796_DRIVER
#define TFT_WIDTH  320
#define TFT_HEIGHT 480
#define TFT_INVERSION_ON           // IPS panel (Waveshare enables inversion)
// Colour order: TFT_eSPI's ST7796 default (BGR) matches this panel.

// SPI2 (FSPI). Required: without it, TFT_eSPI 2.5.x on ESP32 core 2.0.x
// addresses the S3's SPI registers at 0 and crashes at start-up.
#define USE_FSPI_PORT

#define TFT_MISO  2
#define TFT_MOSI  1
#define TFT_SCLK  5
#define TFT_CS   -1                // tied low on the board
#define TFT_DC    3
#define TFT_RST  -1                // reset is on the IO expander (board_ws35.cpp)
// Backlight (GPIO 6) is handled by the sketch.

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT7
#define LOAD_GFXFF
#define SMOOTH_FONT                // anti-aliased B612 text

#define SPI_FREQUENCY       80000000   // what Waveshare's firmware uses; try 40000000 if the image glitches
#define SPI_READ_FREQUENCY  16000000

#else
// ---------------- 2.4" ornament: Cheap Yellow Display ----------------
// Display driver. If the image is garbled/offset, swap these two lines.
#define ILI9341_2_DRIVER
// #define ILI9341_DRIVER

// If red and blue are swapped on every board, uncomment:
// #define TFT_RGB_ORDER TFT_BGR

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

#define USE_HSPI_PORT
#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST  -1
// Backlight is handled by the sketch (it differs between boards) - leave TFT_BL undefined.

// 2.4" R touch shares the display bus; the other boards' touch is handled in board.cpp
#define TOUCH_CS 33

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT7
#define LOAD_GFXFF

#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY  16000000
#define SPI_TOUCH_FREQUENCY  2500000

#endif
