# Building with Arduino IDE

Most people don't need this: the project page has a one-click browser flasher
(https://jasonseritt.github.io/C130J-HDD-Radar/). These steps are for changing the code.

## One-time setup
1. **ESP32 board support.** Open Tools > Board > Boards Manager, search **esp32** and install **esp32 by Espressif Systems**, version **2.0.17**. Use the version dropdown; 2.0.x is the version TFT_eSPI is reliable with. If it's not in the list, add this URL under File > Preferences > Additional boards manager URLs, then try again:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Libraries.** Open Sketch > Include Library > Manage Libraries and install these three:
   - **TFT_eSPI** by Bodmer
   - **ArduinoJson** by Benoit Blanchon (version 7.x)
   - **WiFiManager** by tzapu
3. **Display settings.** Copy `firmware/TFT_eSPI_User_Setup/User_Setup.h` over the one in the TFT_eSPI library folder:
   - Windows: `Documents\Arduino\libraries\TFT_eSPI\User_Setup.h`
   - Mac: `~/Documents/Arduino/libraries/TFT_eSPI/User_Setup.h`

   Redo this step if you ever update TFT_eSPI.

## Each board
1. Open `firmware/C130J_HDD_Radar/C130J_HDD_Radar.ino`. The program is in the `main.cpp` tab; the other files open as tabs too.
2. Set up the Tools menu. The same sketch builds both versions; the board you pick decides which.

   **2.4" ornament (Cheap Yellow Display):**
   - **Board:** ESP32 Dev Module
   - **Partition Scheme:** Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS). **Required:** the sketch is too big for the default, and this scheme lets later updates go in over WiFi.

   **3.5" desktop (Waveshare ESP32-S3-Touch-LCD-3.5):**
   - **Board:** ESP32S3 Dev Module
   - **Flash Size:** 16MB, **PSRAM:** OPI PSRAM, **Flash Mode:** QIO 80MHz
   - **Partition Scheme:** 16M Flash (3MB APP/9.9MB FATFS)
   - **USB Mode:** Hardware CDC and JTAG, **USB CDC On Boot:** Enabled (Serial Monitor over the USB-C port)
   - **Upload Speed:** 921600. Drop to 460800 if uploads fail.
   - **Port:** the board's COM / usbserial port
3. Click **Upload** (the arrow).
4. Open the **Serial Monitor** at **115200** baud to see which board type was detected and the touch readings.

## If the upload won't start
Hold the board's **BOOT** button, click Upload, and let go once "Connecting…" appears.

## Releasing an update
Each version has its own update channel, so a release only reaches the boards it's for.
1. In `config.h`, raise `FW_VERSION_CYD` (2.4" ornaments) or `FW_VERSION_WS35` (3.5" desktops), for example `1.1.3` to `1.1.4`. Units only take a higher number.
2. Put a one-line summary in `firmware/release_notes.txt` (ornament) or `firmware/release_notes_ws35.txt` (desktop). It's shown on the unit's update screen.
3. Commit and push to `main`. GitHub builds it, signs it and publishes it (Actions tab, about 5 minutes).
4. Each unit offers the update at its next power-up and installs it after 10 s unless someone taps Skip.

## Updating one unit by hand
1. In the IDE: **Sketch > Export Compiled Binary**. Use `C130J_HDD_Radar.ino.bin` from the sketch's `build` folder (not the bootloader or partitions file).
2. Power the unit up holding the screen until the cyan bar fills. The setup page opens.
3. Join `C130J-HDD-SETUP`, open the setup page, tap **Update**, choose the `.bin`, and upload. Settings and calibration are kept.

## Settings
Everything adjustable is in the `config.h` tab: touch calibration, colour inversion, Santa timing, etc.
