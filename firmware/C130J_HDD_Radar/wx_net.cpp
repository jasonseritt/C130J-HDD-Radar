// Weather fetch task (3.5" desktop build): radar image every 6 min, NWS alerts for
// home every minute, warning areas (polygons / county outlines) every 2 min. Runs on core 0 next to the ADS-B task; drawing is in wx_render.cpp.
#include "wx_internal.h"
#if SND_FEATURES
#include "snd.h"
#endif
#if WX_FEATURES && !defined(WX_SIM)
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include "png_mini.h"

static TaskHandle_t s_task = nullptr;

// Response body collected in PSRAM (handles chunked replies via HTTPClient).
class PsBuf : public Stream {
 public:
  explicit PsBuf(size_t cap) : cap_(cap) {}
  ~PsBuf() { free(p_); }
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* b, size_t n) override {
    if (len_ + n > cap_) { over_ = true; return 0; }
    if (len_ + n > alloc_) {
      size_t na = alloc_ ? alloc_ * 2 : 16384;
      while (na < len_ + n) na *= 2;
      if (na > cap_) na = cap_;
      uint8_t* q = (uint8_t*)heap_caps_realloc(p_, na, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!q) { over_ = true; return 0; }
      p_ = q; alloc_ = na;
    }
    memcpy(p_ + len_, b, n); len_ += n;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
  const uint8_t* data() const { return p_; }
  size_t size() const { return len_; }
  bool overflow() const { return over_; }
 private:
  uint8_t* p_ = nullptr;
  size_t len_ = 0, alloc_ = 0, cap_;
  bool over_ = false;
};

// GET url into buf. Returns HTTP status, negative on a client error.
static int httpGet(const String& url, const char* accept, PsBuf& buf) {
  WiFiClientSecure sc;
  HTTPClient http;
  sc.setInsecure();                       // public data; same as the ADS-B feed
  http.setReuse(false);
  http.setConnectTimeout(8000);
  http.setTimeout(12000);
  http.setUserAgent(NWS_USER_AGENT);      // NWS asks for an identifying User-Agent
  if (!http.begin(sc, url)) return -100;
  http.addHeader("Accept", accept);
  http.addHeader("Accept-Encoding", "identity");
  int code = http.GET();
  if (code == 200) {
    int n = http.writeToStream(&buf);
    if (n < 0) code = n;
    else if (buf.overflow()) code = -300;
  }
  http.end();
  return code;
}

// ---------- radar ----------
static bool fetchRadar() {
  float lat = g_set.lat, lon = g_set.lon;
  int rng = g_set.rangeNm;
  float rq = rng * 1.1f;
  float cosLat = cosf(lat * DEG_TO_RAD);
  float latS = lat - rq / 60, latN = lat + rq / 60;
  float lonW = lon - rq / (60 * cosLat), lonE = lon + rq / (60 * cosLat);
  char q[160];
  snprintf(q, sizeof q, "&bbox=%.4f,%.4f,%.4f,%.4f&width=%d&height=%d",
           latS, lonW, latN, lonE, WX_IMG_PX, WX_IMG_PX);          // WMS 1.3.0 EPSG:4326 is lat,lon
  if (!g_wx.back) g_wx.back = (uint8_t*)wxAlloc(WX_IMG_PX * WX_IMG_PX);   // never decode into nothing
  if (!g_wx.back) { wxLock(); g_wx.radarErr = -500; wxUnlock(); return false; }
  PsBuf buf(512 * 1024);
  int code = httpGet(String(WX_RADAR_URL) + q, "image/png", buf);
  if (code != 200) {
    Serial.printf("[wx] radar HTTP %d\n", code);
    wxLock(); g_wx.radarErr = code; wxUnlock();
    return false;
  }
  int rc = pngDecodeClasses(buf.data(), buf.size(), WX_IMG_PX, WX_IMG_PX, g_wx.back, wxClassify);
  if (rc != 0) {
    Serial.printf("[wx] radar image error %d (%u bytes)\n", rc, (unsigned)buf.size());
    wxLock(); g_wx.radarErr = -400 + rc; wxUnlock();
    return false;
  }
  int px = 0;
  for (int i = 0; i < WX_IMG_PX * WX_IMG_PX; i++) px += g_wx.back[i] != WX_NONE;

  wxLock();
  uint8_t* old = g_wx.img.cls;
  g_wx.img.cls = g_wx.back; g_wx.back = old;
  g_wx.img.latS = latS; g_wx.img.latN = latN; g_wx.img.lonW = lonW; g_wx.img.lonE = lonE;
  g_wx.img.rangeNm = rng; g_wx.img.homeLat = lat; g_wx.img.homeLon = lon;
  g_wx.img.okMs = millis(); g_wx.img.ver++;
  g_wx.radarErr = 0; g_wx.precipPx = px;
  wxUnlock();
  Serial.printf("[wx] radar ok, %u bytes, %d px precip\n", (unsigned)buf.size(), px);
  return true;
}

