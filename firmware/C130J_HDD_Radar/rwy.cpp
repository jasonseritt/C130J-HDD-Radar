// Runway overlay data - see rwy.h.
#include "rwy.h"
#if RWY_FEATURES
#include "runways_data.h"

static RwyNm s_near[RWY_MAX_NEAR];
static float s_dist[RWY_MAX_NEAR];           // NM to the nearer end, for keeping the closest
static int   s_n = 0;
static float s_lat = 999, s_lon = 999;

int rwyTotal() { return RWY_COUNT; }

static float wrapLonDeg(float d) {
  while (d > 180) d -= 360;
  while (d < -180) d += 360;
  return d;
}

static void rebuild(float lat, float lon) {
  uint32_t t0 = millis();
  s_n = 0;
  const float coslat = cosf(lat * DEG_TO_RAD);
  // The table is sorted by end A's latitude; end B is at most ~0.33 deg away.
  const int32_t lo = (int32_t)lroundf((lat - RWY_RADIUS_NM / 60.0f - 0.35f) * 1e5f);
  const int32_t hi = (int32_t)lroundf((lat + RWY_RADIUS_NM / 60.0f + 0.35f) * 1e5f);
  int a = 0, b = RWY_COUNT;                   // first record with lat >= lo
  while (a < b) { int m = (a + b) / 2; if (RWY_DATA[m].lat < lo) a = m + 1; else b = m; }

  for (int i = a; i < RWY_COUNT && RWY_DATA[i].lat <= hi; i++) {
    const RwyRec& r = RWY_DATA[i];
    float lat0 = r.lat * 1e-5f, lon0 = r.lon * 1e-5f;
    float lat1 = (r.lat + r.dLat) * 1e-5f, lon1 = (r.lon + r.dLon) * 1e-5f;
    RwyNm v = { (lat0 - lat) * 60.0f, wrapLonDeg(lon0 - lon) * 60.0f * coslat,
                (lat1 - lat) * 60.0f, wrapLonDeg(lon1 - lon) * 60.0f * coslat };
    float d0 = sqrtf(v.n0 * v.n0 + v.e0 * v.e0), d1 = sqrtf(v.n1 * v.n1 + v.e1 * v.e1);
    float d = d0 < d1 ? d0 : d1;
    if (d > RWY_RADIUS_NM) continue;
    if (s_n < RWY_MAX_NEAR) { s_near[s_n] = v; s_dist[s_n] = d; s_n++; continue; }
    int far = 0;                              // full: replace the farthest if this is closer
    for (int k = 1; k < s_n; k++) if (s_dist[k] > s_dist[far]) far = k;
    if (d < s_dist[far]) { s_near[far] = v; s_dist[far] = d; }
  }
  s_lat = lat; s_lon = lon;
  Serial.printf("[rwy] %d runways within %d NM (%lu ms)\n", s_n, RWY_RADIUS_NM, (unsigned long)(millis() - t0));
}

const RwyNm* rwyNearby(float lat, float lon, int& count) {
  if (fabsf(lat - s_lat) > 1e-4f || fabsf(lon - s_lon) > 1e-4f) rebuild(lat, lon);
  count = s_n;
  return s_near;
}

#endif
