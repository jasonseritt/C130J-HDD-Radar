#pragma once
// =====================================================================
//  C-130J HDD-style ADS-B traffic display  -  user configuration
// =====================================================================

#include <Arduino.h>                  // (brings in the chip type for the board selection below)

// ---------- Board family ----------
// Picked automatically from the chip you compile for:
//   ESP32    -> 2.4" Cheap Yellow Display ornament (the boards below)
//   ESP32-S3 -> Waveshare ESP32-S3-Touch-LCD-3.5 desktop unit (320x480, see board_ws35.cpp)
#if defined(CONFIG_IDF_TARGET_ESP32S3)
  #define BOARD_WS35         1
#else
  #define BOARD_WS35         0
#endif

// Waveshare ESP32-S3-Touch-LCD-3.5 (display pins are in TFT_eSPI_User_Setup/User_Setup.h)
#define WS35_I2C_SDA         8       // touch, IO expander, power chip
#define WS35_I2C_SCL         7
#define WS35_BL_PIN          6       // backlight
#define WS35_EXPANDER_ADDR   0x20    // TCA9554: pin 1 = LCD reset
#define WS35_TOUCH_ADDR      0x38    // FT6336 capacitive touch
#define WS35_TOUCH_INVERT_X  0       // flip if taps land mirrored left/right
#define WS35_TOUCH_INVERT_Y  0       // flip if taps land mirrored top/bottom

// ---------- Hardware (2.4" ornament) ----------
// One firmware for ESP32-2432S024R, ESP32-2432S024C and ESP32-2432S028R.
// The board is detected at boot (see board.cpp); the serial monitor prints the result.
#define FORCE_BOARD          0       // 0 = auto-detect, 1 = 2.4" R, 2 = 2.4" C, 3 = 2.8" R
#define FORCE_PANEL          0       // 0 = auto-detect, 1 = ILI9341, 2 = ST7789
#define BL_PIN_24            27      // 2.4" backlight (a few revisions use 21)
#define BL_PIN_28            21      // 2.8" backlight

// Colour inversion for ILI9341 panels. Flip to 1 if that board shows a white
// background / photo-negative colours.
#define INVERT_24            0
#define INVERT_28            0

// ST7789 panels (some ...024C boards). Adjust if the image is mirrored or colours are off:
#define ST7789_MADCTL        0x00    // 0x00 normal, 0x40 mirror X, 0x80 mirror Y, +0x08 for BGR
#define ST7789_INVERT        1       // 1 = INVON (normal for IPS); 0 if the image looks negative

// Capacitive touch (CST820, I2C)
#define CAP_SDA              33
#define CAP_SCL              32
#define CAP_RST              25
#define CAP_ADDR             0x15
#define CAP_SWAP_XY          0       // reported in pixels already; fix orientation here if needed
#define CAP_INVERT_X         0
#define CAP_INVERT_Y         0

// 2.8" resistive touch (XPT2046 on its own bus). Defaults are a best guess for
// portrait - tap the corners, read "[touch] raw" in the serial monitor, adjust.
#define T28_Z_THRESHOLD      400
#define T28_RAW_X_MIN        240
#define T28_RAW_X_MAX        3800
#define T28_RAW_Y_MIN        400
#define T28_RAW_Y_MAX        3900
#define T28_SWAP_XY          0
#define T28_INVERT_X         1
#define T28_INVERT_Y         1

// 2.4" resistive touch (XPT2046 sharing the display bus). Watch the serial monitor while tapping the
// corners - raw values are printed - and adjust these if the crack
// starts in the wrong place.
#define TOUCH_Z_THRESHOLD    350     // raw pressure that counts as a touch
#define TOUCH_RAW_X_MIN      300
#define TOUCH_RAW_X_MAX      3800
#define TOUCH_RAW_Y_MIN      300
#define TOUCH_RAW_Y_MAX      3800
#define TOUCH_SWAP_XY        0
#define TOUCH_INVERT_X       0   // Jason's 024R boards: Y flipped only
#define TOUCH_INVERT_Y       1
#define TOUCH_DEBUG          1       // print raw touch values on each tap

