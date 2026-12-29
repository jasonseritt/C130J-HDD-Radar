// Weather overlay drawing, demo data and helpers (3.5" desktop build).
// Network side is in wx_net.cpp.
#include "wx_internal.h"
#if WX_FEATURES
#include <time.h>
#include <math.h>
#include <string.h>
#include <ctype.h>

#if defined(WX_SIM)
  void wxLock() {}
  void wxUnlock() {}
  void* wxAlloc(size_t n) { return calloc(1, n); }
#else
  #include <esp_heap_caps.h>
  #include <freertos/FreeRTOS.h>
  #include <freertos/semphr.h>
  static SemaphoreHandle_t s_mtx = nullptr;
  void wxLock()   { if (!s_mtx) s_mtx = xSemaphoreCreateMutex(); xSemaphoreTake(s_mtx, portMAX_DELAY); }
  void wxUnlock() { xSemaphoreGive(s_mtx); }
  void* wxAlloc(size_t n) {
    void* p = heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : calloc(1, n);
  }
#endif

WxShared g_wx;

// ---------- classification ----------
// ECCC SfcPrecipType_Dis legend, read from GetLegendGraphic (Dec 2026).
static const uint8_t LEGEND[WX_NCLASS - 1][3] = {
  { 154, 253, 154 },   // light rain
  {   0, 203,   0 },   // moderate rain
  {   0, 128,   0 },   // heavy rain
  { 254, 192,   7 },   // hail / rain
  { 127, 223, 235 },   // light snow
  {  71, 164, 240 },   // moderate snow
  {   0,   0, 224 },   // heavy snow
  { 224, 189, 230 },   // light mixed
  { 195, 109, 210 },   // moderate mixed
  { 155,  39, 175 },   // heavy mixed
  { 254, 203, 200 },   // light freezing rain
  { 254,  30,  13 },   // moderate / heavy freezing rain
};

uint8_t wxClassify(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  if (a < 128) return WX_NONE;
  int best = 0; long bestD = 1L << 30;
  for (int i = 0; i < WX_NCLASS - 1; i++) {
    long dr = r - LEGEND[i][0], dg = g - LEGEND[i][1], db = b - LEGEND[i][2];
    long d = dr * dr + dg * dg + db * db;
    if (d < bestD) { bestD = d; best = i; }
  }
  return bestD <= 3 * 40 * 40 ? (uint8_t)(best + 1) : WX_NONE;   // far from every colour: ignore
}

