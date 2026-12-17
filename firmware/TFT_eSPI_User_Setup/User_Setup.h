// =====================================================================
//  TFT_eSPI settings for the C-130J HDD Radar firmware
//  (ESP32-2432S024R / ESP32-2432S024C / ESP32-2432S028R "Cheap Yellow Display")
//
//  Copy this file over the one in your TFT_eSPI library folder:
//    Windows: Documents\Arduino\libraries\TFT_eSPI\User_Setup.h
//    Mac:     ~/Documents/Arduino/libraries/TFT_eSPI/User_Setup.h
//  (Updating the TFT_eSPI library overwrites it - copy it again afterwards.)
// =====================================================================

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