// ---------- Defaults (all of these can be changed in the setup portal) ----------
// Default location: Little Rock AFB (what a new or factory-reset unit shows).
#define DEFAULT_LAT          34.9169f
#define DEFAULT_LON          -92.1497f
#define DEFAULT_HEADING      70      // which way is "up" on the display (deg true)
#define DEFAULT_RANGE_NM     20      // outer ring range
#define DEFAULT_FIELD_ELEV   311     // ft MSL - treated as "ownship" altitude
#define DEFAULT_MODE         0       // 0 = ARC (expanded, ownship at bottom), 1 = ROSE (360)
// Any readsb/tar1090-style JSON works. %LAT% %LON% %RAD% are filled in.
//   https://api.adsb.lol/v2/point/%LAT%/%LON%/%RAD%
//   https://api.airplanes.live/v2/point/%LAT%/%LON%/%RAD%
//   http://<your-pi>/tar1090/data/aircraft.json      (local receiver)
#define DEFAULT_FEED         "https://api.adsb.lol/v2/point/%LAT%/%LON%/%RAD%"

#define AP_NAME              "C130J-HDD-SETUP"   // setup WiFi network name
#define PORTAL_TIMEOUT_S     180     // setup screen gives up and starts DEMO mode after this
#define TZ_STRING            "CST6CDT,M3.2.0,M11.1.0"   // POSIX TZ, used for the Christmas schedule

// ---------- Software updates ----------
// Each board family has its own version and update file, so releasing one never
// offers anything to the other. Bump a version (and its release notes) to release.
#define FW_VERSION_CYD       "1.1.6"   // 2.4" ornament   -> update.json,      firmware/release_notes.txt
#define FW_VERSION_WS35      "1.2.8"   // 3.5" desktop    -> update-ws35.json, firmware/release_notes_ws35.txt
#define UPDATE_BASE          "https://jasonseritt.github.io/C130J-HDD-Radar/"
#if BOARD_WS35
  #define FW_VERSION         FW_VERSION_WS35
  #define UPDATE_URL         UPDATE_BASE "update-ws35.json"
  #define UPDATE_PRODUCT     "C130J-HDD-Radar-WS35"   // part of the signed message: no cross-installs
  #define UPDATE_MAX_SIZE    0x300000                 // 3 MB app slot
#else
  #define FW_VERSION         FW_VERSION_CYD
  #define UPDATE_URL         UPDATE_BASE "update.json"
  #define UPDATE_PRODUCT     "C130J-HDD-Radar"
  #define UPDATE_MAX_SIZE    0x1E0000                 // 1.9 MB app slot
#endif
#define UPDATE_PROMPT_S      10        // the update installs by itself after this unless SKIP is tapped

// ---------- On-device menu ----------
// Hold a finger on the radar for MENU_HOLD_MS to open a settings menu (format,
// range, sweep, heading, brightness, live/demo, Santa, WiFi setup) - no phone,
// no reboot. A quick tap still cracks the screen / calls Santa.
// Both boards (ornaments since 1.1.4). The 2.4" has no brightness row and uses
// taller rows so the buttons suit its smaller resistive screen.
#define DEVICE_MENU          1
#define MENU_HOLD_MS         2000
#define TAP_MAX_MS           700     // shorter than this counts as a tap
#define MENU_TIMEOUT_S       30      // the menu closes (and saves) after this long untouched

// ---------- Weather (3.5" desktop only) ----------
// Radar: Environment and Climate Change Canada's North American radar composite
// (Canadian + US NEXRAD radars), surface precipitation type layer - one image gives
// rain / snow / mixed / freezing rain / hail and light / moderate / heavy.
// Alerts: US National Weather Service active alerts for the home location.
// For fun only - see the disclaimer on the project page.
#define WX_FEATURES          BOARD_WS35
#define WX_RADAR_URL         "https://geo.weather.gc.ca/geomet?service=WMS&version=1.3.0&request=GetMap" \
                             "&layers=Radar_1km_SfcPrecipType&styles=SfcPrecipType_Dis&crs=EPSG:4326" \
                             "&format=image/png&transparent=true"
#define WX_IMG_PX            320       // radar image is WX_IMG_PX square
#define WX_INTERVAL_MS       360000    // the composite updates every 6 min
#define WX_STALE_MS          1800000   // stop drawing radar older than 30 min
#define ALERT_URL            "https://api.weather.gov/alerts/active?point=%.4f,%.4f"
#define ALERT_INTERVAL_MS    60000     // every minute
#define POLY_INTERVAL_MS     120000    // warning areas (polygons, county outlines) every 2 min
#define NWS_USER_AGENT       "(C130J-HDD-Radar, github.com/jasonseritt/C130J-HDD-Radar)"

// ---------- Alert sounds (3.5" desktop only) ----------
// A new NWS warning plays a klaxon (three quick bursts); a new watch, advisory or
// statement plays a double chime. Once per alert, only when it's first issued. SOUND in the menu.
#define SND_FEATURES         BOARD_WS35
#define SND_VOLUME           70        // codec output level, 0-100

