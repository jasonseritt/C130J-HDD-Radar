# C-130J HDD Radar

A desk-sized (or tree-sized) tribute to the C-130J head-down display. The 2026 holiday edition is the Santa Tracker ornament. It's an ESP32 "Cheap Yellow Display" that shows live ADS-B traffic near you with TCAS-style symbology, in a 3D-printed bezel modeled on the CMDU.

**Project page, browser flasher and downloads: https://jasonseritt.github.io/C130J-HDD-Radar/**

![Radar screens](docs/images/radar_screens.png)

## Features
- **Live traffic** from the community [adsb.lol](https://adsb.lol) feed (any readsb/tar1090 JSON feed works, including your own receiver). If the feed rate-limits or refuses the unit, it switches by itself to [adsb.fi](https://adsb.fi), and tries the main feed again every 30 minutes.
- **TCAS-style symbols:**
  - hollow and filled diamonds, amber circle, red square for squawk 7500/7600/7700
  - relative altitude in hundreds of feet
  - climb/descent arrows
  - ghost trails
- **ARC or ROSE format**, with a weather-radar-style scan (sweep line or arc marker). Targets flash white as the scan passes.
- **CMDU power-up page:**
  - colour bars, SN band and colour swatch table
  - heartbeat dials
  - a holiday greeting
- **Demo mode:** simulated traffic with no WiFi, including a C-130 in the pattern.
- **Christmas mode:**
  - tap the top of the screen and Santa's sleigh crosses the scope, with NORAD tracking
  - automatic flyovers in December
  - snow
- **Shattered-screen gag:** tap anywhere else and the screen cracks, then "power-cycles" 5 s later.
- **One firmware for three board variants,** detected at boot (diagram below).
- **Touch calibration** (3 taps) saved per board. **Factory reset** from the setup page.
- **Software updates at power-up:** signed, with a 10-second Skip option and automatic rollback if new firmware fails.

| Power-up page | Setup screen | Santa |
|---|---|---|
| ![boot](docs/images/boot.png) | ![setup](docs/images/setup.png) | ![santa](docs/images/santa.png) |

## Hardware
- ESP32 "Cheap Yellow Display", 240×320 (any of the variants in the diagram)
- USB-C cable and any phone charger

![Board detection](docs/images/board-detection.png)

## Firmware
**Easiest:** flash it from Chrome or Edge on the [project page](https://jasonseritt.github.io/C130J-HDD-Radar/#flash).

To build it yourself, the code is in `firmware/C130J_HDD_Radar/` (one copy, used by both tools):
- **Arduino IDE:** follow `firmware/ARDUINO_IDE_SETUP.md`:
  - ESP32 core **2.0.17**
  - TFT_eSPI, ArduinoJson 7 and WiFiManager
  - copy the included `User_Setup.h` into the TFT_eSPI library folder
  - Partition Scheme: **Minimal SPIFFS (1.9MB APP with OTA)**
- **PlatformIO:** open `firmware/` in VS Code with PlatformIO and click Upload. Everything is configured in `platformio.ini`.

### Releasing an update
1. Bump `FW_VERSION` in `firmware/C130J_HDD_Radar/config.h` and write a one-line summary in `firmware/release_notes.txt`.
2. Push to `main`. The GitHub Action (`.github/workflows/build.yml`) compiles the firmware, signs the update with the `SIGNING_KEY` secret, and publishes the site, flasher and update file to GitHub Pages.
3. Units offer the update at their next power-up.

The firmware only installs updates signed with that key, so keep the private key out of the repo.

User options are in `config.h`:
- default location: Little Rock AFB
- touch defaults, sweep style, Santa schedule, snow and colours

### First boot
1. Touch calibration: tap the three crosshairs (resistive boards only).
2. WiFi setup:
   - Join `C130J-HDD-SETUP` from a phone, pick your home WiFi and enter your location.
   - Or tap the screen for demo mode.
3. Change settings later: hold the screen during the power-up page.
   - About 2 s: settings.
   - About 6 s: settings plus touch recalibration.

## Case
`case/` holds a parametric [CadQuery](https://cadquery.readthedocs.io) model of a CMDU-style bezel:
- engraved hex screws, inclinometer and +/− rocker
- a snap-on back and a hanging ring

| File | Use |
|---|---|
| `stl/PRINT_1_front_facedown.stl` | Bezel, prints face-down, no supports |
| `stl/PRINT_2_back_platedown.stl` | Snap-on back |
| `stl/TEST_*.stl` | Quick fit tests (window/pocket, snap) |
| `step/*.step` | For Fusion 360 or other CAD |
| `cmdu_case.py` | Source. All dimensions are at the top |

Print with a 0.4 mm nozzle at 0.16–0.2 mm layers. The snap ridges and engraved details are too fine for a 0.6 mm nozzle.

![Case](docs/images/case_preview.png)

## Security
- **Receive-only:** it downloads public flight data over HTTPS. The only thing it sends is the location you enter, so the feed can return nearby traffic.
- **Nothing else on board:** no camera, microphone, accounts or listening services after setup. The WiFi password is stored only on the device.
- **Setup network:** `C130J-HDD-SETUP` is an open network that only exists while the setup screen is showing.
- **Updates:** at power-up the unit downloads the project's signed update file from GitHub Pages. It only installs firmware signed with the project key, checks the download's SHA-256 first, and rolls back if new firmware fails to start. Updates can be turned off on the setup page.
- **Feed certificate:** the HTTPS connections don't check the server's certificate (the flight data is public, and updates are protected by their signature instead). Demo mode runs with WiFi off.
- **Don't connect it to government networks.**

Not for navigation or traffic avoidance.

## Credits
Concept and design by Jason Seritt.
- Display library: [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI).
- Traffic data: [adsb.lol](https://adsb.lol), with [adsb.fi](https://adsb.fi) as the backup (community ADS-B, non-commercial use).

MIT licence: see `LICENSE`.
