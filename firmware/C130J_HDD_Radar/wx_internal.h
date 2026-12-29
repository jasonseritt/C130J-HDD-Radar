#pragma once
// State shared by wx_render.cpp (draw task) and wx_net.cpp (fetch task).
#include "wx.h"
#if WX_FEATURES

// Precipitation classes (0 = none). Order matches ECCC's SfcPrecipType_Dis legend.
enum WxClass : uint8_t {
  WX_NONE = 0,
  WX_RA_L, WX_RA_M, WX_RA_H, WX_HAIL,
  WX_SN_L, WX_SN_M, WX_SN_H,
  WX_MX_L, WX_MX_M, WX_MX_H,
  WX_FZ_L, WX_FZ_H,
  WX_NCLASS
};

uint8_t wxClassify(uint8_t r, uint8_t g, uint8_t b, uint8_t a);   // ECCC legend colour -> class

struct WxImage {
  uint8_t* cls;                       // WX_IMG_PX * WX_IMG_PX classes, row 0 = north
  float    latS, latN, lonW, lonE;    // area the image covers
  int      rangeNm;                   // display range it was fetched for
  float    homeLat, homeLon;
  uint32_t okMs;                      // millis() when it arrived
  uint32_t ver;                       // bumps on every new image
};

struct WxAlert {
  char     event[48];                 // e.g. "Winter Storm Warning"
  int64_t  ends;                      // UTC epoch seconds, 0 = unknown
  uint32_t evHash;
};

static const int WX_MAX_ALERTS = 6;

struct WxShared {
  WxImage  img;                       // front image (drawn)
  uint8_t* back;                      // fetch task decodes into this, then swaps
  int      radarErr;
  int      precipPx;
  WxAlert  al[WX_MAX_ALERTS];
  uint8_t  nAl;
  uint32_t alVer;                     // bumps when the list changes
  uint32_t alOkMs;
  int      alErr;
  bool     alNew;                     // a new kind of alert appeared: flash the line
  bool     wantRadar;                 // draw side asks for a fresh image (range moved)
  bool     sim;                       // demo data
};
extern WxShared g_wx;

void wxLock();
void wxUnlock();
void* wxAlloc(size_t n);              // PSRAM on the device
void wxSynthDemo();                   // demo-mode radar + alert
int64_t wxParseIso(const char* s);    // "2026-12-24T01:00:00-05:00" -> UTC epoch, 0 if bad
uint32_t wxHash(const char* s);
int  wxAlertRank(const char* event);  // 0 warning, 1 watch, 2 advisory, 3 other
int  wxAlertPriority(const char* event);   // alert line order, 0 = tornado warning first
int  wxAreaKind(const char* event);   // one of WxPolyKind if it's a drawn type, else -1

// Warning-area sets: built by the fetch task, swapped in whole for the draw side.
struct WxPolySet;
WxPolySet* wxPolyNew();
void wxPolyAdd(WxPolySet* s, uint8_t kind, uint32_t id, const float* pts, int n);   // pts as in wx.h
bool wxPolyHas(const WxPolySet* s, uint32_t id);
void wxPolySwap(WxPolySet* s);            // takes ownership; frees the previous set
void wxPolySimDemo();                     // demo mode: a warning box and a watch area
void wxSimAlerts();                       // demo mode: alerts matching those areas

#endif
