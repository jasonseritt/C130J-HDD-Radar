// C-130J HDD-inspired traffic page.
// ARC  = expanded format, ownship near the bottom, clipped compass arc on top,
//        weather-radar style antenna sweep.
// ROSE = full 360 compass rose, ownship centred.
// Traffic uses TCAS-style symbols with relative altitude in hundreds of feet.
#include "hdd_display.h"
#include <time.h>
#include "festive.h"
#if WX_FEATURES
#include "wx.h"
#endif
#if RWY_FEATURES
#include "rwy.h"
#endif

static int  CX, CY, R;
static bool ARC;

static const int TOP_Y = 44;    // radar area limits (traffic is clipped to this box)
static const int BOT_Y = 293;

void hddBegin() {
  ARC = (g_set.mode == 0);
  if (ARC) { CX = 120; CY = 274; R = 226; }
  else     { CX = 120; CY = 172; R = 106; }
}

// ---------- geometry helpers ----------
// rel = degrees relative to display-up, clockwise positive
static inline void polar(float relDeg, float r, int& x, int& y) {
  float a = relDeg * DEG_TO_RAD;
  x = CX + (int)lroundf(r * sinf(a));
  y = CY - (int)lroundf(r * cosf(a));
}

static void projectNE(float dN, float dE, float& sx, float& sy) {
  float h  = g_set.heading * DEG_TO_RAD;
  float xr = dE * cosf(h) - dN * sinf(h);
  float yr = dE * sinf(h) + dN * cosf(h);
  float ppn = (float)R / g_set.rangeNm;
  sx = CX + xr * ppn;
  sy = CY - yr * ppn;
}

static void offsetNm(float lat, float lon, float& dN, float& dE) {
  dN = (lat - g_set.lat) * 60.0f;
  dE = (lon - g_set.lon) * 60.0f * cosf(g_set.lat * DEG_TO_RAD);
}

static float wrap180(float a) {
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  return a;
}

// ---------- chrome ----------
static void drawRing(float r, float a0, float a1, uint16_t col, bool dotted) {
  if (dotted) {
    float step = (5.0f / r) * RAD_TO_DEG;           // a dot every ~5 px
    for (float a = a0; a <= a1; a += step) {
      int x, y; polar(a, r, x, y);
      spr.drawPixel(x, y, col);
    }
  } else {
    int px, py; polar(a0, r, px, py);
    for (float a = a0 + 2; a <= a1 + 0.01f; a += 2) {
      int x, y; polar(a, r, x, y);
      spr.drawLine(px, py, x, y, col);
      px = x; py = y;
    }
  }
}

static void drawCompass() {
  float span = ARC ? 90 : 180;
  drawRing(R, -span, span, C_WHITE, false);

  for (int d = 0; d < 360; d += 5) {
    float rel = wrap180(d - g_set.heading);
    if (fabsf(rel) > span) continue;
    int len = (d % 10 == 0) ? 7 : 4;
    int x0, y0, x1, y1;
    polar(rel, R, x0, y0);
    polar(rel, R - len, x1, y1);
    spr.drawLine(x0, y0, x1, y1, C_WHITE);

    if (d % 30 == 0) {
      char lbl[4];
      switch (d) {
        case 0:   strcpy(lbl, "N"); break;
        case 90:  strcpy(lbl, "E"); break;
        case 180: strcpy(lbl, "S"); break;
        case 270: strcpy(lbl, "W"); break;
        default:  snprintf(lbl, sizeof(lbl), "%d", d / 10);
      }
      int lx, ly; polar(rel, R - 17, lx, ly);
      if (lx > 6 && lx < 234 && ly > TOP_Y && ly < BOT_Y) {
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(C_WHITE);
        spr.drawString(lbl, lx, ly, 2);
      }
    }
  }

  // lubber pointer
  int top = CY - R;
  spr.fillTriangle(CX - 5, top - 2, CX + 5, top - 2, CX, top + 6, C_WHITE);
}

static void drawHeadingBox() {
  int top = CY - R;
  char hdg[6]; snprintf(hdg, sizeof(hdg), "%03d", g_set.heading % 360);
  spr.fillRect(CX - 21, top - 22, 42, 19, C_BLACK);
  spr.drawRect(CX - 21, top - 22, 42, 19, C_WHITE);
  spr.setTextDatum(MC_DATUM);
  spr.setTextColor(C_WHITE);
  spr.drawString(hdg, CX, top - 12, 2);
}