// ---------- warning areas (declarations) ----------
static const int WXZ_MAXREF = 48;
struct ZoneRef { char url[72]; uint8_t kind; uint32_t id; };
static ZoneRef  s_zones[WXZ_MAXREF];       // zones of county-based alerts covering home
static int      s_nZones = 0;
static uint32_t s_zoneSig = 0;
static bool     s_polyDue = true;

// ---------- alerts ----------
static uint32_t s_seen[16];                // event kinds present last time
static int      s_nSeen = -1;              // -1: nothing fetched yet
#if SND_FEATURES
static uint32_t s_heard[32];               // alert message IDs already announced (ring)
static int      s_nHeard = 0, s_heardPos = 0;
static bool     s_firstAlerts = true;      // alerts active at power-up are marked heard, silently
static bool heard(uint32_t h) { for (int i = 0; i < s_nHeard; i++) if (s_heard[i] == h) return true; return false; }
static void markHeard(uint32_t h) {
  if (heard(h)) return;
  s_heard[s_heardPos] = h; s_heardPos = (s_heardPos + 1) % 32;
  if (s_nHeard < 32) s_nHeard++;
}
#endif

static bool fetchAlerts() {
  char url[120];
  snprintf(url, sizeof url, ALERT_URL, g_set.lat, g_set.lon);
  PsBuf buf(600 * 1024);
  int code = httpGet(url, "application/geo+json", buf);
  if (code != 200) {
    Serial.printf("[wx] alerts HTTP %d\n", code);
    wxLock(); g_wx.alErr = code; wxUnlock();
    return false;
  }
  JsonDocument filter;
  JsonObject fp = filter["features"][0]["properties"].to<JsonObject>();
  for (const char* k : { "event", "ends", "expires", "status", "messageType", "affectedZones" }) fp[k] = true;
  filter["features"][0]["id"] = true;
  filter["features"][0]["geometry"]["type"] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, (const char*)buf.data(), buf.size(), DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("[wx] alerts JSON error: %s\n", err.c_str());
    wxLock(); g_wx.alErr = -200; wxUnlock();
    return false;
  }

  WxAlert list[WX_MAX_ALERTS]; int n = 0;
  int newSound = -1;                       // -1 none, SND_DING, SND_KLAXON
  static ZoneRef zones[WXZ_MAXREF]; int nz = 0;   // static: off the task stack (wx task only)
  for (JsonObject f : doc["features"].as<JsonArray>()) {
    JsonObject p = f["properties"];
    const char* ev = p["event"] | "";
    if (!ev[0] || strcmp(p["status"] | "Actual", "Actual") != 0) continue;
    if (!strcmp(p["messageType"] | "", "Cancel") || strstr(ev, "Test")) continue;
#if SND_FEATURES
    // Sound once per alert, when it's first issued (not for updates or continuations).
    uint32_t idh = wxHash(f["id"] | ev);
    if (!heard(idh)) {
      int k = wxAreaKind(ev);                // only the types drawn on the radar make noise
      if (!s_firstAlerts && !strcmp(p["messageType"] | "", "Alert") && k >= 0 && wxKindEnabled(k)) {
        int s = wxKindIsWatch(k) ? SND_DING : SND_KLAXON;
        if (s > newSound) newSound = s;
      }
      markHeard(idh);
    }
#endif
    // County/zone-based watches and warnings (no polygon of their own): draw their zones.
    int akind = wxAreaKind(ev);
    if (akind >= 0 && f["geometry"].isNull()) {
      for (const char* z : p["affectedZones"].as<JsonArray>()) {
        if (nz >= WXZ_MAXREF || !z) break;
        ZoneRef& r = zones[nz++];
        strlcpy(r.url, z, sizeof r.url);
        r.kind = akind;
        r.id = wxHash(z) ^ wxHash(f["id"] | ev);
      }
    }
    int64_t ends = wxParseIso(p["ends"] | "");
    if (!ends) ends = wxParseIso(p["expires"] | "");
    uint32_t h = wxHash(ev);
    int dup = -1;
    for (int i = 0; i < n; i++) if (list[i].evHash == h) dup = i;     // one line per kind of alert
    if (dup >= 0) { if (ends > list[dup].ends) list[dup].ends = ends; continue; }
    if (n >= WX_MAX_ALERTS) continue;
    WxAlert& a = list[n++];
    strlcpy(a.event, ev, sizeof a.event);
    a.ends = ends; a.evHash = h;
  }
  // most serious first (wxAlertPriority): tornado warning down to statements
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && wxAlertPriority(list[j].event) < wxAlertPriority(list[j - 1].event); j--) std::swap(list[j], list[j - 1]);

  bool isNew = false;
  for (int i = 0; i < n; i++) {
    bool seen = false;
    for (int k = 0; k < s_nSeen; k++) if (s_seen[k] == list[i].evHash) seen = true;
    if (!seen) isNew = true;
  }
  s_nSeen = 0;
  for (int i = 0; i < n && i < 16; i++) s_seen[s_nSeen++] = list[i].evHash;

  wxLock();
  bool changed = n != g_wx.nAl;
  for (int i = 0; i < n && !changed; i++) changed = list[i].evHash != g_wx.al[i].evHash || list[i].ends != g_wx.al[i].ends;
  memcpy(g_wx.al, list, sizeof(WxAlert) * n);
  g_wx.nAl = n;
  if (changed) g_wx.alVer++;
  if (isNew) g_wx.alNew = true;
  g_wx.alOkMs = millis(); g_wx.alErr = 0;
  wxUnlock();
  {                                                          // zone list changed: redraw areas soon
    uint32_t sig = nz;
    for (int i = 0; i < nz; i++) sig = sig * 31 + zones[i].id;
    if (sig != s_zoneSig) { memcpy(s_zones, zones, sizeof(ZoneRef) * nz); s_nZones = nz; s_zoneSig = sig; s_polyDue = true; }
  }