// ---------- display colours ----------
// Rain follows airborne weather radar: green / yellow / red, magenta for hail.
// Snow is blue to white, mixed is violet, freezing rain is pink.
static uint16_t rgb(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
static uint16_t s_col[WX_NCLASS];
static void initColours() {
  if (s_col[WX_RA_L]) return;
  s_col[WX_RA_L] = rgb(0, 150, 0);
  s_col[WX_RA_M] = rgb(210, 200, 0);
  s_col[WX_RA_H] = rgb(225, 0, 0);
  s_col[WX_HAIL] = rgb(230, 0, 230);
  s_col[WX_SN_L] = rgb(40, 80, 150);
  s_col[WX_SN_M] = rgb(80, 150, 230);
  s_col[WX_SN_H] = rgb(205, 225, 255);
  s_col[WX_MX_L] = rgb(95, 60, 125);
  s_col[WX_MX_M] = rgb(150, 85, 185);
  s_col[WX_MX_H] = rgb(200, 130, 235);
  s_col[WX_FZ_L] = rgb(190, 110, 140);
  s_col[WX_FZ_H] = rgb(255, 60, 130);
}

// ---------- radar raster ----------
// The image re-projected into panel pixels for the current geometry, rebuilt only
// when the image, range, heading or format changes.
static uint8_t* s_ras = nullptr;
static bool*    s_rowAny = nullptr;
static int      s_rasY0 = 0, s_rasH = 0;
struct RasKey { uint32_t ver; int cx, cy, r, rng, hdg, topY, botY; bool arc; };
static RasKey   s_key = { 0xFFFFFFFF, 0, 0, 0, 0, 0, 0, 0, false };

static void buildRaster(int cx, int cy, int r, bool arc, int topY, int botY) {
  using namespace ws35;
  s_rasY0 = sy(topY);
  int y1 = sy(botY);
  int h = y1 - s_rasY0;
  if (!s_ras || h > s_rasH) {
    free(s_ras); free(s_rowAny);
    s_ras = (uint8_t*)wxAlloc((size_t)PANEL_W * h);
    s_rowAny = (bool*)wxAlloc(h * sizeof(bool));
  }
  s_rasH = h;
  if (!s_ras || !s_rowAny) { s_rasH = 0; return; }

  const WxImage& im = g_wx.img;
  float ppn = (float)r / g_set.rangeNm;
  float hd = g_set.heading * DEG_TO_RAD, c = cosf(hd), s = sinf(hd);
  float cosLat = cosf(g_set.lat * DEG_TO_RAD);
  float uK = WX_IMG_PX / (im.lonE - im.lonW), vK = WX_IMG_PX / (im.latN - im.latS);
  float r2 = (float)r * r, rr2 = (float)(r - 1) * (r - 1);
  for (int j = 0; j < h; j++) {
    uint8_t* row = s_ras + (size_t)j * PANEL_W;
    bool any = false;
    float ly = (s_rasY0 + j - OY) * 0.75f;
    for (int x = 0; x < PANEL_W; x++) {
      uint8_t v = WX_NONE;
      float lx = x * 0.75f;
      float dx = lx - cx, dy = cy - ly;
      bool in = arc ? (ly > topY && ly < botY && lx > 3 && lx < 237 && dx * dx + dy * dy <= r2)
                    : (dx * dx + dy * dy <= rr2);
      if (in && im.cls) {
        float xr = dx / ppn, yr = dy / ppn;
        float dE = xr * c + yr * s, dN = -xr * s + yr * c;
        float lat = g_set.lat + dN / 60.0f, lon = g_set.lon + dE / (60.0f * cosLat);
        int u = (int)((lon - im.lonW) * uK), vv = (int)((im.latN - lat) * vK);
        if (u >= 0 && u < WX_IMG_PX && vv >= 0 && vv < WX_IMG_PX) v = im.cls[vv * WX_IMG_PX + u];
      }
      row[x] = v;
      any |= v != WX_NONE;
    }
    s_rowAny[j] = any;
  }
}

void wxDrawRadar(int cx, int cy, int r, bool arc, int topY, int botY) {
  if (!g_set.wx) return;
  initColours();
  wxLock();
  const WxImage& im = g_wx.img;
  bool fresh = im.cls && im.okMs && (g_frameMs - im.okMs < WX_STALE_MS || g_wx.sim);
  if (fresh && (im.rangeNm != g_set.rangeNm || fabsf(im.homeLat - g_set.lat) > 0.01f ||
                fabsf(im.homeLon - g_set.lon) > 0.01f)) g_wx.wantRadar = true;   // refetch, keep drawing the old one
  if (g_wx.sim && g_wx.wantRadar) { wxSynthDemo(); g_wx.wantRadar = false; fresh = true; }
  if (!fresh) { wxUnlock(); return; }
  RasKey k = { im.ver, cx, cy, r, g_set.rangeNm, g_set.heading, topY, botY, arc };
  if (memcmp(&k, &s_key, sizeof k) != 0) { buildRaster(cx, cy, r, arc, topY, botY); s_key = k; }
  wxUnlock();

  for (int j = 0; j < s_rasH; j++) {
    if (!s_rowAny[j]) continue;
    const uint8_t* row = s_ras + (size_t)j * ws35::PANEL_W;
    int x = 0;
    while (x < ws35::PANEL_W) {
      uint8_t v = row[x];
      int x0 = x;
      while (x < ws35::PANEL_W && row[x] == v) x++;
      if (v) g_frame.drawFastHLine(x0, s_rasY0 + j, x - x0, s_col[v]);
    }
  }
}

void wxGetInfo(WxInfo& o) {
  wxLock();
  o.radarOn = g_set.wx; o.alertsOn = g_set.alerts;
  o.radarOkMs = g_wx.img.okMs; o.alertOkMs = g_wx.alOkMs;
  o.radarErr = g_wx.radarErr; o.alertErr = g_wx.alErr;
  o.precipPx = g_wx.precipPx; o.nAlerts = g_wx.nAl;
  wxUnlock();
}

// ---------- helpers ----------
uint32_t wxHash(const char* s) {
  uint32_t h = 2166136261u;
  while (*s) { h ^= (uint8_t)toupper((unsigned char)*s++); h *= 16777619u; }
  return h;
}

static int64_t daysFromCivil(int y, int m, int d) {            // Howard Hinnant's algorithm
  y -= m <= 2;
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

int64_t wxParseIso(const char* s) {
  if (!s || strlen(s) < 19) return 0;
  int Y, M, D, h, m, sec;
  if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &Y, &M, &D, &h, &m, &sec) != 6) return 0;
  int64_t t = daysFromCivil(Y, M, D) * 86400 + h * 3600 + m * 60 + sec;
  const char* z = s + 19;
  while (*z == '.' || isdigit((unsigned char)*z)) z++;          // fractional seconds
  if (*z == '+' || *z == '-') {
    int oh = 0, om = 0;
    if (sscanf(z + 1, "%2d:%2d", &oh, &om) >= 1) t -= (*z == '+' ? 1 : -1) * (int64_t)(oh * 3600 + om * 60);
  }
  return t;
}