static void drawRangeRings() {
  float span = ARC ? 90 : 180;
  int fracs = ARC ? 3 : 1;                   // ARC: 1/4,1/2,3/4   ROSE: 1/2
  for (int i = 1; i <= fracs; i++) {
    float f = ARC ? i / 4.0f : 0.5f;
    drawRing(R * f, -span, span, C_GRAY, true);
    float nm = g_set.rangeNm * f;
    char b[8];
    if (nm == (int)nm) snprintf(b, sizeof(b), "%d", (int)nm);
    else               snprintf(b, sizeof(b), "%.1f", nm);
    int x, y; polar(ARC ? -28 : -45, R * f, x, y);
    spr.setTextDatum(MR_DATUM);
    spr.setTextColor(C_DIMCYAN);
    spr.drawString(b, x - 3, y, 2);
  }
}

static bool sweepAngle(float& ang, int& dir) {
  if (!ARC || g_set.sweep == 0) return false;
  uint32_t ms = g_frameMs % (2 * SWEEP_PERIOD_MS);
  float ph  = (float)ms / SWEEP_PERIOD_MS;        // 0..2
  float pos = ph < 1 ? ph : 2 - ph;
  dir = ph < 1 ? 1 : -1;
  ang = -SWEEP_HALF_ANGLE + 2 * SWEEP_HALF_ANGLE * pos;
  return true;
}

static void drawSweep() {
  float ang; int dir;
  if (!sweepAngle(ang, dir)) return;
  float H = SWEEP_HALF_ANGLE;
  int x0, y0, x1, y1;
  // sector limit ticks
  polar(-H, R - 12, x0, y0); polar(-H, R, x1, y1); spr.drawLine(x0, y0, x1, y1, C_DIMGREEN);
  polar( H, R - 12, x0, y0); polar( H, R, x1, y1); spr.drawLine(x0, y0, x1, y1, C_DIMGREEN);

  if (g_set.sweep == 1) {                          // one clean line from ownship
    polar(ang, R - 2, x1, y1);
    spr.drawLine(CX, CY, x1, y1, C_GREEN);
  } else {                                         // marker riding the outer arc
    int tx, ty, lx, ly, rx, ry;
    polar(ang, R - 3, tx, ty);
    polar(ang - 2.2f, R - 13, lx, ly);
    polar(ang + 2.2f, R - 13, rx, ry);
    spr.fillTriangle(tx, ty, lx, ly, rx, ry, C_GREEN);
  }
}

// Has the sweep just passed this point? (for the "paint" flash)
static bool sweptRecently(float sx, float sy) {
  if (!SWEEP_PAINT) return false;
  float ang; int dir;
  if (!sweepAngle(ang, dir)) return false;
  float rel = atan2f(sx - CX, CY - sy) * RAD_TO_DEG;      // same convention as polar()
  float behind = (ang - rel) * dir;                // degrees the sweep has moved past it
  return behind >= 0 && behind < 14;
}

static void drawOwnship() {
  uint16_t c = C_WHITE;
  spr.fillRect(CX - 1, CY - 9, 3, 18, c);        // fuselage
  spr.fillRect(CX - 10, CY - 3, 21, 3, c);       // wing
  spr.fillRect(CX - 5, CY + 6, 11, 2, c);        // tailplane
}

// ---------- traffic ----------
enum Threat { T_OTHER, T_PROX, T_TA, T_RA };

static void drawSymbol(int x, int y, Threat th) {
  switch (th) {
    case T_RA: spr.fillRect(x - 5, y - 5, 11, 11, C_RED); break;
    case T_TA: spr.fillCircle(x, y, 5, C_AMBER); break;
    case T_PROX:
      spr.fillTriangle(x, y - 6, x - 6, y, x + 6, y, C_CYAN);
      spr.fillTriangle(x, y + 6, x - 6, y, x + 6, y, C_CYAN);
      break;
    default:
      spr.drawLine(x, y - 6, x + 6, y, C_CYAN);
      spr.drawLine(x + 6, y, x, y + 6, C_CYAN);
      spr.drawLine(x, y + 6, x - 6, y, C_CYAN);
      spr.drawLine(x - 6, y, x, y - 6, C_CYAN);
  }
}