#if SND_FEATURES
  s_firstAlerts = false;
  if (newSound >= 0) sndPlay((SndId)newSound);
#endif
  Serial.printf("[wx] alerts ok, %d active%s\n", n, isNew ? " (new)" : "");
  return true;
}

// ---------- warning areas ----------
// Storm-based warnings (tornado, severe thunderstorm, flash flood...) carry their own
// polygon: every active one in the states within reach of home is drawn. County-based
// watches and warnings list zones instead: for the ones covering home, each zone's
// outline is downloaded once and cached. Outlines are thinned to ~200 m between points.

// ArduinoJson in PSRAM: zone outlines can be large.
struct PsAlloc : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsAlloc s_psAlloc;

struct StateBox { char code[3]; float latS, latN, lonW, lonE; };
static const StateBox STATES[] = {   // bounding boxes from public state outlines
  {"AL",30.25f,35.00f,-88.47f,-84.89f},{"AR",33.00f,36.50f,-94.62f,-89.73f},{"AZ",31.33f,37.01f,-114.82f,-109.04f},
  {"CA",32.54f,42.01f,-124.41f,-114.14f},{"CO",36.99f,41.00f,-109.06f,-102.04f},{"CT",40.99f,42.05f,-73.73f,-71.80f},
  {"DC",38.79f,38.99f,-77.12f,-76.91f},{"DE",38.45f,39.83f,-75.79f,-75.05f},{"FL",24.50f,31.00f,-87.63f,-80.03f},
  {"GA",30.36f,35.00f,-85.61f,-80.89f},{"IA",40.38f,43.50f,-96.63f,-90.14f},{"ID",42.00f,49.00f,-117.24f,-111.05f},
  {"IL",36.98f,42.51f,-91.51f,-87.50f},{"IN",37.79f,41.76f,-88.06f,-84.80f},{"KS",36.99f,40.00f,-102.05f,-94.61f},
  {"KY",36.50f,39.10f,-89.42f,-81.97f},{"LA",29.01f,33.02f,-94.04f,-89.00f},{"MA",41.50f,42.89f,-73.51f,-69.94f},
  {"MD",37.91f,39.72f,-79.49f,-75.05f},{"ME",43.06f,47.46f,-71.08f,-66.98f},{"MI",41.69f,48.17f,-90.42f,-82.41f},
  {"MN",43.50f,49.38f,-97.23f,-89.62f},{"MO",36.00f,40.62f,-95.77f,-89.13f},{"MS",30.18f,35.00f,-91.64f,-88.10f},
  {"MT",44.39f,49.00f,-116.05f,-104.04f},{"NC",33.85f,36.59f,-84.32f,-75.72f},{"ND",45.93f,49.00f,-104.05f,-96.56f},
  {"NE",40.00f,43.00f,-104.05f,-95.31f},{"NH",42.70f,45.30f,-72.54f,-70.70f},{"NJ",38.99f,41.36f,-75.56f,-73.90f},
  {"NM",31.33f,37.00f,-109.05f,-103.00f},{"NV",35.00f,42.00f,-120.00f,-114.04f},{"NY",40.54f,45.02f,-79.76f,-72.10f},
  {"OH",38.42f,41.98f,-84.82f,-80.52f},{"OK",33.64f,37.00f,-103.00f,-94.43f},{"OR",41.99f,46.26f,-124.55f,-116.46f},
  {"PA",39.72f,42.27f,-80.52f,-74.70f},{"RI",41.32f,42.02f,-71.86f,-71.12f},{"SC",32.03f,35.20f,-83.34f,-78.54f},
  {"SD",42.49f,45.94f,-104.06f,-96.43f},{"TN",34.98f,36.68f,-90.31f,-81.68f},{"TX",25.84f,36.50f,-106.64f,-93.51f},
  {"UT",37.00f,42.00f,-114.05f,-109.04f},{"VA",36.54f,39.46f,-83.67f,-75.24f},{"VT",42.73f,45.01f,-73.44f,-71.49f},
  {"WA",45.55f,49.00f,-124.71f,-116.92f},{"WI",42.49f,46.96f,-92.89f,-87.03f},{"WV",37.20f,40.64f,-82.62f,-77.72f},
  {"WY",41.00f,45.00f,-111.05f,-104.05f},{"AK",51.0f,71.5f,-180.0f,-129.9f},{"HI",18.9f,22.3f,-160.3f,-154.8f},
  {"PR",17.9f,18.6f,-67.3f,-65.6f},
};

