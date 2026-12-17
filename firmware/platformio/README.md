# C-130J HDD-Style ADS-B Traffic Display

Firmware for the "Cheap Yellow Display" boards. **One build runs on all three variants and detects which one it's on at boot:**

| Board | Touch | Display | Backlight | How it's detected |
|---|---|---|---|---|
| ESP32-2432S024**R** (2.4") | XPT2046 resistive, shares display bus | ILI9341 | GPIO27 | Neither of the checks below |
| ESP32-2432S024**C** (2.4") | CST820 capacitive, I2C 0x15 (SDA 33 / SCL 32) | ILI9341 or ST7789 | GPIO27 | CST820 answers on I2C |
| ESP32-2432S028**R** (2.8") | XPT2046 resistive, own bus (CLK 25 / MOSI 32 / MISO 39 / CS 33) | ILI9341 (some ST7789) | GPIO21 | XPT2046 answers on its own bus |

The serial monitor prints the result at boot. Example: `[board] detected 2432S028R (2.8" resistive), backlight GPIO21`. If detection ever guesses wrong, set `FORCE_BOARD` in `config.h`.

Detection goes by **how the board is wired**, not by its size or what the listing calls it. Some 2.4" boards are sold as "2432S028R" and use the 2.8" wiring; they're detected and run correctly either way. All of them are 240x320, so the layout is identical.

On 024R-type boards both GPIO21 and GPIO27 are driven for the backlight, which covers both revisions.

Portrait layout, TCAS-style symbology, a weather-radar sweep, and a touch-triggered cracked-screen gag that power-cycles itself.

## Build & flash (no command line needed)
1. Install VS Code and the **PlatformIO IDE** extension.
2. In PlatformIO, open this folder: Home > Open Project.
3. Plug the board in. Click the **arrow (Upload)** in the blue status bar at the bottom. Libraries download on their own the first time.
4. To see debug output, click the **plug icon (Serial Monitor)**.

## First boot: WiFi or demo
After the power-up page, a new unit shows a **WIFI SETUP** screen and opens its own WiFi network, **C130J-HDD-SETUP**. There are three ways out:

| What the recipient does | Result |
|---|---|
| Joins `C130J-HDD-SETUP` from a phone, picks their home WiFi, enters location, taps Save | **Live mode**: real ADS-B traffic. WiFi is remembered from then on |
| **Taps the screen** | **Demo mode**: simulated traffic, WiFi off. Remembered, so it boots straight to demo every time |
| Does nothing for 3 minutes | Demo mode for this power-on only. It offers setup again next boot |

Demo traffic:
- a C-130 ("HERKY01") flying the pattern around the field
- an arrival descending inbound
- a departure climbing out
- five airliners and C-17s crossing at altitude

The header shows **SIM** instead of ARC/ROSE.

To switch a demo unit to WiFi, or change location later, **hold a finger on the screen during the power-up page** until the cyan bar along the bottom fills (about 2 s).

Notes:
- The setup page has these fields: lat/lon, display heading, range (NM), ground elevation, format (0 = ARC, 1 = ROSE) and feed URL.
- The ESP32 only does **2.4 GHz WPA2-Personal** (a normal home router). It can't join enterprise/badge-login networks or guest networks with a sign-in page, so most work networks won't work.
- **Demo mode has no clock.** The time reads `----Z`, and snow plus automatic Santa run whenever the firmware was **built in December**, since it can't know the date. The Christmas Eve 3-minute schedule needs live mode.

## Data feeds
Any readsb/tar1090-format JSON works:
- `https://api.adsb.lol/v2/point/%LAT%/%LON%/%RAD%` (default)
- `https://api.airplanes.live/v2/point/%LAT%/%LON%/%RAD%`
- `http://<pi-ip>/tar1090/data/aircraft.json` (your own receiver). This one is faster and needs no TLS.

## What's on screen
| Symbol | Meaning |
|---|---|
| Hollow cyan diamond | Other traffic |
| Filled cyan diamond | Within 6 NM and below 4,000 ft above field |
| Amber circle | Within 3 NM and below 2,000 ft above field |
| Red square | Squawk 7500/7600/7700. The footer also flashes |
| `+25` / `-04` | Relative altitude in hundreds of ft (above/below the symbol) |
| Arrow | Climbing or descending at 500 fpm or more |
| Grey dots | Ghost trail (last 6 positions) |

The colours follow TCAS conventions, but the threat logic is simple range/height thresholds, not real TCAS. You can tune them in `include/config.h`.

The footer shows the closest aircraft. The header shows UTC time from NTP and the track count.

## Power-up page
Based on the C-130J CMDU power-up page:
- colour bars with **AFETS**
- serial number band
- colour swatch table
- **HAPPY HOLIDAYS** with letters that twinkle red/green
- a 7-segment **2026**
- spinning heartbeat dials in the bottom corners

`BAR_LABEL`, `HOLIDAY_YEAR` and `CMDU_SERIAL` are in `config.h`. The same page plays after the shatter gag "power-cycles".

## Christmas mode
- **Tap the heading box** (top centre) to bring Santa through. His sleigh, four pairs of reindeer and Rudolph (nose blinking) cross the scope on a curved path that passes close to ownship. He leaves a sparkle trail and carries a TCAS-style `+05` / `SANTA` tag.
  - While he's up, the header reads **NORAD** and the footer alternates **HO HO HO** and **SANTA1 SLEI +005**.
- **Automatic flyovers:** every 15 min in December, and every 3 min from 17:00 on Dec 24 to 07:00 on Dec 25. Set `SANTA_AUTO 0` for tap only.
- **Snow:** light snowfall in December (`SNOW_MODE`: 0 off, 1 December, 2 always).
- `TZ_STRING` sets local time for the schedule (default US Central). The header clock stays in Zulu.

## Shatter gag
Tap anywhere except the heading box and this happens:
1. The frame freezes.
2. A crack spreads out from your finger.
3. LCD damage appears: ink bleed, dead columns, flickering stripe lines, backlight stutter.
4. At 5 s the backlight drops, the CMDU power-up page runs, and the radar comes back.

The timings are in `config.h` (`SHATTER_*`, `REBOOT_MS`).

## If something looks wrong
| Symptom | Fix (in `platformio.ini` or `config.h`) |
|---|---|
| White background / inverted colours | `INVERT_24 1` or `INVERT_28 1` (whichever board) |
| Red and blue swapped | Uncomment `-DTFT_RGB_ORDER=TFT_BGR` |
| Garbled or shifted image | Swap `ILI9341_2_DRIVER` for `ILI9341_DRIVER` |
| Screen stays dark | Check the serial monitor for which type was detected; set `FORCE_BOARD` if it's wrong |
| 028R-type: taps land in the wrong place | Tap the corners, read `[touch] raw`, then set `T28_RAW_*` / `T28_SWAP_XY` / `T28_INVERT_*` |
| C board: image mirrored | Change `ST7789_MADCTL` (0x40 mirrors X, 0x80 mirrors Y) |
| C board: colours look like a negative | `ST7789_INVERT 0` |
| C board: red/blue swapped | Add 0x08 to `ST7789_MADCTL` |
| Detection guesses wrong | Set `FORCE_BOARD` / `FORCE_PANEL` in `config.h` |
| C board: taps land in the wrong place | `CAP_SWAP_XY` / `CAP_INVERT_X` / `CAP_INVERT_Y` |
| Santa won't trigger from the heading box / crack starts in the wrong spot | Tap the corners, read the `[touch] raw` lines in the serial monitor, then set `TOUCH_RAW_*` / `TOUCH_SWAP_XY` / `TOUCH_INVERT_*` |
| Taps don't register, or it triggers by itself | Adjust `TOUCH_Z_THRESHOLD` |
| `HTTP -1` or JSON errors | Check the feed URL. Public APIs rate-limit, so keep `FETCH_INTERVAL_MS` at 5 s or more |

## Case notes
Flash it and check which end is "up" before you model the bezel. If it's upside down for your case, change `tft.setRotation(0)` to `2` in `main.cpp`. The touch mapping may then need its `TOUCH_INVERT_*` flags flipped. Leave access to the USB connector and the BOOT/RST buttons.