static uint16_t threatColor(Threat th) {
  return th == T_RA ? C_RED : th == T_TA ? C_AMBER : C_CYAN;
}

static void wideLine(int x0, int y0, int x1, int y1, uint16_t c) {   // ~2 px
#if BOARD_WS35
  spr.drawWideLine(x0, y0, x1, y1, c);
#else
  spr.drawLine(x0, y0, x1, y1, c);
  spr.drawLine(x0 + 1, y0, x1 + 1, y1, c);
#endif
}

static bool inBox(float x, float y) {
  if (!(x > 3 && x < 237 && y > TOP_Y && y < BOT_Y)) return false;
  if (!ARC) { float dx = x - CX, dy = y - CY; return dx * dx + dy * dy <= (R - 2) * (R - 2); }
  return true;
}

#if RWY_FEATURES
// Runway centrelines, clipped to the radar box and the scope circle.
static bool clipSeg(float& x0, float& y0, float& x1, float& y1) {
  float dx = x1 - x0, dy = y1 - y0, t0 = 0, t1 = 1;
  auto edge = [&](float p, float q) {                 // Liang-Barsky
    if (p == 0) return q >= 0;
    float t = q / p;
    if (p < 0) { if (t > t1) return false; if (t > t0) t0 = t; }
    else       { if (t < t0) return false; if (t < t1) t1 = t; }
    return true;
  };
  if (!edge(-dx, x0 - 3) || !edge(dx, 237 - x0) || !edge(-dy, y0 - TOP_Y) || !edge(dy, BOT_Y - y0)) return false;
  float r = R - 2, fx = x0 - CX, fy = y0 - CY;        // and inside the scope circle
  float A = dx * dx + dy * dy, B = 2 * (fx * dx + fy * dy), C = fx * fx + fy * fy - r * r;
  if (A < 1e-6f) return C <= 0;
  float disc = B * B - 4 * A * C;
  if (disc <= 0) return false;
  float s = sqrtf(disc), c0 = (-B - s) / (2 * A), c1 = (-B + s) / (2 * A);
  if (c0 > t0) t0 = c0;
  if (c1 < t1) t1 = c1;
  if (t0 >= t1) return false;
  float ax = x0 + dx * t0, ay = y0 + dy * t0;
  x1 = x0 + dx * t1; y1 = y0 + dy * t1; x0 = ax; y0 = ay;
  return true;
}

static void drawRunways() {
  if (!g_set.rwy) return;
  int n; const RwyNm* r = rwyNearby(g_set.lat, g_set.lon, n);
  float lim = g_set.rangeNm * 1.2f;                   // the box never reaches past this
  for (int i = 0; i < n; i++) {
    const RwyNm& w = r[i];
    if (fminf(fabsf(w.n0), fabsf(w.n1)) > lim || fminf(fabsf(w.e0), fabsf(w.e1)) > lim) continue;
    float x0, y0, x1, y1;
    projectNE(w.n0, w.e0, x0, y0);
    projectNE(w.n1, w.e1, x1, y1);
    if (!clipSeg(x0, y0, x1, y1)) continue;
    spr.drawBar(x0, y0, x1, y1, 2.0f, C_RWY);      // ~2 panel px, a thin centreline
  }
}
#endif

struct Closest { int idx; float d; int relFt; };