static float* s_tmp = nullptr;                 // outline scratch, lat/lon pairs
static const int TMP_PTS = 6000;

// One GeoJSON ring ([[lon,lat],...]) thinned into s_tmp at *n; NaN separates rings.
static void ringToTmp(JsonArray ring, int& n) {
  if (n > 0 && n < TMP_PTS) { s_tmp[2 * n] = NAN; s_tmp[2 * n + 1] = NAN; n++; }
  float lastLat = 999, lastLon = 999;
  int start = n, cnt = ring.size(), i = 0;
  for (JsonArray p : ring) {
    if (n >= TMP_PTS) return;
    float lon = p[0] | 0.0f, lat = p[1] | 0.0f;
    bool last = ++i == cnt;
    if (!last && fabsf(lat - lastLat) < 0.002f && fabsf(lon - lastLon) < 0.0025f) continue;
    s_tmp[2 * n] = lat; s_tmp[2 * n + 1] = lon; n++;
    lastLat = lat; lastLon = lon;
  }
  if (n - start < 3) n = start > 0 ? start - 1 : 0;   // too small to draw
}

// Outer rings of a Polygon / MultiPolygon into s_tmp. Returns the point count.
static int geomToTmp(JsonObject g) {
  int n = 0;
  const char* type = g["type"] | "";
  JsonArray c = g["coordinates"];
  if (!strcmp(type, "Polygon")) ringToTmp(c[0], n);
  else if (!strcmp(type, "MultiPolygon")) for (JsonArray poly : c) ringToTmp(poly[0], n);
  return n;
}

