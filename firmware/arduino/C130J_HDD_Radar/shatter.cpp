// Drawn straight onto the LCD (which holds the frozen frame), so it needs no
// full-screen buffer.
// "Cracked HDD" gag: freezes the current frame, propagates a spider-web
// crack from the touch point, adds LCD damage (ink bleed, dead columns,
// flickering stripe lines), then fakes a power cycle + BIT and resumes.
#include "shatter.h"
#include "boot_screen.h"
#include "board.h"

enum Phase { PH_IDLE, PH_CRACK, PH_BROKEN };
static Phase    ph = PH_IDLE;
static uint32_t t0;
static int      ix, iy;
static float    lastProg;

struct Seg { int16_t x0, y0, x1, y1; uint16_t d; uint8_t w; };   // w: 1 thin, 2 thick, 3 glint
static const int MAX_SEG = 900;
static Seg segs[MAX_SEG];
static int nSeg;

static const int MAX_RAYS = 18, RP = 40;
static float rx[MAX_RAYS][RP], ry[MAX_RAYS][RP], rd[MAX_RAYS][RP];
static int   rn[MAX_RAYS], nRays;

struct Stripe { int16_t pos; uint8_t w; uint16_t c; bool vert; };
static Stripe stripes[6];
static int    nStripes;
static int16_t deadX; static uint8_t deadW;
static bool    s_stripesOn;
static int     s_tears;

// ---------- tiny PRNG ----------
static uint32_t rs = 1;
static uint32_t rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static float frand() { return (rnd() & 0xFFFFFF) / 16777216.0f; }
static float fr(float a, float b) { return a + (b - a) * frand(); }