int wxAlertRank(const char* ev) {
  char u[48]; size_t i = 0;
  for (; ev[i] && i < sizeof u - 1; i++) u[i] = (char)toupper((unsigned char)ev[i]);
  u[i] = 0;
  if (strstr(u, "WARNING"))  return 0;
  if (strstr(u, "WATCH"))    return 1;
  if (strstr(u, "ADVISORY")) return 2;
  return 3;
}

// Alert line order: tornado warning, severe thunderstorm warning, flash flood warning,
// other warnings, tornado watch, severe thunderstorm watch, other watches, advisories, rest.
int wxAlertPriority(const char* ev) {
  switch (wxAreaKind(ev)) {
    case WXP_TOR_W: return 0;
    case WXP_SVR_W: return 1;
    case WXP_FFW_W: return 2;
    case WXP_TOR_A: return 4;
    case WXP_SVR_A: return 5;
  }
  static const int8_t byRank[] = { 3, 6, 7, 8 };
  return byRank[wxAlertRank(ev)];
}

// ---------- alert line text ----------
static void replaceWord(char* s, size_t cap, const char* from, const char* to) {
  char* p = strstr(s, from);
  while (p) {
    size_t fl = strlen(from), tl = strlen(to), rest = strlen(p + fl);
    if (strlen(s) - fl + tl >= cap) return;
    memmove(p + tl, p + fl, rest + 1);
    memcpy(p, to, tl);
    p = strstr(p + tl, from);
  }
}