static void drawTraffic(const TrafficSnapshot& s, Closest& best, int& emerg) {
  best = { -1, 1e9f, 0 };
  emerg = -1;
  float age = (int32_t)(g_frameMs - s.fetchMs) / 1000.0f;

  for (int i = 0; i < s.n; i++) {
    const Track& t = s.t[i];
    float dN, dE; offsetNm(t.lat, t.lon, dN, dE);

    // dead-reckon so targets glide between polls
    float dt = min(t.seen + age, 60.0f);
    if (t.hasTrk && t.gs > 30) {
      float d = t.gs * dt / 3600.0f;
      dN += d * cosf(t.trk * DEG_TO_RAD);
      dE += d * sinf(t.trk * DEG_TO_RAD);
    }
    float dist  = sqrtf(dN * dN + dE * dE);
    int   relFt = t.hasAlt ? (int)(t.alt - g_set.fieldElev) : 0;

    Threat th = T_OTHER;
    bool isEmerg = (t.squawk == 7500 || t.squawk == 7600 || t.squawk == 7700);
    if (isEmerg)                                                th = T_RA;
    else if (dist <= TA_RANGE_NM && relFt < TA_REL_ALT_FT)      th = T_TA;
    else if (dist <= PROX_RANGE_NM && relFt < PROX_REL_ALT_FT)  th = T_PROX;

    if (isEmerg) emerg = i;
    if (dist < best.d) best = { i, dist, relFt };

    // ghost trail
    for (int k = 0; k < t.histN; k++) {
      float hN, hE, hx, hy;
      offsetNm(t.histLat[k], t.histLon[k], hN, hE);
      projectNE(hN, hE, hx, hy);
      if (inBox(hx, hy)) {                        // cyan dots, larger + brighter when recent
        static const uint16_t fade[HIST_LEN] = { 0x07FF, 0x05F7, 0x04F3, 0x03CF, 0x02AB, 0x01A7 };
        int sz = k < 2 ? 3 : 2;
        spr.fillRect((int)hx - sz / 2, (int)hy - sz / 2, sz, sz, fade[k < HIST_LEN ? k : HIST_LEN - 1]);
      }
    }

    float fx, fy; projectNE(dN, dE, fx, fy);
    if (!inBox(fx, fy)) continue;
    int x = (int)fx, y = (int)fy;
    uint16_t col = threatColor(th);

    drawSymbol(x, y, th);
    if (sweptRecently(fx, fy)) {                  // brief white "paint" as the sweep passes
      if (th == T_OTHER || th == T_PROX) {          // double-width white diamond
        wideLine(x, y - 7, x + 7, y, C_WHITE); wideLine(x + 7, y, x, y + 7, C_WHITE);
        wideLine(x, y + 7, x - 7, y, C_WHITE); wideLine(x - 7, y, x, y - 7, C_WHITE);
      } else if (th == T_TA) { spr.drawCircle(x, y, 6, C_WHITE); spr.drawCircle(x, y, 7, C_WHITE); }
      else { spr.drawRect(x - 6, y - 6, 13, 13, C_WHITE); spr.drawRect(x - 7, y - 7, 15, 15, C_WHITE); }
    }

    // relative altitude tag (hundreds of feet), above if higher, below if lower
    if (t.hasAlt) {
      int h = (int)lroundf(relFt / 100.0f);
      char tag[12]; snprintf(tag, sizeof(tag), "%c%02d", h >= 0 ? '+' : '-', abs(h));
      spr.setTextColor(col);
      spr.setTextDatum(h >= 0 ? BC_DATUM : TC_DATUM);
      spr.drawString(tag, x, h >= 0 ? y - 8 : y + 9, 1);
    }

    // climb / descent arrow (>= 500 fpm)
    if (abs(t.vrate) >= 500) {
      int ax = x + 10;
      spr.drawLine(ax, y - 5, ax, y + 5, col);
      if (t.vrate > 0) spr.fillTriangle(ax - 3, y - 3, ax + 3, y - 3, ax, y - 7, col);
      else             spr.fillTriangle(ax - 3, y + 3, ax + 3, y + 3, ax, y + 7, col);
    }

    if (SHOW_CALLSIGN && t.flight[0]) {
      spr.setTextColor(th == T_OTHER ? C_DIMCYAN : col);
      spr.setTextDatum(ML_DATUM);
      spr.drawString(t.flight, x + 15, y, 1);
    }
  }
}

// ---------- header / footer ----------
static void drawHeader(const TrafficSnapshot& s) {
  char b[16];
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(C_CYAN);
  spr.drawString("TCAS", 4, 3, 2);
  snprintf(b, sizeof(b), "RNG %d", g_set.rangeNm);
  spr.drawString(b, 4, 21, 2);

  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(C_GREEN);
  time_t now = time(nullptr);
  if (now > 1700000000) {
    struct tm tm; gmtime_r(&now, &tm);
    snprintf(b, sizeof(b), "%02d%02dZ", tm.tm_hour, tm.tm_min);
  } else strcpy(b, "----Z");
  spr.drawString(b, 236, 3, 2);
  snprintf(b, sizeof(b), "TFC %02u", s.n);
  spr.drawString(b, 236, 21, 2);

  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(C_GREEN);
  if (g_demo) { spr.setTextColor(C_AMBER); spr.drawString("SIM", CX, 3, 2); }
  else spr.drawString(ARC ? "ARC" : "ROSE", CX, 3, 2);
}