static bool nearHome(const float* pts, int n) {
  float c = cosf(g_set.lat * DEG_TO_RAD);
  for (int i = 0; i < n; i++) {
    if (pts[2 * i] != pts[2 * i]) continue;
    float dN = (pts[2 * i] - g_set.lat) * 60, dE = (pts[2 * i + 1] - g_set.lon) * 60 * c;
    if (dN * dN + dE * dE < (RWY_RADIUS_NM + 30.0f) * (RWY_RADIUS_NM + 30.0f)) return true;
  }
  return false;
}

// Zone outline cache (zones don't change).
static const int WXZ_CACHE = 64;
struct ZoneOutline { uint32_t h; float* pts; int n; };
static ZoneOutline s_zc[WXZ_CACHE];
static int s_zcNext = 0;

static const ZoneOutline* zoneOutline(const char* url) {
  uint32_t h = wxHash(url);
  for (auto& z : s_zc) if (z.pts && z.h == h) return &z;
  PsBuf buf(1536 * 1024);
  int code = httpGet(url, "application/geo+json", buf);
  if (code != 200) { Serial.printf("[wx] zone %s HTTP %d\n", url, code); return nullptr; }
  JsonDocument filter; filter["geometry"] = true;
  JsonDocument doc(&s_psAlloc);
  if (deserializeJson(doc, (const char*)buf.data(), buf.size(), DeserializationOption::Filter(filter))) return nullptr;
  int n = geomToTmp(doc["geometry"]);
  if (n < 3) return nullptr;
  ZoneOutline& z = s_zc[s_zcNext]; s_zcNext = (s_zcNext + 1) % WXZ_CACHE;
  free(z.pts);
  z.pts = (float*)wxAlloc(sizeof(float) * 2 * n);
  if (!z.pts) return nullptr;
  memcpy(z.pts, s_tmp, sizeof(float) * 2 * n); z.n = n; z.h = h;
  return &z;
}

static bool fetchPolys() {
  if (!s_tmp) s_tmp = (float*)wxAlloc(sizeof(float) * 2 * TMP_PTS);
  WxPolySet* set = wxPolyNew();
  if (!s_tmp || !set) return false;
  bool ok = true;
  int nStorm = 0, nZone = 0;

  // 1. storm-based polygons, state by state
  float c = cosf(g_set.lat * DEG_TO_RAD), r = (RWY_RADIUS_NM + 10.0f) / 60.0f;
  for (const StateBox& st : STATES) {
    if (g_set.lat + r < st.latS || g_set.lat - r > st.latN || g_set.lon + r / c < st.lonW || g_set.lon - r / c > st.lonE) continue;
    char url[140];
    snprintf(url, sizeof url, "https://api.weather.gov/alerts/active?area=%s&severity=Extreme,Severe", st.code);
    PsBuf buf(2560 * 1024);
    int code = httpGet(url, "application/geo+json", buf);
    if (code != 200) { Serial.printf("[wx] areas %s HTTP %d\n", st.code, code); ok = false; continue; }
    JsonDocument filter;
    filter["features"][0]["id"] = true;
    filter["features"][0]["geometry"] = true;
    filter["features"][0]["properties"]["event"] = true;
    filter["features"][0]["properties"]["messageType"] = true;
    JsonDocument doc(&s_psAlloc);
    if (deserializeJson(doc, (const char*)buf.data(), buf.size(), DeserializationOption::Filter(filter))) { ok = false; continue; }
    for (JsonObject f : doc["features"].as<JsonArray>()) {
      if (f["geometry"].isNull()) continue;
      const char* ev = f["properties"]["event"] | "";
      int akind = wxAreaKind(ev);
      if (akind < 0 || !strcmp(f["properties"]["messageType"] | "", "Cancel")) continue;
      uint32_t id = wxHash(f["id"] | ev);
      if (wxPolyHas(set, id)) continue;                      // listed under two states
      int n = geomToTmp(f["geometry"]);
      if (n >= 3 && nearHome(s_tmp, n)) { wxPolyAdd(set, akind, id, s_tmp, n); nStorm++; }
    }
  }

  // 2. county / zone outlines of the watches and warnings covering home
  static ZoneRef zones[WXZ_MAXREF]; int nz;       // static: off the task stack (wx task only)
  wxLock(); nz = s_nZones; memcpy(zones, s_zones, sizeof(ZoneRef) * nz); wxUnlock();
  for (int i = 0; i < nz; i++) {
    if (wxPolyHas(set, zones[i].id)) continue;
    const ZoneOutline* z = zoneOutline(zones[i].url);
    if (!z) { ok = false; continue; }
    wxPolyAdd(set, zones[i].kind, zones[i].id, z->pts, z->n); nZone++;
  }

  wxPolySwap(set);
  Serial.printf("[wx] warning areas: %d storm polygons, %d zone outlines\n", nStorm, nZone);
  return ok;
}

