// DEMO mode: simulated traffic for units with no WiFi.
// A C-130 flying the pattern, an arrival, a departure and high overflights.
#include "demo.h"

static TrafficSnapshot   d_shared;
static SemaphoreHandle_t d_mtx = nullptr;

// =====================================================================
enum DemoKind : uint8_t { D_PATTERN, D_ARRIVAL, D_DEPARTURE, D_OVER };
struct DemoAc {
  DemoKind kind;
  float e, n;          // nm east/north of the site
  float alt, gs, trk, vs;
  float s;             // pattern position along the circuit (nm)
  char  flight[10], type[6], hex[8];
};
static const int DEMO_N = 8;
static DemoAc    dac[DEMO_N];
static uint32_t  drs = 0x1234567;
static uint32_t  drnd() { drs ^= drs << 13; drs ^= drs >> 17; drs ^= drs << 5; return drs; }
static float     dfr(float a, float b) { return a + (b - a) * ((drnd() & 0xFFFF) / 65535.0f); }

static const char* AIRLINES[] = { "AAL", "DAL", "SWA", "UAL", "FDX", "UPS", "ENY", "SKW", "RCH" };
static const char* JETS[]     = { "B738", "A321", "B763", "B39M", "E175", "CRJ9", "A320", "C17" };

static void nameIt(DemoAc& a, const char* fl, const char* ty) {
  strlcpy(a.flight, fl, sizeof(a.flight));
  strlcpy(a.type, ty, sizeof(a.type));
  snprintf(a.hex, sizeof(a.hex), "%06x", (unsigned)(drnd() & 0xFFFFFF));
}

static void randomAirline(DemoAc& a) {
  int i = drnd() % 9;
  char fl[10]; snprintf(fl, sizeof(fl), "%s%u", AIRLINES[i], (unsigned)(drnd() % 2900 + 100));
  nameIt(a, fl, i == 8 ? "C17" : JETS[drnd() % 7]);
}

static void patternPos(float s, float& e, float& n) {
  const float L = 4.0f, r = 1.2f, P = 2 * L + 2 * PI * r;
  s = fmodf(s, P); if (s < 0) s += P;
  float u, v;
  if (s < L)                   { u = -L / 2 + s; v = -r; }
  else if (s < L + PI * r)     { float t = (s - L) / r;         u =  L / 2 + r * sinf(t); v = -r * cosf(t); }
  else if (s < 2 * L + PI * r) { u = L / 2 - (s - L - PI * r);   v = r; }
  else                         { float t = (s - 2 * L - PI * r) / r; u = -L / 2 - r * sinf(t); v = r * cosf(t); }
  v += r;                                     // upwind leg sits over the field
  float H = g_set.heading * DEG_TO_RAD;       // runway roughly along display heading
  e = u * sinf(H) + v * cosf(H);
  n = u * cosf(H) - v * sinf(H);
}

static void spawn(DemoAc& a, DemoKind k) {
  float R = g_set.rangeNm;
  a.kind = k;
  float fe = g_set.fieldElev;
  switch (k) {
    case D_PATTERN:
      nameIt(a, "HERKY01", "C130");
      a.s = dfr(0, 10); a.alt = fe + 1500; a.gs = 150; a.vs = 0;
      patternPos(a.s, a.e, a.n);
      break;
    case D_ARRIVAL: {
      randomAirline(a);
      float b = dfr(0, 2 * PI);
      a.e = sinf(b) * R * 0.95f; a.n = cosf(b) * R * 0.95f;
      a.alt = fe + dfr(7000, 10000); a.gs = 250; a.vs = -1100;
      break; }
    case D_DEPARTURE:
      randomAirline(a);
      a.e = dfr(-0.3f, 0.3f); a.n = dfr(-0.3f, 0.3f);
      a.trk = dfr(0, 360); a.alt = fe + 500; a.gs = 170; a.vs = 2200;
      break;
    case D_OVER: {
      randomAirline(a);
      float b = dfr(0, 2 * PI);
      a.e = sinf(b) * R * 1.35f; a.n = cosf(b) * R * 1.35f;
      a.trk = fmodf(b * RAD_TO_DEG + 180 + dfr(-40, 40) + 360, 360);
      a.alt = (float)((int)dfr(20, 40)) * 1000; a.gs = dfr(410, 490); a.vs = 0;
      break; }
  }
}