// ---------- Runways ----------
// Runway centrelines from OurAirports (public domain), built into the firmware by
// tools/make_runways.py: open runways of 3,000 ft or longer with surveyed ends.
// Drawn above the weather and under the traffic. Always on.
#define RWY_FEATURES         1         // both boards (ornament since 1.1.6)
#define RWY_RADIUS_NM        85        // keep runways this close to home (largest range + margin)
#if BOARD_WS35
#define RWY_MAX_NEAR         300       // nearest ones kept if an area has more
#else
#define RWY_MAX_NEAR         120       // ornament: no PSRAM, keep the list small (2 KB)
#endif
#define C_RWY                0xC618    // light grey, apart from the cyan traffic

// ---------- CMDU power-up page ----------
#define CMDU_SERIAL          "03094"
// December: HAPPY HOLIDAYS <year>. Rest of the year: POWER OK / IBIT PASSED / SOFTWARE / BOOTING.
#define BOOT_SCREEN_MS       4000    // power-up page on boot (hold screen here for setup)

// ---------- Data ----------
#define FETCH_INTERVAL_MS    15000   // poll rate; +/- 3 s random jitter so several units don't poll in step.
                                     // Public feeds rate-limit per internet address: many units on one network add up.
// Backup feeds, tried automatically when the setup-page feed refuses us (rate limit,
// blocked, down). Same %LAT% %LON% %RAD% template. Set to "" to disable one.
#define FEED_BACKUP_1        "https://opendata.adsb.fi/api/v2/lat/%LAT%/lon/%LON%/dist/%RAD%"
#define FEED_BACKUP_2        ""      // airplanes.live now wants an API key (Dec 2026)
#define FEED_RETRY_PRIMARY_MS (30UL * 60 * 1000)   // on a backup, go back and try the main feed this often
#define STALE_MS             45000   // show NO DATA after this long without a good fetch
#define MAX_TRACKS           60
#define CAL_TIMEOUT_S        60        // resistive touch calibration gives up (keeps defaults) after this
#define HIST_LEN             6       // ghost-trail points per aircraft
#define SHOW_GROUND          0       // 1 = plot aircraft reporting "ground"
#define SHOW_CALLSIGN        1       // callsign next to each target

// ---------- Look ----------
#define SWEEP_STYLE          1       // DEFAULT ARC-mode scan (changeable on the setup page): 0 = off,
                                     // 1 = single sweep line, 2 = scan marker on the outer arc (like a real WX radar)
#define SWEEP_PAINT          1       // targets flash white as the sweep passes over them
#define SWEEP_HALF_ANGLE     60      // degrees each side of the nose
#define SWEEP_PERIOD_MS      2400    // time for one side-to-side pass
#define FRAME_MS             40      // ~25 fps

// "Threat" colouring - TCAS-style symbols, but NOT real TCAS logic.
#define TA_RANGE_NM          3.0f    // amber circle inside this range...
#define TA_REL_ALT_FT        2000    // ...and below this height above the field
#define PROX_RANGE_NM        6.0f    // filled diamond inside this range...
#define PROX_REL_ALT_FT      4000    // ...and below this height above the field
// Squawk 7500 / 7600 / 7700 always draws as a red square.

// ---------- Shatter gag ----------
#define SHATTER_CRACK_MS     450     // crack propagation time
#define SHATTER_HOLD_MS      5000    // from impact until the display "resets"
#define REBOOT_MS            2500    // power-up page shown after the "power cycle"

// ---------- Christmas ----------
// Tap anywhere along the top band (header / heading box) to launch Santa. Anywhere else shatters.
#define SANTA_MS             20000   // time for one pass across the screen
#define SANTA_AUTO           1       // 1 = automatic flyovers in December, 0 = tap only
#define SANTA_DEC_INTERVAL_MS   (15UL * 60 * 1000)  // December: every 15 min
#define SANTA_EVE_INTERVAL_MS   (3UL * 60 * 1000)   // Dec 24 17:00 - Dec 25 07:00: every 3 min
#define SNOW_MODE            1       // 0 = off, 1 = December only, 2 = always
#define SNOW_FLAKES          36

// ---------- Colours (RGB565) ----------
#define C_BLACK    0x0000
#define C_WHITE    0xFFFF
#define C_GREEN    0x07E0
#define C_CYAN     0x07FF
#define C_AMBER    0xFD80
#define C_RED      0xF800
#define C_MAGENTA  0xF81F
#define C_DIMCYAN  0x0451
#define C_DIMGREEN 0x02C0
#define C_GRAY     0x632C