static void untilText(int64_t ends, char* out, size_t n) {
  out[0] = 0;
  if (ends <= 0) return;
  time_t te = (time_t)ends, now = time(nullptr);
  struct tm a, b; localtime_r(&te, &a); localtime_r(&now, &b);
  int h12 = a.tm_hour % 12; if (!h12) h12 = 12;
  char hm[12];
  if (a.tm_min) snprintf(hm, sizeof hm, "%d:%02d%s", h12, a.tm_min, a.tm_hour < 12 ? "AM" : "PM");
  else          snprintf(hm, sizeof hm, "%d%s", h12, a.tm_hour < 12 ? "AM" : "PM");
  static const char* DAY[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
  if (now > 1700000000 && (a.tm_yday != b.tm_yday || a.tm_year != b.tm_year)) snprintf(out, n, "%s %s", DAY[a.tm_wday], hm);
  else snprintf(out, n, "%s", hm);
}

// Shrinks the text step by step until it fits maxW panel pixels.
static void fitAlert(const WxAlert& a, bool sim, int maxW, char* out, size_t n) {
  static const char* ABBR[][2] = {
    { "WARNING", "WRN" }, { "ADVISORY", "ADVY" }, { "STATEMENT", "STMT" }, { "WATCH", "WTCH" },
    { "WEATHER", "WX" }, { "WINTER", "WNTR" }, { "THUNDERSTORM", "TSTM" }, { "SPECIAL", "SPCL" },
    { "HAZARDOUS", "HAZ" }, { "COASTAL", "CSTL" }, { "FREEZING", "FRZG" }, { "EXTREME", "EXTR" },
    { "SEVERE", "SVR" }, { "FLOOD", "FLD" }, { "TORNADO", "TOR" }, { "TEMPERATURE", "TEMP" },
  };
  char ev[64]; size_t i = 0;
  for (; a.event[i] && i < sizeof ev - 1; i++) ev[i] = (char)toupper((unsigned char)a.event[i]);
  ev[i] = 0;
  char until[20]; untilText(a.ends, until, sizeof until);
  const char* pre = sim ? "SIM " : "";

  for (int step = 0; step < 4; step++) {
    if (step == 1) for (int k = 0; k < 4; k++) replaceWord(ev, sizeof ev, ABBR[k][0], ABBR[k][1]);
    if (step == 2) for (size_t k = 4; k < sizeof ABBR / sizeof ABBR[0]; k++) replaceWord(ev, sizeof ev, ABBR[k][0], ABBR[k][1]);
    if (step == 3) until[0] = 0;
    if (until[0]) snprintf(out, n, "%s%s %s %s", pre, ev, step == 0 ? "UNTIL" : "TIL", until);
    else          snprintf(out, n, "%s%s", pre, ev);
    if (spr.textWidthNative(out, 2) <= maxW) return;
  }
  size_t l = strlen(out);                                     // still too long: trim
  while (l > 1 && spr.textWidthNative(out, 2) > maxW) out[--l] = 0;
}

static uint16_t alertColour(const char* ev) {
  int k = wxAreaKind(ev);
  if (k >= 0) return wxKindColour(k);
  switch (wxAlertRank(ev)) {
    case 0: return C_RED;
    case 1: return C_AMBER;
    case 2: return 0xFFE0;           // yellow
    default: return C_CYAN;
  }
}

// ---------- strips above / below the CMDU area ----------
void wxDrawStrips() {
  using namespace ws35;
  const int TOP_H = OY, BOT_Y = OY + CONTENT_H, BOT_H = PANEL_H - BOT_Y;
  initColours();
  uint32_t now = g_frameMs;

  WxInfo inf; wxGetInfo(inf);

  // top: weather status + colour key
  if (g_set.wx) {
    char b[24];
    uint16_t c = C_GREEN;
    if (g_wx.sim) strcpy(b, "WX SIM");
    else if (inf.radarOkMs && now - inf.radarOkMs < WX_STALE_MS) {
      unsigned age = (now - inf.radarOkMs) / 60000;
      snprintf(b, sizeof b, "WX %uM", age);
    } else if (inf.radarErr) { strcpy(b, "WX FAIL"); c = C_AMBER; }
    else { strcpy(b, "WX ---"); c = C_DIMCYAN; }
    spr.setTextDatum(ML_DATUM);
    spr.setTextColor(c);
    spr.drawStringNative(b, 6, TOP_H / 2, 2);

    struct { const char* t; uint8_t cls; } key[] = { { "RAIN", WX_RA_L }, { "SNOW", WX_SN_M }, { "MIX", WX_MX_M }, { "FZRA", WX_FZ_H } };
    int x = PANEL_W - 4;
    for (int i = 3; i >= 0; i--) {
      int w = spr.textWidthNative(key[i].t, 1);
      x -= w;
      spr.setTextDatum(ML_DATUM);
      spr.setTextColor(C_GRAY);
      spr.drawStringNative(key[i].t, x, TOP_H / 2, 1);
      x -= 11;
      spr.fillRectNative(x, TOP_H / 2 - 4, 8, 8, s_col[key[i].cls]);
      x -= 8;
    }
  }

  // bottom: NWS alert line
  if (!g_set.alerts) return;
  static uint32_t s_flashMs = 0, s_fmtVer = 0xFFFFFFFF;
  static int s_fmtIdx = -1;
  static char s_text[64];
  static uint16_t s_tc = C_CYAN;

  wxLock();
  if (g_wx.alNew) { g_wx.alNew = false; s_flashMs = now ? now : 1; }
  int pick[WX_MAX_ALERTS], n = 0;                            // ALERT LINE: ALL, or only the chosen types
  for (int i = 0; i < g_wx.nAl; i++) {
    int k = wxAreaKind(g_wx.al[i].event);
    if (g_set.alertAll || (k >= 0 && wxKindEnabled(k))) pick[n++] = i;
  }
  int idx = n ? (int)((now / 6000) % n) : -1;                 // rotate every 6 s, most serious first...
  if (n && wxAreaKind(g_wx.al[pick[0]].event) == WXP_TOR_W) idx = 0;   // ...but a tornado warning stays put
  WxAlert a; if (idx >= 0) a = g_wx.al[pick[idx]];
  uint32_t ver = g_wx.alVer;
  bool sim = g_wx.sim;
  wxUnlock();

  int cy = BOT_Y + BOT_H / 2;
  if (idx < 0) {
    spr.setTextDatum(MC_DATUM);
    if (inf.alertOkMs || sim) { spr.setTextColor(C_DIMGREEN); spr.drawStringNative("NO ACTIVE NWS ALERTS", PANEL_W / 2, cy, 1); }
    else if (inf.alertErr)    { spr.setTextColor(C_AMBER);    spr.drawStringNative("NWS ALERTS UNAVAILABLE", PANEL_W / 2, cy, 1); }
    else                      { spr.setTextColor(C_DIMCYAN);  spr.drawStringNative("CHECKING NWS ALERTS", PANEL_W / 2, cy, 1); }
    return;
  }

  int countW = n > 1 ? 30 : 0;
  ver ^= (uint32_t)n << 24;                                  // reformat if the filter changes the list
  if (ver != s_fmtVer || idx != s_fmtIdx) {
    fitAlert(a, sim, PANEL_W - 12 - countW, s_text, sizeof s_text);
    s_tc = alertColour(a.event);
    s_fmtVer = ver; s_fmtIdx = idx;
  }

  bool flashOn = false;
  if (s_flashMs) {
    uint32_t t = now - s_flashMs;
    if (t < 1200) flashOn = ((t / 300) % 2) == 0;              // red, off, red, off
    else s_flashMs = 0;
  }
  if (flashOn) spr.fillRectNative(0, BOT_Y + 1, PANEL_W, BOT_H - 1, C_RED);

  int textW = spr.textWidthNative(s_text, 2);
  int left = (PANEL_W - countW - textW) / 2;
  spr.setTextDatum(ML_DATUM);
  spr.setTextColor(flashOn ? C_WHITE : s_tc);
  spr.drawStringNative(s_text, left, cy + 1, 2);
  if (countW) {
    char cnt[8]; snprintf(cnt, sizeof cnt, "%d/%d", idx + 1, n);
    spr.setTextDatum(MR_DATUM);
    spr.setTextColor(flashOn ? C_WHITE : C_GRAY);
    spr.drawStringNative(cnt, PANEL_W - 4, cy, 1);
  }
}

// ---------- warning areas: storage shared with the fetch task ----------
// Only convective / flash-flood alerts are drawn: no advisories or statements.
int wxAreaKind(const char* ev) {
  if (!strcmp(ev, "Tornado Warning"))             return WXP_TOR_W;
  if (!strcmp(ev, "Severe Thunderstorm Warning")) return WXP_SVR_W;
  if (!strcmp(ev, "Flash Flood Warning"))         return WXP_FFW_W;
  if (!strcmp(ev, "Tornado Watch"))               return WXP_TOR_A;
  if (!strcmp(ev, "Severe Thunderstorm Watch"))   return WXP_SVR_A;
  return -1;
}
bool wxKindIsWatch(uint8_t k) { return k == WXP_TOR_A || k == WXP_SVR_A; }
bool wxKindEnabled(uint8_t k) {
  bool type = (k == WXP_TOR_W || k == WXP_TOR_A) ? g_set.wxTor : (k == WXP_SVR_W || k == WXP_SVR_A) ? g_set.wxSvr : g_set.wxFfw;
  return type && (!wxKindIsWatch(k) || g_set.wxWatch);
}
// Radar-app style: tornado red, severe thunderstorm amber, flash flood green. Watches use
// the same colour as their warning, drawn dashed.
uint16_t wxKindColour(uint8_t k) {
  switch (k) {
    case WXP_TOR_W: return 0xF800;     // red
    case WXP_SVR_W: return 0xFD20;     // amber
    case WXP_FFW_W: return 0x07E0;     // green
    case WXP_TOR_A: return 0xF800;
    case WXP_SVR_A: return 0xFD20;
  }
  return 0x8410;
}

static const int WXP_MAX = 64, WXP_MAXPTS = 16000;   // floats are lat,lon pairs
struct WxPolySet {
  WxPolyRef ref[WXP_MAX];
  uint32_t  id[WXP_MAX];
  int       n = 0, used = 0;
  float*    pts = nullptr;
};
static WxPolySet* s_polys = nullptr;

WxPolySet* wxPolyNew() {
  WxPolySet* s = (WxPolySet*)wxAlloc(sizeof(WxPolySet));
  if (!s) return nullptr;
  s->n = 0; s->used = 0;
  s->pts = (float*)wxAlloc(sizeof(float) * 2 * WXP_MAXPTS);
  if (!s->pts) { free(s); return nullptr; }
  return s;
}

bool wxPolyHas(const WxPolySet* s, uint32_t id) {
  for (int i = 0; s && i < s->n; i++) if (s->id[i] == id) return true;
  return false;
}

void wxPolyAdd(WxPolySet* s, uint8_t kind, uint32_t id, const float* pts, int n) {
  if (!s || n < 3 || s->n >= WXP_MAX || s->used + n > WXP_MAXPTS) return;
  memcpy(s->pts + 2 * s->used, pts, sizeof(float) * 2 * n);
  s->ref[s->n] = { kind, s->pts + 2 * s->used, n };
  s->id[s->n] = id;
  s->used += n; s->n++;
}

static void polyFree(WxPolySet* s) { if (s) { free(s->pts); free(s); } }

void wxPolySwap(WxPolySet* s) {
  wxLock();
  WxPolySet* old = s_polys;
  s_polys = s;
  wxUnlock();
  polyFree(old);
}

int wxPolysLock(const WxPolyRef** out) {
  wxLock();
  if (!s_polys) { *out = nullptr; return 0; }
  *out = s_polys->ref;
  return s_polys->n;
}
void wxPolysUnlock() { wxUnlock(); }

// Demo alert line: matches the demo areas (severe t-storm warning box to the northwest,
// tornado watch around home) plus a winter advisory for the snow band.
void wxSimAlerts() {
  static const char* ev[] = { "Severe Thunderstorm Warning", "Tornado Watch", "Winter Weather Advisory" };
  static const int hrs[] = { 1, 5, 9 };
  time_t t = time(nullptr);
  int n = 0;
  for (int i = 0; i < 3; i++) {
    WxAlert& a = g_wx.al[n++];
    strlcpy(a.event, ev[i], sizeof a.event);
    a.ends = t > 1700000000 ? (int64_t)t + hrs[i] * 3600 : 0;
    a.evHash = wxHash(a.event);
  }
  g_wx.nAl = n; g_wx.alVer++; g_wx.alNew = true;
}

// Demo: a storm-based warning box to the northwest and a county-style watch area
// around home, scaled to the range so both are in view.
void wxPolySimDemo() {
  WxPolySet* s = wxPolyNew();
  if (!s) return;
  float lat = g_set.lat, lon = g_set.lon, k = g_set.rangeNm / 60.0f, c = cosf(lat * DEG_TO_RAD);
  auto P = [&](float n, float e, float* o) { o[0] = lat + n * k; o[1] = lon + e * k / c; };
  float w[5 * 2]; const float wn[5][2] = { { 0.55f, -0.70f }, { 0.78f, -0.38f }, { 0.48f, -0.12f }, { 0.25f, -0.46f }, { 0.55f, -0.70f } };
  for (int i = 0; i < 5; i++) P(wn[i][0], wn[i][1], w + 2 * i);
  wxPolyAdd(s, WXP_SVR_W, 1, w, 5);
  const float zn[9][2] = { { 0.30f, -0.32f }, { 0.34f, 0.05f }, { 0.28f, 0.36f }, { -0.06f, 0.42f }, { -0.36f, 0.30f },
                           { -0.40f, -0.04f }, { -0.30f, -0.38f }, { 0.02f, -0.44f }, { 0.30f, -0.32f } };
  float z[9 * 2];
  for (int i = 0; i < 9; i++) P(zn[i][0], zn[i][1], z + 2 * i);
  wxPolyAdd(s, WXP_TOR_A, 2, z, 9);
  wxPolySwap(s);
}

// ---------- demo data ----------
// A squall line with a hail core, a snow band and a mixed zone, scaled to the
// display range so there is always something to see.
static float vnoise(float x, float y) {
  auto h = [](int i, int j) { uint32_t n = (uint32_t)(i * 374761393 + j * 668265263); n = (n ^ (n >> 13)) * 1274126177u; return (float)((n ^ (n >> 16)) & 0xFFFF) / 65535.0f; };
  int i = (int)floorf(x), j = (int)floorf(y);
  float fx = x - i, fy = y - j;
  fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
  float a = h(i, j), b = h(i + 1, j), c = h(i, j + 1), d = h(i + 1, j + 1);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

void wxSynthDemo() {
  if (!g_wx.img.cls) g_wx.img.cls = (uint8_t*)wxAlloc(WX_IMG_PX * WX_IMG_PX);
  if (!g_wx.img.cls) return;
  float rq = g_set.rangeNm * 1.1f;
  float cosLat = cosf(g_set.lat * DEG_TO_RAD);
  WxImage& im = g_wx.img;
  im.latS = g_set.lat - rq / 60; im.latN = g_set.lat + rq / 60;
  im.lonW = g_set.lon - rq / (60 * cosLat); im.lonE = g_set.lon + rq / (60 * cosLat);
  im.rangeNm = g_set.rangeNm; im.homeLat = g_set.lat; im.homeLon = g_set.lon;
  int px = 0;
  for (int v = 0; v < WX_IMG_PX; v++) for (int u = 0; u < WX_IMG_PX; u++) {
    float e = (u + 0.5f) / WX_IMG_PX * 2 - 1, nn = 1 - (v + 0.5f) / WX_IMG_PX * 2;   // -1..1 of rq, east / north
    float nz = vnoise(u * 0.05f, v * 0.05f) * 0.6f + vnoise(u * 0.13f, v * 0.13f) * 0.4f;
    uint8_t c = WX_NONE;
    // squall line from SW to NE, west of the field
    float d = (e * 0.80f - nn * 0.60f) + 0.38f;             // distance from the line
    float along = e * 0.60f + nn * 0.80f;
    float cells = 0.35f + 0.9f * vnoise(along * 9.0f, 3.0f);           // storm cells along the line
    float line = expf(-d * d / 0.012f) * (fabsf(along) < 0.75f ? 1.0f : 0.0f) * cells * (0.6f + 0.6f * nz);
    float core = expf(-d * d / 0.002f) * cells;
    if (core > 0.95f && line > 0.75f) c = (nz > 0.6f && along > 0.05f && along < 0.30f) ? WX_HAIL : WX_RA_H;
    else if (line > 0.62f) c = WX_RA_M;
    else if (line > 0.22f) c = WX_RA_L;
    // snow band to the north, mixed edge on its south side
    float sb = expf(-powf((nn - 0.62f) / 0.20f, 2)) * (0.5f + 0.8f * nz) * (e > -0.2f ? 1.0f : 0.0f);
    if (c == WX_NONE) {
      if (sb > 0.95f) c = WX_SN_H; else if (sb > 0.65f) c = WX_SN_M; else if (sb > 0.38f) c = WX_SN_L;
      if (c != WX_NONE && nn < 0.50f) c = (c == WX_SN_L) ? WX_MX_L : WX_MX_M;
    }
    // a patch of freezing rain to the east
    float fz = expf(-((e - 0.55f) * (e - 0.55f) + (nn + 0.15f) * (nn + 0.15f)) / 0.012f) * (0.6f + 0.6f * nz);
    if (c == WX_NONE && fz > 0.45f) c = fz > 0.8f ? WX_FZ_H : WX_FZ_L;
    im.cls[v * WX_IMG_PX + u] = c;
    px += c != WX_NONE;
  }
  im.okMs = g_frameMs ? g_frameMs : 1;
  im.ver++;
  g_wx.precipPx = px;
  g_wx.radarErr = 0;
}

#endif
