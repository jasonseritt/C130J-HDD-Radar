// On-device settings menu - see menu.h. Drawn in the 240x320 layout like every
// other screen, so the same code works on the 2.4" ornament if it's enabled there.
#include "menu.h"
#if DEVICE_MENU
#include <Preferences.h>
#include "board.h"

// ---------- layout ----------
struct Box { int x, y, w, h; bool hit(int px, int py) const { return px >= x - 3 && px < x + w + 3 && py >= y - 3 && py < y + h + 3; } };

static const int ROW_Y0 = 46, ROW_H = 38, BTN_H = 28, LBL_X = 8, COL_X = 84;
static int rowY(int r) { return ROW_Y0 + r * ROW_H; }

// two / three-way choices and -value+ steppers share one row geometry
static Box choice(int r, int i, int n) { int w = (n == 2) ? 72 : 48, gap = (n == 2) ? 4 : 2; return { COL_X + i * (w + gap), rowY(r), w, BTN_H }; }
static Box stepDown(int r) { return { COL_X, rowY(r), 36, BTN_H }; }
static Box stepUp(int r)   { return { COL_X + 112, rowY(r), 36, BTN_H }; }
static Box stepVal(int r)  { return { COL_X + 38, rowY(r), 72, BTN_H }; }

enum Row { R_FORMAT, R_RANGE, R_SWEEP, R_HEADING, R_BRIGHT, R_MODE };
static const Box B_SANTA = { 6, 282, 72, 32 }, B_WIFI = { 84, 282, 72, 32 }, B_DONE = { 162, 282, 72, 32 };

static const int RANGES[] = { 5, 10, 20, 40, 80 };
static const int NRANGES = sizeof(RANGES) / sizeof(RANGES[0]);

// ---------- working copy ----------
struct MenuState { int mode, rangeIdx, sweep, heading, bright, demo; };
static MenuState S;

static int nearestRange(int nm) {
  int best = 0;
  for (int i = 1; i < NRANGES; i++) if (abs(RANGES[i] - nm) < abs(RANGES[best] - nm)) best = i;
  return best;
}