static void addSeg(float x0, float y0, float x1, float y1, float d, uint8_t w) {
  if (nSeg >= MAX_SEG) return;
  segs[nSeg++] = { (int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1, (uint16_t)max(0.0f, d), w };
}

static bool offscreen(float x, float y) { return x < -4 || x > 244 || y < -4 || y > 324; }

static void branch(float x, float y, float a, float d) {
  int n = 2 + rnd() % 5;
  for (int i = 0; i < n; i++) {
    float L = fr(5, 15);
    a += fr(-0.3f, 0.3f);
    float nx = x + cosf(a) * L, ny = y + sinf(a) * L;
    addSeg(x, y, nx, ny, d, 1);
    d += L; x = nx; y = ny;
    if (offscreen(x, y)) break;
  }
}

// point at path-distance r along ray i
static bool pointAt(int i, float r, float& x, float& y) {
  for (int k = 1; k < rn[i]; k++) {
    if (rd[i][k] >= r) {
      float f = (r - rd[i][k - 1]) / (rd[i][k] - rd[i][k - 1]);
      x = rx[i][k - 1] + (rx[i][k] - rx[i][k - 1]) * f;
      y = ry[i][k - 1] + (ry[i][k] - ry[i][k - 1]) * f;
      return true;
    }
  }
  return false;
}

static void buildCracks() {
  nSeg = 0;
  nRays = 11 + rnd() % 7;
  float base = frand() * TWO_PI;

  for (int i = 0; i < nRays; i++) {
    float ang = base + i * TWO_PI / nRays + fr(-0.18f, 0.18f);
    float a = ang, x = ix, y = iy, d = 0;
    float maxLen = (rnd() % 10 < 7) ? 2000 : fr(45, 170);
    rx[i][0] = x; ry[i][0] = y; rd[i][0] = 0; rn[i] = 1;
    while (rn[i] < RP) {
      float L = fr(8, 24);
      a += fr(-0.14f, 0.14f);
      a = a * 0.75f + ang * 0.25f;                    // wander, but keep heading outward
      float nx = x + cosf(a) * L, ny = y + sinf(a) * L;
      addSeg(x, y, nx, ny, d, d < 45 ? 2 : 1);
      if (frand() < 0.06f) addSeg(x, y, nx, ny, d, 3);    // glint
      if (d > 15 && frand() < 0.18f) branch(nx, ny, a + (frand() < 0.5f ? -1 : 1) * fr(0.4f, 0.9f), d + L);
      d += L; x = nx; y = ny;
      rx[i][rn[i]] = x; ry[i][rn[i]] = y; rd[i][rn[i]] = d; rn[i]++;
      if (offscreen(x, y) || d > maxLen) break;
    }
  }

  // concentric "web" rings between neighbouring rays
  const float radii[4] = { fr(9, 15), fr(25, 36), fr(48, 68), fr(85, 115) };
  const float prob[4]  = { 0.95f, 0.85f, 0.7f, 0.45f };
  for (int r = 0; r < 4; r++) {
    for (int i = 0; i < nRays; i++) {
      if (frand() > prob[r]) continue;
      int j = (i + 1) % nRays;
      float ax, ay, bx, by;
      if (!pointAt(i, radii[r] * fr(0.9f, 1.1f), ax, ay)) continue;
      if (!pointAt(j, radii[r] * fr(0.9f, 1.1f), bx, by)) continue;
      float mx = (ax + bx) / 2, my = (ay + by) / 2;
      float sag = fr(0.82f, 0.95f);                  // chords bow toward impact
      mx = ix + (mx - ix) * sag; my = iy + (my - iy) * sag;
      addSeg(ax, ay, mx, my, radii[r], 1);
      addSeg(mx, my, bx, by, radii[r], 1);
    }
  }

  // crushed glass at the impact point
  for (int k = 0; k < 28; k++) {
    float a = fr(0, TWO_PI), r0 = fr(0, 5), r1 = r0 + fr(2, 7);
    addSeg(ix + cosf(a) * r0, iy + sinf(a) * r0, ix + cosf(a + 0.4f) * r1, iy + sinf(a + 0.4f) * r1, 0, 3);
  }
}

static void buildDamage() {
  // ink bleed: purple halo then black blot, drawn into the frozen frame
  for (int k = 0; k < 9; k++)
    tft.fillCircle(ix + (int)fr(-18, 18), iy + (int)fr(-18, 18), (int)fr(4, 12), 0x3008);
  for (int k = 0; k < 12; k++)
    tft.fillCircle(ix + (int)fr(-12, 12), iy + (int)fr(-12, 12), (int)fr(2, 9), C_BLACK);
  for (int k = 0; k < 40; k++)                      // scattered dead pixels
    tft.fillRect(ix + (int)fr(-45, 45), iy + (int)fr(-45, 45), 1 + rnd() % 2, 1 + rnd() % 2, C_BLACK);

  // stripe lines (classic broken-LCD look)
  const uint16_t cols[] = { C_MAGENTA, C_CYAN, C_WHITE, C_GREEN, 0x001F };
  nStripes = 2 + rnd() % 3;
  for (int i = 0; i < nStripes; i++)
    stripes[i] = { (int16_t)constrain(ix + (int)fr(-70, 70), 0, 239), (uint8_t)(1 + rnd() % 2), cols[rnd() % 5], true };
  stripes[nStripes++] = { (int16_t)constrain(iy + (int)fr(-40, 40), 0, 319), 1, cols[rnd() % 5], false };

  // a band of dead columns
  deadX = constrain(ix + (int)fr(-50, 50), 0, 230);
  deadW = 4 + rnd() % 10;
}

static void drawSegs(float p0, float p1) {
  for (int i = 0; i < nSeg; i++) {
    const Seg& s = segs[i];
    if (s.d < p0 || s.d >= p1) continue;
    if (s.w == 3) { tft.drawLine(s.x0, s.y0, s.x1, s.y1, C_WHITE); continue; }
    tft.drawLine(s.x0 + 1, s.y0 + 1, s.x1 + 1, s.y1 + 1, 0x2104);    // shadow side
    tft.drawLine(s.x0, s.y0, s.x1, s.y1, 0xCE59);                     // light grey crack
    if (s.w == 2) {
      tft.drawLine(s.x0 + 1, s.y0, s.x1 + 1, s.y1, 0xCE59);
      tft.drawLine(s.x0, s.y0 - 1, s.x1, s.y1 - 1, C_WHITE);
    }
  }
}

static void drawStripesDirect() {
  for (int i = 0; i < nStripes; i++) {
    const Stripe& st = stripes[i];
    if (st.vert) tft.fillRect(st.pos, 0, st.w, 320, st.c);
    else         tft.fillRect(0, st.pos, 240, st.w, st.c);
  }
  tft.fillRect(deadX, 0, deadW, 320, C_BLACK);
}

static void fakeReboot() {
  boardBacklight(false);
  tft.fillScreen(C_BLACK);
  delay(450);
  cmduDrawStatic();
  boardBacklight(true);
  uint32_t st = millis();
  while (millis() - st < REBOOT_MS) {
    cmduAnimateFrame(millis() - st);
    delay(20);
  }
}

// ---------- public ----------
void shatterTrigger(int x, int y) {
  ix = constrain(x, 0, 239);
  iy = constrain(y, 0, 319);
  rs = esp_random() | 1;
  buildCracks();
  buildDamage();                 // ink goes in first so the glass cracks sit on top
  lastProg = -1;
  s_stripesOn = false;
  s_tears = 0;
  t0 = millis();
  ph = PH_CRACK;
}

bool shatterActive() { return ph != PH_IDLE; }

void shatterUpdate() {
  uint32_t el = millis() - t0;

  if (ph == PH_CRACK) {
    float f = min(1.0f, (float)el / SHATTER_CRACK_MS);
    f = 1 - (1 - f) * (1 - f);                        // ease-out: fast at impact
    float prog = f * 420.0f;                          // path distance revealed
    drawSegs(lastProg, prog + (f >= 1 ? 10000 : 0));
    lastProg = prog;
    if (!s_stripesOn && el > SHATTER_CRACK_MS * 0.4f) { drawStripesDirect(); s_stripesOn = true; }
    if (f >= 1) ph = PH_BROKEN;
    delay(15);
    return;
  }

  if (ph == PH_BROKEN) {
    if (el >= SHATTER_HOLD_MS) {
      fakeReboot();
      ph = PH_IDLE;
      return;
    }
    static uint32_t lastF = 0;
    if (millis() - lastF < 60) return;
    lastF = millis();
    // stripes change colour as the panel "fails"
    if (frand() < 0.25f) {
      const uint16_t cols[] = { C_MAGENTA, C_CYAN, C_WHITE, C_GREEN, 0x001F };
      Stripe& st = stripes[rnd() % nStripes];
      st.c = cols[rnd() % 5];
      if (st.vert) tft.fillRect(st.pos, 0, st.w, 320, st.c);
      else         tft.fillRect(0, st.pos, 240, st.w, st.c);
    }
    if (frand() < 0.05f) {                            // backlight stutter
      boardBacklight(false); delay(25 + rnd() % 40); boardBacklight(true);
    }
    if (s_tears < 6 && frand() < 0.04f) {             // damage spreads a little
      int y = rnd() % 300;
      tft.fillRect(0, y, 240, 1 + rnd() % 4, (rnd() & 1) ? C_WHITE : C_BLACK);
      s_tears++;
    }
  }
}
