#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "config.h"

struct Settings {
  float  lat;
  float  lon;
  int    heading;
  int    rangeNm;
  int    fieldElev;
  int    mode;        // 0 = ARC, 1 = ROSE
  int    sweep;       // 0 off, 1 sweep line, 2 scan marker
  String feed;
  bool   demo;        // remembered "no WiFi" choice
  bool   autoUpd;     // check for software updates at power-up
#if BOARD_WS35
  uint8_t bright;     // backlight, percent
  bool   wx;          // weather radar overlay
  bool   alerts;      // NWS alert line (always on since 1.2.6)
  bool   rwy;         // runway overlay (always on since 1.2.6)
  bool   milOnly;     // show military traffic only
  // weather page
  bool   wxTor, wxSvr, wxFfw;   // draw (and sound) tornado / severe t-storm / flash flood
  bool   wxWatch;     // include watches (tornado, severe t-storm)
  bool   alertAll;    // alert line: every alert covering home (else only the chosen types)
  bool   sndWarn;     // klaxon for a new chosen warning
  bool   sndChime;    // chime for a new chosen watch, and emergency squawks
#endif
};
extern Settings g_set;
extern const char* g_resetWhy;            // last restart reason, for the INFO page

struct Track {
  char     hex[8];
  char     flight[10];
  char     type[6];
  float    lat, lon;
  int32_t  alt;
  bool     hasAlt;
  bool     ground;
  bool     hasTrk;
  float    gs;          // knots
  float    trk;         // deg true
  int16_t  vrate;       // fpm
  uint16_t squawk;
  bool     mil;         // military (feed's dbFlags bit 1, or the US military address block)
  float    seen;        // seconds since this position, at fetch time
  uint8_t  histN;
  float    histLat[HIST_LEN];
  float    histLon[HIST_LEN];
};

struct TrafficSnapshot {
  Track    t[MAX_TRACKS];
  uint8_t  n;
  uint32_t fetchMs;     // millis() when this data arrived
  uint32_t lastOkMs;    // 0 = never
  bool     ok;          // last fetch succeeded
  int16_t  lastErr;     // 0 ok; HTTP code or negative client error of the last failure
};

#if BOARD_WS35
  // 3.5" desktop: tft/spr redraw the 240x320 layout natively at 320x480 (gfx_ws35.h).
  #include "gfx_ws35.h"
  extern Gfx tft;
  extern Gfx spr;
  // Direct drawing reaches the panel at the next delay(), as it did on the 2.4" board.
  #define delay(ms) (gfxFlush(), ::delay(ms))
#else
  extern TFT_eSPI    tft;
  extern TFT_eSprite spr;
#endif

extern bool g_demo;
// The frame is drawn in two passes through a half-height buffer (saves ~38 KB
// for HTTPS). Everything time-based reads g_frameMs so both halves match;
// state that advances per frame only advances on pass 0.
extern uint32_t g_frameMs;
extern uint8_t  g_pass;
static const int BUF_H = BOARD_WS35 ? 320 : 160;   // 3.5": one full frame in PSRAM
