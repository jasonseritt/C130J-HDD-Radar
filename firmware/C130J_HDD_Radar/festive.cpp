// Christmas extras: Santa's sleigh + reindeer as a radar target, and light snow.
#include "festive.h"
#include "hdd_display.h"
#include <time.h>

// ---------- shared ----------
static bool localTm(struct tm& tm) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;
  localtime_r(&now, &tm);
  return true;
}

// The boot screen runs before WiFi/NTP, so the clock isn't known yet. Each time the unit
// does know the date it remembers the year+month in flash, and uses that at the next
// power-up. Never had the time (demo only): the month the firmware was built.
#include <Preferences.h>
static int s_savedYM = -2;                       // -2 not loaded yet, -1 nothing saved
static int savedYM() {
  if (s_savedYM == -2) {
    Preferences p;
    s_savedYM = p.begin("fest", true) ? p.getInt("ym", -1) : -1;
    p.end();
  }
  return s_savedYM;
}
static int builtYM() {
  static const char* M = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int mon = 11;
  for (int i = 0; i < 12; i++) if (strncmp(__DATE__, M + 3 * i, 3) == 0) mon = i;
  return atoi(__DATE__ + 7) * 12 + mon;
}
static int currentYM() {
  struct tm tm;
  if (localTm(tm)) {
    int ym = (tm.tm_year + 1900) * 12 + tm.tm_mon;
    if (ym != savedYM()) {                        // one flash write a month at most
      Preferences p;
      if (p.begin("fest", false)) { p.putInt("ym", ym); p.end(); }
      s_savedYM = ym;
    }
    return ym;
  }
  int s = savedYM();
  return s >= 0 ? s : builtYM();
}
bool festiveIsDecember() { return currentYM() % 12 == 11; }
int  festiveYear()       { return currentYM() / 12; }

static uint32_t rs = 12345;
static uint32_t rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static float fr(float a, float b) { return a + (b - a) * ((rnd() & 0xFFFF) / 65535.0f); }

// ---------- Santa ----------
static bool     s_active = false;
static uint32_t s_t0, s_lastEnd = 0;
static float    Ax, Ay, Bx, By, Cx, Cy;     // quadratic Bezier path (screen px)
static const int TRAIL = 40;
static int16_t  trX[TRAIL], trY[TRAIL];
static int      trN = 0, trHead = 0;

static const uint16_t COL_GOLD  = 0xFEA0;   // (255,212,0)
static const uint16_t COL_BROWN = 0xC3C8;   // (196,120,64)
static const uint16_t COL_SRED  = 0xE8E4;   // (232,28,32)
static const uint16_t COL_XGRN  = 0x1E66;   // (24,204,48)

static void bez(float t, float& x, float& y) {
  float u = 1 - t;
  x = u * u * Ax + 2 * u * t * Cx + t * t * Bx;
  y = u * u * Ay + 2 * u * t * Cy + t * t * By;
}

void santaStart(int cx, int cy, bool arcMode) {
  if (s_active) return;
  rs ^= esp_random() | 1;
  bool ltr = rnd() & 1;
  Ax = ltr ? -20 : 260;  Ay = fr(60, 200);
  Bx = ltr ? 260 : -20;  By = fr(60, 220);
  float mx = cx + fr(-25, 25);
  float my = arcMode ? cy - fr(45, 95) : cy + fr(-25, 25);   // pass close aboard ownship
  Cx = 2 * mx - (Ax + Bx) / 2;
  Cy = 2 * my - (Ay + By) / 2;
  trN = 0; trHead = 0;
  s_t0 = millis();
  s_active = true;
  Serial.println("[santa] on radar");
}

bool santaActive() { return s_active; }

static void orientedRect(float x, float y, float dx, float dy, float L, float W, uint16_t c) {
  float nx = -dy, ny = dx;
  float hx = dx * L / 2, hy = dy * L / 2, wx = nx * W / 2, wy = ny * W / 2;
  int x0 = x - hx - wx, y0 = y - hy - wy, x1 = x + hx - wx, y1 = y + hy - wy;
  int x2 = x + hx + wx, y2 = y + hy + wy, x3 = x - hx + wx, y3 = y - hy + wy;
  spr.fillTriangle(x0, y0, x1, y1, x2, y2, c);
  spr.fillTriangle(x0, y0, x2, y2, x3, y3, c);
}