// ---------- drawing ----------
static void button(const Box& b, const char* label, bool on, bool pressed = false) {
  uint16_t bg = pressed ? C_DIMCYAN : (on ? C_DIMGREEN : C_BLACK);
  tft.fillRect(b.x, b.y, b.w, b.h, bg);
  tft.drawRect(b.x, b.y, b.w, b.h, on ? C_GREEN : C_GRAY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(on ? C_WHITE : C_CYAN, bg);
  tft.drawString(label, b.x + b.w / 2, b.y + b.h / 2 + 1, 2);
}

static void value(const Box& b, const char* text) {
  tft.fillRect(b.x, b.y, b.w, b.h, C_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString(text, b.x + b.w / 2, b.y + b.h / 2 + 1, 2);
}

static void label(int r, const char* text) {
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_GRAY, C_BLACK);
  tft.drawString(text, LBL_X, rowY(r) + BTN_H / 2 + 1, 2);
}

static void drawRow(int r) {
  char buf[16];
  switch (r) {
    case R_FORMAT:
      button(choice(r, 0, 2), "ARC", S.mode == 0);
      button(choice(r, 1, 2), "ROSE", S.mode == 1);
      break;
    case R_RANGE:
      button(stepDown(r), "<", false); button(stepUp(r), ">", false);
      snprintf(buf, sizeof buf, "%d NM", RANGES[S.rangeIdx]); value(stepVal(r), buf);
      break;
    case R_SWEEP:
      button(choice(r, 0, 3), "OFF", S.sweep == 0);
      button(choice(r, 1, 3), "LINE", S.sweep == 1);
      button(choice(r, 2, 3), "MARK", S.sweep == 2);
      break;
    case R_HEADING:
      button(stepDown(r), "<", false); button(stepUp(r), ">", false);
      snprintf(buf, sizeof buf, "%03d", S.heading); value(stepVal(r), buf);
      break;
    case R_BRIGHT:
      button(stepDown(r), "-", false); button(stepUp(r), "+", false);
      snprintf(buf, sizeof buf, "%d%%", S.bright); value(stepVal(r), buf);
      break;
    case R_MODE:
      button(choice(r, 0, 2), "LIVE", !S.demo);
      button(choice(r, 1, 2), "DEMO", S.demo);
      break;
  }
}

static void drawAll() {
  tft.fillScreen(C_BLACK);
  tft.drawRect(2, 2, 236, 316, C_DIMCYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.drawString("DISPLAY MENU", 120, 22, 4);
  tft.drawFastHLine(14, 38, 212, C_DIMCYAN);
  const char* names[] = { "FORMAT", "RANGE", "SWEEP", "HEADING", "BRIGHT", "MODE" };
  for (int r = 0; r <= R_MODE; r++) {
    if (r == R_BRIGHT && !BOARD_WS35) continue;           // 2.4": backlight is on/off only
    label(r, names[r]); drawRow(r);
  }
  button(B_SANTA, "SANTA", false);
  button(B_WIFI, "WIFI", false);
  button(B_DONE, "DONE", true);
}

static void message(const char* big, const char* small) {
  tft.fillRect(10, 120, 220, 80, C_BLACK);
  tft.drawRect(10, 120, 220, 80, C_AMBER);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_AMBER, C_BLACK);
  tft.drawString(big, 120, 148, 4);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString(small, 120, 180, 2);
}

// ---------- saving ----------
static void saveChanges() {
  bool changed = false;
  int rng = RANGES[S.rangeIdx];
  if (S.mode != g_set.mode || rng != g_set.rangeNm || S.sweep != g_set.sweep ||
      S.heading != g_set.heading) changed = true;
  g_set.mode = S.mode; g_set.rangeNm = rng; g_set.sweep = S.sweep; g_set.heading = S.heading;
#if BOARD_WS35
  if (S.bright != g_set.bright) changed = true;
  g_set.bright = S.bright;
#endif
  if (!changed) return;
  Preferences p;
  p.begin("hdd", false);
  p.putInt("mode", g_set.mode);
  p.putInt("rng", g_set.rangeNm);
  p.putInt("swp", g_set.sweep);
  p.putInt("hdg", g_set.heading);
#if BOARD_WS35
  p.putUChar("bri", g_set.bright);
#endif
  p.end();
  Serial.printf("[menu] saved: %s, %d NM, sweep %d, hdg %03d\n",
                g_set.mode ? "ROSE" : "ARC", g_set.rangeNm, g_set.sweep, g_set.heading);
}

static void restartWithDemo(bool demo, bool portal) {
  Preferences p;
  p.begin("hdd", false);
  p.putBool("demo", demo);
  if (portal) p.putBool("portal", true);
  p.end();
  message(portal ? "WIFI SETUP" : (demo ? "DEMO MODE" : "LIVE MODE"), "Restarting...");
  delay(1200);
  ESP.restart();
}

bool menuTakePortalRequest() {
  Preferences p;
  p.begin("hdd", false);
  bool req = p.getBool("portal", false);
  if (req) p.remove("portal");
  p.end();
  return req;
}

// ---------- the menu ----------
MenuResult menuRun() {
#if BOARD_WS35
  int bright = g_set.bright;
#else
  int bright = 100;
#endif
  S = { g_set.mode, nearestRange(g_set.rangeNm), g_set.sweep, ((g_set.heading % 360) + 360) % 360,
        bright, g_demo ? 1 : 0 };
  drawAll();
  Serial.println("[menu] open");

  int x, y;
  while (boardReadTouch(x, y, nullptr, nullptr)) delay(20);    // the finger that opened it

  uint32_t lastTouch = millis();
  bool down = false;
  int px = 0, py = 0;
  for (;;) {
    if (millis() - lastTouch > MENU_TIMEOUT_S * 1000UL) break;
    bool now = boardReadTouch(x, y, nullptr, nullptr);
    if (now && !down) { px = x; py = y; lastTouch = millis(); }
    if (!now && down) {                                           // a tap, acted on at release
      lastTouch = millis();
      if (choice(R_FORMAT, 0, 2).hit(px, py))      { S.mode = 0; drawRow(R_FORMAT); }
      else if (choice(R_FORMAT, 1, 2).hit(px, py)) { S.mode = 1; drawRow(R_FORMAT); }
      else if (stepDown(R_RANGE).hit(px, py))      { if (S.rangeIdx > 0) S.rangeIdx--; drawRow(R_RANGE); }
      else if (stepUp(R_RANGE).hit(px, py))        { if (S.rangeIdx < NRANGES - 1) S.rangeIdx++; drawRow(R_RANGE); }
      else if (choice(R_SWEEP, 0, 3).hit(px, py))  { S.sweep = 0; drawRow(R_SWEEP); }
      else if (choice(R_SWEEP, 1, 3).hit(px, py))  { S.sweep = 1; drawRow(R_SWEEP); }
      else if (choice(R_SWEEP, 2, 3).hit(px, py))  { S.sweep = 2; drawRow(R_SWEEP); }
      else if (stepDown(R_HEADING).hit(px, py))    { S.heading = (S.heading + 350) % 360; drawRow(R_HEADING); }
      else if (stepUp(R_HEADING).hit(px, py))      { S.heading = (S.heading + 10) % 360; drawRow(R_HEADING); }
#if BOARD_WS35
      else if (stepDown(R_BRIGHT).hit(px, py))     { S.bright = max(10, S.bright - 10); boardSetBrightness(S.bright); drawRow(R_BRIGHT); }
      else if (stepUp(R_BRIGHT).hit(px, py))       { S.bright = min(100, S.bright + 10); boardSetBrightness(S.bright); drawRow(R_BRIGHT); }
#endif
      else if (choice(R_MODE, 0, 2).hit(px, py))   { S.demo = 0; drawRow(R_MODE); }
      else if (choice(R_MODE, 1, 2).hit(px, py))   { S.demo = 1; drawRow(R_MODE); }
      else if (B_SANTA.hit(px, py))                { saveChanges(); Serial.println("[menu] santa"); return MENU_SANTA; }
      else if (B_WIFI.hit(px, py))                 { saveChanges(); restartWithDemo(false, true); }
      else if (B_DONE.hit(px, py))                 { break; }
    }
    down = now;
    delay(20);
  }

  saveChanges();
  if ((S.demo != 0) != g_demo) restartWithDemo(S.demo != 0, false);   // switching networks needs a restart
  Serial.println("[menu] closed");
  return MENU_CLOSED;
}

// Dots fill clockwise around the finger while it's held, with a hint underneath.
void menuDrawHoldRing(int x, int y, float frac) {
  const int N = 20, R = 22;
  int lit = (int)(constrain(frac, 0.0f, 1.0f) * N + 0.5f);
  for (int i = 0; i < N; i++) {
    float a = i * TWO_PI / N;
    int dx = x + (int)lroundf(R * sinf(a)), dy = y - (int)lroundf(R * cosf(a));
    spr.fillRect(dx - 1, dy - 1, 3, 3, i < lit ? C_CYAN : C_DIMCYAN);
  }
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(C_CYAN);
  spr.drawString("MENU", x, y + R + 6, 1);
}

#endif