// ---------- task ----------
static void wxTask(void*) {
  vTaskDelay(pdMS_TO_TICKS(4000 + esp_random() % 6000));   // let ADS-B go first, stagger units
  uint32_t nextWx = 0, nextAl = 0, nextPoly = 0;
  bool wxDue = true, alDue = true;
  for (;;) {
    uint32_t now = millis();
    if ((int32_t)(now - nextWx) >= 0) wxDue = true;
    if ((int32_t)(now - nextAl) >= 0) alDue = true;
    wxLock(); bool want = g_wx.wantRadar; g_wx.wantRadar = false; wxUnlock();
    if (want) wxDue = true;

    if (WiFi.status() == WL_CONNECTED) {
      if (g_set.wx && wxDue) {
        bool ok = fetchRadar();
        nextWx = millis() + (ok ? WX_INTERVAL_MS : 60000) + esp_random() % 10000;
        wxDue = false;
      }
      if (g_set.alerts && alDue) {
        bool ok = fetchAlerts();
        nextAl = millis() + (ok ? ALERT_INTERVAL_MS : 60000) + esp_random() % 10000;
        alDue = false;
      }
      if (g_set.alerts && (s_polyDue || (int32_t)(millis() - nextPoly) >= 0)) {
        bool ok = fetchPolys();
        nextPoly = millis() + (ok ? POLY_INTERVAL_MS : 60000) + esp_random() % 10000;
        s_polyDue = false;
      }
    }
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
  }
}

void wxStart() {
  wxLock(); wxUnlock();                                      // creates the mutex
  // Two image buffers: the one being drawn and the one the next download decodes
  // into; they swap after every download. (1.2.0 only allocated one: crash on the 2nd.)
  g_wx.back = (uint8_t*)wxAlloc(WX_IMG_PX * WX_IMG_PX);
  if (!g_wx.img.cls) g_wx.img.cls = (uint8_t*)wxAlloc(WX_IMG_PX * WX_IMG_PX);
  if (g_demo) {
    g_wx.sim = true;
    wxSynthDemo();
    wxSimAlerts();
    wxPolySimDemo();
    return;
  }
  // tinfl's state (~11 KB) sits on this task's stack during PNG decode
  xTaskCreatePinnedToCore(wxTask, "wx", 32768, nullptr, 1, &s_task, 0);   // HTTPS + JSON need room
}

void wxRequestRefresh() {
  if (g_wx.sim) { wxLock(); g_wx.wantRadar = true; wxUnlock(); return; }
  wxLock(); g_wx.wantRadar = true; wxUnlock();
  if (s_task) xTaskNotifyGive(s_task);
}

#endif