void demoTick(float dt) {
  float R = g_set.rangeNm;
  for (auto& a : dac) {
    switch (a.kind) {
      case D_PATTERN: {
        a.s += a.gs * dt / 3600.0f;
        float e2, n2; patternPos(a.s + 0.05f, e2, n2);
        patternPos(a.s, a.e, a.n);
        a.trk = fmodf(atan2f(e2 - a.e, n2 - a.n) * RAD_TO_DEG + 360, 360);
        continue; }
      case D_ARRIVAL: {
        a.trk = fmodf(atan2f(-a.e, -a.n) * RAD_TO_DEG + 360, 360);
        float d = sqrtf(a.e * a.e + a.n * a.n);
        a.gs = max(150.0f, min(250.0f, 140 + d * 12));
        a.vs = (a.alt > g_set.fieldElev + 1500) ? -1100 : -600;
        if (d < 0.8f) { spawn(a, D_ARRIVAL); continue; }
        break; }
      case D_DEPARTURE:
        a.gs = min(320.0f, a.gs + 2 * dt);
        if (a.alt > g_set.fieldElev + 16000) a.vs = 0;
        break;
      case D_OVER: break;
    }
    a.e += a.gs * dt / 3600.0f * sinf(a.trk * DEG_TO_RAD);
    a.n += a.gs * dt / 3600.0f * cosf(a.trk * DEG_TO_RAD);
    a.alt += a.vs * dt / 60.0f;
    float d = sqrtf(a.e * a.e + a.n * a.n);
    if (a.kind != D_ARRIVAL && d > R * 1.45f) spawn(a, a.kind);
  }
}

void demoPublish() {
  static uint32_t lastHist = 0;
  bool pushHist = millis() - lastHist > 10000;
  if (pushHist) lastHist = millis();
  float coslat = cosf(g_set.lat * DEG_TO_RAD);

  xSemaphoreTake(d_mtx, portMAX_DELAY);
  for (int i = 0; i < DEMO_N; i++) {
    DemoAc& a = dac[i];
    Track&  t = d_shared.t[i];
    float lat = g_set.lat + a.n / 60.0f;
    float lon = g_set.lon + a.e / (60.0f * coslat);
    if (strcmp(t.hex, a.hex) != 0) { memset(&t, 0, sizeof(Track)); }   // new aircraft in this slot
    else if (pushHist) {
      for (int k = HIST_LEN - 1; k > 0; k--) { t.histLat[k] = t.histLat[k - 1]; t.histLon[k] = t.histLon[k - 1]; }
      t.histLat[0] = t.lat; t.histLon[0] = t.lon;
      if (t.histN < HIST_LEN) t.histN++;
    }
    strlcpy(t.hex, a.hex, sizeof(t.hex));
    strlcpy(t.flight, a.flight, sizeof(t.flight));
    strlcpy(t.type, a.type, sizeof(t.type));
    t.lat = lat; t.lon = lon;
    t.alt = (int32_t)a.alt; t.hasAlt = true;
    t.gs = a.gs; t.trk = a.trk; t.hasTrk = true;
    t.vrate = (int16_t)a.vs; t.squawk = 0; t.seen = 0;
    t.mil = !strcmp(a.type, "C130");
  }
  d_shared.n = DEMO_N;
  d_shared.fetchMs = d_shared.lastOkMs = millis();
  d_shared.ok = true;
  xSemaphoreGive(d_mtx);
}

void demoInit() {
  drs ^= esp_random() | 1;
  spawn(dac[0], D_PATTERN);
  spawn(dac[1], D_ARRIVAL);
  spawn(dac[2], D_DEPARTURE);
  for (int i = 3; i < DEMO_N; i++) {
    spawn(dac[i], D_OVER);
    for (int k = 0; k < (int)dfr(0, 300); k++) demoTick(1.0f);   // spread them out
  }
}

static void demoTask(void*) {
  for (;;) {
    demoTick(1.0f);
    demoPublish();
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}


void demoStart() {
  d_mtx = xSemaphoreCreateMutex();
  memset(&d_shared, 0, sizeof(d_shared));
  demoInit();
  demoPublish();
  xTaskCreatePinnedToCore(demoTask, "demo", 6144, nullptr, 1, nullptr, 0);
}

void demoSnapshot(TrafficSnapshot& out) {
  xSemaphoreTake(d_mtx, portMAX_DELAY);
  out.n = d_shared.n; out.fetchMs = d_shared.fetchMs; out.lastOkMs = d_shared.lastOkMs; out.ok = d_shared.ok; out.lastErr = 0;
  memcpy(out.t, d_shared.t, sizeof(Track) * d_shared.n);
  xSemaphoreGive(d_mtx);
}
