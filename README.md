# C-130J Santa Tracker (HDD Radar)

A desk-sized (or tree-sized) tribute to the C-130J head-down display. It's an ESP32 "Cheap Yellow Display" that shows live ADS-B traffic near you with TCAS-style symbology, in a 3D-printed bezel modeled on the CMDU.

![Radar screens](docs/images/radar_screens.png)

## Features
- **Live traffic** from the community [adsb.lol](https://adsb.lol) feed (any readsb/tar1090 JSON feed works, including your own receiver).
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

| Power-up page | Setup screen | Santa |
|---|---|---|
| ![boot](docs/images/boot.png) | ![setup](docs/images/setup.png) | ![santa](docs/images/santa.png) |

## Hardware
- ESP32 "Cheap Yellow Display", 240×320 (any of the variants in the diagram)
- USB-C cable and any phone charger

![Board detection](docs/images/board-detection.png)

## Firmware
Two copies of the same code:
- `firmware/platformio/`: open the folder in VS Code with PlatformIO and click Upload. Everything is configured in `platformio.ini`.
- `firmware/arduino/`: Arduino IDE. Follow `ARDUINO_IDE_SETUP.md`:
  - ESP32 core **2.0.17**
  - TFT_eSPI, ArduinoJson 7 and WiFiManager
  - copy the included `User_Setup.h` into the TFT_eSPI library folder
  - Partition Scheme: **Huge APP**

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
- **Feed certificate:** the HTTPS connection to the feed doesn't check the server's certificate (the data is public). Demo mode runs with WiFi off.
- **Don't connect it to government networks.**

Not for navigation or traffic avoidance.

## Credits
Concept and design by Jason Seritt.
- Display library: [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI).
- Traffic data: [adsb.lol](https://adsb.lol) (community ADS-B).

MIT licence: see `LICENSE`.
