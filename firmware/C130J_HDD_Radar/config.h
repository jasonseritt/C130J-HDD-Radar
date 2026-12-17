#pragma once
// =====================================================================
//  C-130J HDD-style ADS-B traffic display  -  user configuration
// =====================================================================

// ---------- Hardware ----------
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
#define FW_VERSION           "1.1.1"   // bump this to release; units offer the update at power-up
#define UPDATE_URL           "https://jasonseritt.github.io/C130J-HDD-Radar/update.json"
#define UPDATE_PROMPT_S      10        // the update installs by itself after this unless SKIP is tapped

// ---------- CMDU power-up page ----------
#define CMDU_SERIAL          "03094"
#define BAR_LABEL            "AFETS"   // big text on the colour bars
#define HOLIDAY_YEAR         "2026"    // 7-segment year under HAPPY HOLIDAYS (digits only)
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
