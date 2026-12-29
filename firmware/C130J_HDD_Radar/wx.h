#pragma once
// Weather radar overlay + NWS alert line (3.5" desktop build, WX_FEATURES).
//   Radar : ECCC North American composite, surface precipitation type (rain / snow /
//           mixed / freezing rain / hail, light-moderate-heavy), drawn under the range
//           rings in airborne-radar style colours.
//   Alerts: NWS active alerts for the home location, one line under the display;
//           flashes red twice when a new kind of alert appears.
// Entertainment only: data can be minutes old or missing. Not for safety decisions.
#include "app.h"
#if WX_FEATURES

void wxStart();                       // after WiFi / demo is decided (starts the fetch task)
void wxRequestRefresh();              // settings changed: fetch again now
// Called from hddDraw(): radar first (under everything), strips last.
void wxDrawRadar(int cx, int cy, int r, bool arc, int topY, int botY);
void wxDrawStrips();

struct WxInfo {
  bool     radarOn, alertsOn;
  uint32_t radarOkMs, alertOkMs;      // millis() of last success, 0 = never
  int      radarErr, alertErr;        // last failure (HTTP code or negative), 0 = ok
  int      precipPx;                  // radar pixels with precipitation in the last image
  int      nAlerts;
};
void wxGetInfo(WxInfo& out);

// Warning areas (NWS polygons and county outlines) for the radar to draw.
// pts are lat,lon pairs; a NaN latitude separates rings. Hold the lock while drawing.
enum WxPolyKind : uint8_t { WXP_TOR_W, WXP_SVR_W, WXP_FFW_W, WXP_TOR_A, WXP_SVR_A, WXP_NKIND };   // _W warning, _A watch
bool     wxKindIsWatch(uint8_t k);
bool     wxKindEnabled(uint8_t k);        // per the weather page settings
uint16_t wxKindColour(uint8_t k);
struct WxPolyRef { uint8_t kind; const float* pts; int n; };
int  wxPolysLock(const WxPolyRef** out);   // returns how many
void wxPolysUnlock();

#endif
