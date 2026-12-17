// Background ADS-B fetcher. Runs on core 0 so the display never stalls
// while waiting on HTTPS / JSON parsing.
#include "adsb.h"
#include "demo.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

static TrafficSnapshot   s_shared;          // guarded by s_mtx
static TrafficSnapshot   s_work;            // fetch task only
static Track             s_prev[MAX_TRACKS];
static SemaphoreHandle_t s_mtx = nullptr;
static int16_t           s_err = 0;      // why the last fetch failed

static float distNm(float lat, float lon) {
  float dN = (lat - g_set.lat) * 60.0f;
  float dE = (lon - g_set.lon) * 60.0f * cosf(g_set.lat * DEG_TO_RAD);
  return sqrtf(dN * dN + dE * dE);
}

static String buildUrl(int radNm) {
  String u = g_set.feed;
  u.replace("%LAT%", String(g_set.lat, 4));
  u.replace("%LON%", String(g_set.lon, 4));
  u.replace("%RAD%", String(radNm));
  return u;
}

static void copyTrim(char* dst, size_t n, const char* src) {
  if (!src) { dst[0] = 0; return; }
  while (*src == ' ') src++;
  strlcpy(dst, src, n);
  int l = strlen(dst);
  while (l > 0 && dst[l - 1] == ' ') dst[--l] = 0;
}

// HTTP/1.1 servers may send the body "chunked" (size line, data, repeat).
// This unwraps it on the fly so ArduinoJson can still stream-parse the reply
// without buffering it all in RAM.
class ChunkedStream : public Stream {
 public:
  explicit ChunkedStream(Stream& s) : in_(s) {}
  int available() override { return (left_ > 0 || nextChunk()) ? 1 : 0; }
  int read() override {
    if (left_ == 0 && !nextChunk()) return -1;
    int c = rawRead();
    if (c >= 0) left_--;
    return c;
  }
  int peek() override { return -1; }
  size_t write(uint8_t) override { return 0; }
 private:
  Stream& in_;
  long left_ = 0;
  bool started_ = false, done_ = false;
  int rawRead() {
    uint32_t t = millis();
    while (!in_.available()) { if (millis() - t > 5000) return -1; delay(1); }
    return in_.read();
  }
  bool nextChunk() {
    if (done_) return false;
    if (started_) { rawRead(); rawRead(); }            // CRLF after previous chunk
    started_ = true;
    char line[20]; int n = 0;
    for (;;) {
      int c = rawRead();
      if (c < 0) { done_ = true; return false; }
      if (c == '\n') break;
      if (c != '\r' && n < (int)sizeof(line) - 1) line[n++] = (char)c;
    }
    line[n] = 0;
    left_ = strtol(line, nullptr, 16);                 // ignores ";ext" after the size
    if (left_ <= 0) { done_ = true; return false; }
    return true;
  }
};

