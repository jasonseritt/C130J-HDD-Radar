// Weather fetch task (3.5" desktop build): radar image every 6 min, NWS alerts
// every 3 min. Runs on core 0 next to the ADS-B task; drawing is in wx_render.cpp.
#include "wx_internal.h"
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

// ---------- alerts ----------
static uint32_t s_seen[16];                // event kinds present last time
static int      s_nSeen = -1;              // -1: nothing fetched yet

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
  for (const char* k : { "event", "ends", "expires", "status", "messageType" }) fp[k] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, (const char*)buf.data(), buf.size(), DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("[wx] alerts JSON error: %s\n", err.c_str());
    wxLock(); g_wx.alErr = -200; wxUnlock();
    return false;
  }

  WxAlert list[WX_MAX_ALERTS]; int n = 0;
  for (JsonObject f : doc["features"].as<JsonArray>()) {
    JsonObject p = f["properties"];
    const char* ev = p["event"] | "";
    if (!ev[0] || strcmp(p["status"] | "Actual", "Actual") != 0) continue;
    if (!strcmp(p["messageType"] | "", "Cancel") || strstr(ev, "Test")) continue;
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
  // most serious first: warnings, watches, advisories, the rest
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && wxAlertRank(list[j].event) < wxAlertRank(list[j - 1].event); j--) std::swap(list[j], list[j - 1]);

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
  Serial.printf("[wx] alerts ok, %d active%s\n", n, isNew ? " (new)" : "");
  return true;
}

// ---------- task ----------
static void wxTask(void*) {
  vTaskDelay(pdMS_TO_TICKS(4000 + esp_random() % 6000));   // let ADS-B go first, stagger units
  uint32_t nextWx = 0, nextAl = 0;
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
    WxAlert& a = g_wx.al[0];
    strlcpy(a.event, "Winter Storm Warning", sizeof a.event);
    time_t t = time(nullptr);
    a.ends = t > 1700000000 ? (int64_t)t + 9 * 3600 : 0;
    a.evHash = wxHash(a.event);
    g_wx.nAl = 1; g_wx.alVer++; g_wx.alNew = true;
    return;
  }
  // tinfl's state (~11 KB) sits on this task's stack during PNG decode
  xTaskCreatePinnedToCore(wxTask, "wx", 24576, nullptr, 1, &s_task, 0);
}

void wxRequestRefresh() {
  if (g_wx.sim) { wxLock(); g_wx.wantRadar = true; wxUnlock(); return; }
  wxLock(); g_wx.wantRadar = true; wxUnlock();
  if (s_task) xTaskNotifyGive(s_task);
}

#endif
