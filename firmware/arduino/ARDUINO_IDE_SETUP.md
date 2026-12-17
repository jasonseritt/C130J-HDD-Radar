# Building with Arduino IDE

## One-time setup
1. **ESP32 board support.** Open Tools > Board > Boards Manager, search **esp32** and install **esp32 by Espressif Systems**, version **2.0.17**. Use the version dropdown; 2.0.x is the version TFT_eSPI is reliable with. If it's not in the list, add this URL under File > Preferences > Additional boards manager URLs, then try again:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Libraries.** Open Sketch > Include Library > Manage Libraries and install these three:
   - **TFT_eSPI** by Bodmer
   - **ArduinoJson** by Benoit Blanchon (version 7.x)
   - **WiFiManager** by tzapu
3. **Display settings.** Copy `TFT_eSPI_User_Setup/User_Setup.h` from this folder over the one in the TFT_eSPI library folder:
   - Windows: `Documents\Arduino\libraries\TFT_eSPI\User_Setup.h`
   - Mac: `~/Documents/Arduino/libraries/TFT_eSPI/User_Setup.h`

   Redo this step if you ever update TFT_eSPI.

## Each board
1. Open `C130J_HDD_Radar/C130J_HDD_Radar.ino`. All the other files open as tabs.
2. Set up the Tools menu:
   - **Board:** ESP32 Dev Module
   - **Partition Scheme:** Huge APP (3MB No OTA/1MB SPIFFS). **Required:** the sketch is too big for the default.
   - **Upload Speed:** 921600. Drop to 460800 if uploads fail.
   - **Port:** the board's COM / usbserial port
3. Click **Upload** (the arrow).
4. Open the **Serial Monitor** at **115200** baud to see which board type was detected and the touch readings.

## If the upload won't start
Hold the board's **BOOT** button, click Upload, and let go once "Connecting…" appears.

## Settings
Everything adjustable is in the `config.h` tab: touch calibration, colour inversion, Santa timing, etc.