static bool fetchOnce() {
  int rad = (int)ceilf(g_set.rangeNm * 1.5f);
  rad = constrain(rad, 5, 250);
  String url = buildUrl(rad);

  WiFiClientSecure sc;
  WiFiClient       pc;
  HTTPClient       http;
  http.useHTTP10(false);                // adsb.lol answers HTTP/1.0 with "426 Upgrade Required"
  http.setReuse(false);                 // Connection: close
  http.setConnectTimeout(8000);
  http.setTimeout(10000);
  http.setUserAgent("C130J-HDD-Radar/1.0 (ESP32)");

  bool began;
  if (url.startsWith("https")) { sc.setInsecure(); began = http.begin(sc, url); }
  else                         { began = http.begin(pc, url); }
  if (!began) { Serial.println("[adsb] begin failed (bad URL?)"); s_err = -100; return false; }
  http.addHeader("Accept-Encoding", "identity");      // no gzip
  http.addHeader("Accept", "application/json");
  const char* hdrs[] = { "Transfer-Encoding" };
  http.collectHeaders(hdrs, 1);

  uint32_t heapFree = ESP.getFreeHeap(), heapBlock = ESP.getMaxAllocHeap();
  int code = http.GET();
  if (code != 200) {
    char tlsErr[100] = "";
    if (url.startsWith("https")) sc.lastError(tlsErr, sizeof(tlsErr));
    Serial.printf("[adsb] HTTP %d %s (%s)\n", code, http.errorToString(code).c_str(), url.c_str());
    Serial.printf("[adsb]   heap before request %u, largest block %u, TLS: %s\n",
                  heapFree, heapBlock, tlsErr[0] ? tlsErr : "-");
    http.end();
    s_err = code;
    return false;
  }

  // Only keep the fields we use - keeps RAM use small even for busy airspace.
  JsonDocument filter;
  const char* keys[] = {"hex", "flight", "t", "lat", "lon", "alt_baro",
                        "gs", "track", "baro_rate", "squawk", "seen_pos"};
  for (const char* k : keys) {
    filter["ac"][0][k]       = true;    // adsb.lol / airplanes.live
    filter["aircraft"][0][k] = true;    // local readsb / tar1090 aircraft.json
  }

  JsonDocument doc;
  bool chunked = http.header("Transfer-Encoding").equalsIgnoreCase("chunked");
  Stream& raw = http.getStream();
  ChunkedStream unchunked(raw);
  DeserializationError err = chunked
      ? deserializeJson(doc, unchunked, DeserializationOption::Filter(filter))
      : deserializeJson(doc, raw,       DeserializationOption::Filter(filter));
  http.end();
  if (err) { Serial.printf("[adsb] JSON error: %s\n", err.c_str()); s_err = -200; return false; }

  JsonArray arr = doc["ac"].is<JsonArray>() ? doc["ac"].as<JsonArray>()
                                            : doc["aircraft"].as<JsonArray>();
  if (arr.isNull()) { Serial.println("[adsb] no aircraft array"); s_err = -201; return false; }

  // Previous set, for ghost-trail history
  uint8_t prevN;
  xSemaphoreTake(s_mtx, portMAX_DELAY);
  prevN = s_shared.n;
  memcpy(s_prev, s_shared.t, sizeof(Track) * prevN);
  xSemaphoreGive(s_mtx);

  float   maxD = g_set.rangeNm * 1.5f;
  uint8_t n = 0;
  for (JsonObject a : arr) {
    if (n >= MAX_TRACKS) break;
    if (!a["lat"].is<float>() || !a["lon"].is<float>()) continue;

    Track& t = s_work.t[n];
    memset(&t, 0, sizeof(Track));
    t.lat = a["lat"].as<float>();
    t.lon = a["lon"].as<float>();
    if (distNm(t.lat, t.lon) > maxD) continue;

    JsonVariant ab = a["alt_baro"];
    if (ab.is<const char*>()) {           // "ground"
      t.ground = true; t.hasAlt = true; t.alt = g_set.fieldElev;
    } else if (ab.is<float>()) {
      t.alt = ab.as<int32_t>(); t.hasAlt = true;
    }
    if (t.ground && !SHOW_GROUND) continue;

    copyTrim(t.hex,    sizeof(t.hex),    a["hex"]    | "");
    copyTrim(t.flight, sizeof(t.flight), a["flight"] | "");
    copyTrim(t.type,   sizeof(t.type),   a["t"]      | "");
    t.gs = a["gs"] | 0.0f;
    if (a["track"].is<float>()) { t.trk = a["track"].as<float>(); t.hasTrk = true; }
    t.vrate  = (int16_t)constrain((int)(a["baro_rate"] | 0), -32000, 32000);
    t.squawk = (uint16_t)atoi(a["squawk"] | "0");
    t.seen   = a["seen_pos"] | 0.0f;

    // carry history forward
    for (uint8_t i = 0; i < prevN; i++) {
      if (strcmp(s_prev[i].hex, t.hex) != 0) continue;
      Track& p = s_prev[i];
      t.histN = p.histN;
      memcpy(t.histLat, p.histLat, sizeof(t.histLat));
      memcpy(t.histLon, p.histLon, sizeof(t.histLon));
      bool moved = t.histN == 0 ||
                   fabsf(p.lat - t.histLat[0]) > 1e-4f || fabsf(p.lon - t.histLon[0]) > 1e-4f;
      if (moved) {
        for (int k = HIST_LEN - 1; k > 0; k--) { t.histLat[k] = t.histLat[k - 1]; t.histLon[k] = t.histLon[k - 1]; }
        t.histLat[0] = p.lat; t.histLon[0] = p.lon;
        if (t.histN < HIST_LEN) t.histN++;
      }
      break;
    }
    n++;
  }

  xSemaphoreTake(s_mtx, portMAX_DELAY);
  memcpy(s_shared.t, s_work.t, sizeof(Track) * n);
  s_shared.n        = n;
  s_shared.fetchMs  = millis();
  s_shared.lastOkMs = s_shared.fetchMs;
  s_shared.ok       = true;
  s_shared.lastErr  = 0;
  xSemaphoreGive(s_mtx);
  Serial.printf("[adsb] %u aircraft, heap %u\n", n, ESP.getFreeHeap());
  return true;
}

static void fetchTask(void*) {
  vTaskDelay(pdMS_TO_TICKS(500));
  int fails = 0;
  for (;;) {
    uint32_t wait = FETCH_INTERVAL_MS;
    if (WiFi.status() == WL_CONNECTED) {
      if (fetchOnce()) {
        fails = 0;
      } else {
        // Public feeds drop the odd connection. Retry soon, and only flag the
        // feed as failed (footer message) after several misses in a row.
        fails++;
        wait = 2000;
        if (fails >= 3) {
          xSemaphoreTake(s_mtx, portMAX_DELAY);
          s_shared.ok = false;
          s_shared.lastErr = s_err;
          xSemaphoreGive(s_mtx);
          wait = FETCH_INTERVAL_MS;
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(wait));
  }
}

void adsbStart() {
  s_mtx = xSemaphoreCreateMutex();
  memset(&s_shared, 0, sizeof(s_shared));
  s_shared.ok = true;
  if (g_demo) { demoStart(); return; }
  xTaskCreatePinnedToCore(fetchTask, "adsb", 16384, nullptr, 1, nullptr, 0);
}

void adsbSnapshot(TrafficSnapshot& out) {
  if (g_demo) { demoSnapshot(out); return; }
  xSemaphoreTake(s_mtx, portMAX_DELAY);
  out.n        = s_shared.n;
  out.fetchMs  = s_shared.fetchMs;
  out.lastOkMs = s_shared.lastOkMs;
  out.ok       = s_shared.ok;
  out.lastErr  = s_shared.lastErr;
  memcpy(out.t, s_shared.t, sizeof(Track) * s_shared.n);
  xSemaphoreGive(s_mtx);
}