void santaDraw() {
  if (!s_active) return;
  float t = (float)(int32_t)(g_frameMs - s_t0) / SANTA_MS;
  if (t < 0) t = 0;
  if (t >= 1.0f) { if (g_pass == 0) { s_active = false; s_lastEnd = millis(); } return; }
  rs = (g_frameMs / FRAME_MS) * 2654435761u | 1;     // same sparkle in both halves

  float sx, sy; bez(t, sx, sy);
  float ax, ay; bez(min(t + 0.01f, 1.0f), ax, ay);
  float dx = ax - sx, dy = ay - sy, dl = sqrtf(dx * dx + dy * dy);
  if (dl < 0.01f) { dx = 1; dy = 0; } else { dx /= dl; dy /= dl; }
  float nx = -dy, ny = dx;

  // sparkle trail
  if (g_pass == 0) {
    trX[trHead] = (int16_t)sx; trY[trHead] = (int16_t)sy;
    trHead = (trHead + 1) % TRAIL; if (trN < TRAIL) trN++;
  }
  for (int i = 1; i < trN; i++) {
    int k = (trHead - 1 - i + TRAIL) % TRAIL;
    if ((rnd() & 3) == 0) continue;
    int jx = (int)fr(-2, 2), jy = (int)fr(-2, 2);
    uint16_t c = (rnd() & 1) ? COL_GOLD : C_WHITE;
    if (i > TRAIL * 2 / 3) c = C_GRAY;
    spr.drawPixel(trX[k] + jx, trY[k] + jy, c);
    if ((rnd() & 3) == 0) spr.drawPixel(trX[k] - jy, trY[k] + jx, COL_GOLD);
  }

  // reindeer: four pairs + Rudolph, following the curve ahead of the sleigh
  float px = sx, py = sy;
  for (int k = 1; k <= 5; k++) {
    float rx, ry; bez(min(t + 0.034f * k + 0.004f, 1.0f), rx, ry);
    if (k == 1) spr.drawLine((int)(sx + dx * 4), (int)(sy + dy * 4), (int)rx, (int)ry, COL_GOLD);  // reins
    else        spr.drawLine((int)px, (int)py, (int)rx, (int)ry, 0x8400);
    if (k < 5) {
      for (int s = -1; s <= 1; s += 2) {
        float ex = rx + nx * 3.5f * s, ey = ry + ny * 3.5f * s;
        orientedRect(ex, ey, dx, dy, 4, 2.5f, COL_BROWN);
        spr.drawPixel((int)(ex + dx * 3 + nx * s), (int)(ey + dy * 3 + ny * s), 0xC618);   // antler
      }
    } else {
      orientedRect(rx, ry, dx, dy, 5, 2.5f, COL_BROWN);                                  // Rudolph
      bool glow = (g_frameMs / 250) % 2;
      int nxp = (int)(rx + dx * 4), nyp = (int)(ry + dy * 4);
      if (glow) spr.fillCircle(nxp, nyp, 2, C_RED); else spr.drawPixel(nxp, nyp, C_RED);
    }
    px = rx; py = ry;
  }

  // sleigh: red body, gold runner, Santa on top
  orientedRect(sx, sy, dx, dy, 10, 6, COL_SRED);
  spr.drawLine((int)(sx - dx * 6 + nx * 4), (int)(sy - dy * 6 + ny * 4),
               (int)(sx + dx * 6 + nx * 4), (int)(sy + dy * 6 + ny * 4), COL_GOLD);
  spr.fillCircle((int)(sx - dx * 1), (int)(sy - dy * 1), 2, C_WHITE);       // beard / fur
  spr.drawPixel((int)(sx - dx * 1 - nx * 2), (int)(sy - dy * 1 - ny * 2), COL_SRED);
  spr.fillRect((int)(sx - dx * 4) - 1, (int)(sy - dy * 4) - 1, 3, 3, COL_BROWN);  // toy sack

  // TCAS-style tag
  spr.setTextColor(COL_XGRN);
  spr.setTextDatum(BC_DATUM);
  spr.drawString("+05", (int)sx, (int)sy - 9, 1);
  spr.setTextColor(COL_SRED);
  spr.setTextDatum(TC_DATUM);
  spr.drawString("SANTA", (int)sx, (int)sy + 9, 1);
}

void santaFooter() {
  bool alt = (g_frameMs / 700) % 2;
  spr.setTextDatum(MC_DATUM);
  if (alt) { spr.setTextColor(COL_SRED); spr.drawString("HO HO HO", 120, 308, 2); }
  else     { spr.setTextColor(COL_XGRN); spr.drawString("SANTA1  SLEI  +005", 120, 308, 2); }
  spr.fillRect(0, 0, 70, 19, C_BLACK);                // header: TCAS -> NORAD
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(COL_SRED);
  spr.drawString("NORAD", 4, 3, 2);
}

void santaAutoCheck() {
  if (!SANTA_AUTO || s_active) return;
  struct tm tm;
  bool eve = false;
  if (localTm(tm)) {
    if (tm.tm_mon != 11) return;
    eve = (tm.tm_mday == 24 && tm.tm_hour >= 17) || (tm.tm_mday == 25 && tm.tm_hour < 7);
  } else if (!festiveIsDecember()) return;
  uint32_t interval = eve ? SANTA_EVE_INTERVAL_MS : SANTA_DEC_INTERVAL_MS;
  if (s_lastEnd == 0) s_lastEnd = millis();            // first flyover one interval after boot
  if (millis() - s_lastEnd > interval) hddStartSanta();
}

// ---------- snow ----------
struct Flake { float x, y, v, ph; uint8_t big; };
static Flake fl[SNOW_FLAKES];
static bool  flInit = false;
static uint32_t flLast = 0;

bool snowEnabled() {
  if (SNOW_MODE == 2) return true;
  if (SNOW_MODE == 0) return false;
  return festiveIsDecember();
}

void snowDraw() {
  uint32_t now = g_frameMs;
  if (!flInit) {
    for (auto& f : fl) f = { fr(0, 240), fr(0, 320), fr(5, 14), fr(0, 6.28f), (uint8_t)((rnd() % 5) == 0) };
    flInit = true; flLast = now;
  }
  float dt = (g_pass == 0) ? min(0.2f, (now - flLast) / 1000.0f) : 0.0f;
  if (g_pass == 0) flLast = now;
  for (auto& f : fl) {
    f.y += f.v * dt;
    f.ph += dt * 1.3f;
    float x = f.x + sinf(f.ph) * 3;
    if (f.y > 322) { f.y = -2; f.x = (float)((uint32_t)(f.ph * 9973) % 240); }
#if BOARD_WS35
    // fine, dim flakes so they read as texture, not as trail dots
    spr.drawFinePixel((int)x, (int)f.y, f.big ? 2 : 1, f.big ? 0x8410 : 0x52AA);
#else
    uint16_t c = f.big ? 0xDEFB : 0x9CF3;
    if (f.big) spr.fillRect((int)x, (int)f.y, 2, 2, c);
    else       spr.drawPixel((int)x, (int)f.y, c);
#endif
  }
}