static void drawFooter(const TrafficSnapshot& s, const Closest& best, int emerg) {
  spr.drawFastHLine(0, 296, 240, C_GRAY);
  spr.setTextDatum(MC_DATUM);
  char b[40];
  bool blink = (g_frameMs / 450) % 2;

  if (emerg >= 0) {
    const Track& t = s.t[emerg];
    snprintf(b, sizeof(b), "SQK %u  %s", t.squawk, t.flight[0] ? t.flight : t.hex);
    if (blink) spr.fillRect(0, 298, 240, 22, C_RED);
    spr.setTextColor(blink ? C_WHITE : C_RED);
    spr.drawString(b, 120, 308, 2);
    return;
  }

  uint32_t now = g_frameMs;
  if (s.lastOkMs == 0) {
    spr.setTextColor(C_AMBER);
    if (s.lastErr == 429) spr.drawString("ADS-B FEED BUSY - WAITING", 120, 308, 2);
    else if (s.lastErr) { snprintf(b, sizeof(b), "ADS-B FEED ERR %d", s.lastErr); spr.drawString(b, 120, 308, 2); }
    else spr.drawString("ACQUIRING ADS-B", 120, 308, 2);
    return;
  }
  if (now - s.lastOkMs > STALE_MS || !s.ok) {
    spr.setTextColor(C_AMBER);
    if (s.lastErr == 429) spr.drawString("ADS-B FEED BUSY - WAITING", 120, 308, 2);
    else if (now - s.lastOkMs > STALE_MS) spr.drawString("ADS-B NO DATA", 120, 308, 2);
    else { snprintf(b, sizeof(b), "ADS-B FEED ERR %d", s.lastErr); spr.drawString(b, 120, 308, 2); }
    if (now - s.lastOkMs > STALE_MS) return;
  }
  if (best.idx < 0) {
    spr.setTextColor(C_DIMGREEN);
    spr.drawString("NO TRAFFIC", 120, 308, 2);
    return;
  }
  const Track& t = s.t[best.idx];
  int h = (int)lroundf(best.relFt / 100.0f);
  snprintf(b, sizeof(b), "%s %s %.1fNM %c%03d",
           t.flight[0] ? t.flight : t.hex, t.type[0] ? t.type : "",
           best.d, h >= 0 ? '+' : '-', abs(h));
  spr.setTextColor(C_GREEN);
  if (s.ok) spr.drawString(b, 120, 308, 2);
}

void hddDraw(const TrafficSnapshot& s) {
  spr.fillSprite(C_BLACK);
#if WX_FEATURES
  wxDrawRadar(CX, CY, R, ARC, TOP_Y, BOT_Y);       // under rings and traffic
#endif
#if RWY_FEATURES
  drawRunways();                                   // above weather, under traffic
#endif
  drawSweep();
  drawRangeRings();
  drawCompass();
  Closest best; int emerg;
  drawTraffic(s, best, emerg);
  santaDraw();
  drawOwnship();
  spr.fillRect(0, 0, 240, TOP_Y - 4, C_BLACK);     // keep header and footer clean
  spr.fillRect(0, 297, 240, 23, C_BLACK);
  drawHeadingBox();
  drawHeader(s);
  if (santaActive() && emerg < 0) { spr.drawFastHLine(0, 296, 240, C_GRAY); santaFooter(); }
  else drawFooter(s, best, emerg);
  if (snowEnabled()) snowDraw();
#if WX_FEATURES
  wxDrawStrips();                                  // status / key above, NWS alert line below
#endif
}

// Santa zone: the whole top band (header + heading box), full width.
// A big target, so it works on resistive panels that aren't perfectly calibrated.
bool hddInSantaZone(int x, int y) {
  (void)x;
  return y < (CY - R) + 14;          // ARC: top ~62 px, ROSE: top ~80 px
}

void hddStartSanta() { santaStart(CX, CY, ARC); }

void hddMessage(const char* big, const char* l2, const char* l3) {
  tft.fillScreen(C_BLACK);
  tft.drawRect(3, 3, 234, 314, C_GRAY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_GREEN, C_BLACK);
  tft.drawString(big, 120, 120, 4);
  tft.setTextColor(C_WHITE, C_BLACK);
  if (l2) tft.drawString(l2, 120, 165, 2);
  tft.setTextColor(C_CYAN, C_BLACK);
  if (l3) tft.drawString(l3, 120, 190, 2);
}
