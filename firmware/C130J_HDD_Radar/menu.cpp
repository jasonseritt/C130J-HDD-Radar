// On-device settings menu - see menu.h. Drawn in the 240x320 layout like every
// other screen, so the same code works on the 2.4" ornament if it's enabled there.
#include "menu.h"
#if DEVICE_MENU
#include <Preferences.h>
#include "board.h"
#include "adsb.h"
#include <WiFi.h>
#if WX_FEATURES
#include "wx.h"
#endif
#if RWY_FEATURES
#include "rwy.h"
#endif

// ---------- layout ----------
struct Box { int x, y, w, h; bool hit(int px, int py) const { return px >= x - 3 && px < x + w + 3 && py >= y - 3 && py < y + h + 3; } };

#if RWY_FEATURES
static const int ROW_Y0 = 44, ROW_H = 26, BTN_H = 23, LBL_X = 8, COL_X = 84;   // 9 rows
#elif WX_FEATURES
static const int ROW_Y0 = 44, ROW_H = 29, BTN_H = 25, LBL_X = 8, COL_X = 84;   // 8 rows
#elif BOARD_WS35
static const int ROW_Y0 = 46, ROW_H = 38, BTN_H = 28, LBL_X = 8, COL_X = 84;
#else
static const int ROW_Y0 = 48, ROW_H = 45, BTN_H = 34, LBL_X = 8, COL_X = 84;   // 2.4": 5 rows, bigger targets
#endif
// The 2.4" has no BRIGHT row: the rows below it move up a slot.
static int rowY(int r) { int slot = (!BOARD_WS35 && r > 4) ? r - 1 : r; return ROW_Y0 + slot * ROW_H; }

// two / three-way choices and -value+ steppers share one row geometry
static Box choice(int r, int i, int n) { int w = (n == 2) ? 72 : 48, gap = (n == 2) ? 4 : 2; return { COL_X + i * (w + gap), rowY(r), w, BTN_H }; }
#if BOARD_WS35
static Box stepDown(int r) { return { COL_X, rowY(r), 36, BTN_H }; }
static Box stepUp(int r)   { return { COL_X + 112, rowY(r), 36, BTN_H }; }
static Box stepVal(int r)  { return { COL_X + 38, rowY(r), 72, BTN_H }; }
#else                                                    // 2.4": wider < > for fingertips
static Box stepDown(int r) { return { COL_X, rowY(r), 46, BTN_H }; }
static Box stepUp(int r)   { return { COL_X + 102, rowY(r), 46, BTN_H }; }
static Box stepVal(int r)  { return { COL_X + 48, rowY(r), 52, BTN_H }; }
#endif

enum Row { R_FORMAT, R_RANGE, R_SWEEP, R_HEADING, R_BRIGHT, R_MODE, R_WX, R_ALERTS, R_RWY };
#if RWY_FEATURES
static const int LAST_ROW = R_RWY;
#elif WX_FEATURES
static const int LAST_ROW = R_ALERTS;
#else
static const int LAST_ROW = R_MODE;
#endif
static const Box B_INFO = { 6, 282, 72, 32 }, B_WIFI = { 84, 282, 72, 32 }, B_DONE = { 162, 282, 72, 32 };

static const int RANGES[] = { 5, 10, 20, 40, 80 };
static const int NRANGES = sizeof(RANGES) / sizeof(RANGES[0]);

// ---------- working copy ----------
struct MenuState { int mode, rangeIdx, sweep, heading, bright, demo, wx, alerts;
#if RWY_FEATURES
  int rwy;
#endif
};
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
    case R_WX:
      button(choice(r, 0, 2), "OFF", !S.wx);
      button(choice(r, 1, 2), "ON", S.wx);
      break;
    case R_ALERTS:
      button(choice(r, 0, 2), "OFF", !S.alerts);
      button(choice(r, 1, 2), "ON", S.alerts);
      break;
#if RWY_FEATURES
    case R_RWY:
      button(choice(r, 0, 2), "OFF", !S.rwy);
      button(choice(r, 1, 2), "ON", S.rwy);
      break;
#endif
  }
}

static void drawAll() {
  tft.fillScreen(C_BLACK);
  tft.drawRect(2, 2, 236, 316, C_DIMCYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.drawString("DISPLAY MENU", 120, 22, 4);
  tft.drawFastHLine(14, 38, 212, C_DIMCYAN);
  const char* names[] = { "FORMAT", "RANGE", "SWEEP", "HEADING", "BRIGHT", "MODE", "WX RADAR", "ALERTS", "RUNWAYS" };
  for (int r = 0; r <= LAST_ROW; r++) {
    if (r == R_BRIGHT && !BOARD_WS35) continue;           // 2.4": backlight is on/off only
    label(r, names[r]); drawRow(r);
  }
  button(B_INFO, "INFO", false);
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
#if WX_FEATURES
  bool wxChanged = (S.wx != 0) != g_set.wx || (S.alerts != 0) != g_set.alerts;
  if ((S.wx != 0) != g_set.wx || (S.alerts != 0) != g_set.alerts) changed = true;
  g_set.wx = S.wx != 0; g_set.alerts = S.alerts != 0;
  if (wxChanged) wxRequestRefresh();
#endif
#if RWY_FEATURES
  if ((S.rwy != 0) != g_set.rwy) changed = true;
  g_set.rwy = S.rwy != 0;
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
#if WX_FEATURES
  p.putBool("wx", g_set.wx);
  p.putBool("alrt", g_set.alerts);
#endif
#if RWY_FEATURES
  p.putBool("rwy", g_set.rwy);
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

// ---------- info screen ----------
static String ago(uint32_t ms) {
  if (!ms) return "never";
  uint32_t s = (millis() - ms) / 1000;
  if (s < 90) return String(s) + " s ago";
  if (s < 5400) return String(s / 60) + " min ago";
  return String(s / 3600) + " h ago";
}

static void infoLine(int y, const char* k, const String& v, uint16_t c = C_WHITE) {
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_GRAY, C_BLACK);
  tft.drawString(k, 10, y, 2);
  tft.setTextColor(c, C_BLACK);
  tft.drawString(v, 72, y, 2);
}

static void drawInfo() {
  struct { uint8_t n; uint32_t lastOkMs; bool ok; int16_t lastErr; } snap;
  adsbStatus(snap.n, snap.lastOkMs, snap.ok, snap.lastErr);
  tft.fillScreen(C_BLACK);
  tft.drawRect(2, 2, 236, 316, C_DIMCYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.drawString("UNIT INFO", 120, 22, 4);
  tft.drawFastHLine(14, 38, 212, C_DIMCYAN);

  int y = 52; const int dy = 21;
  infoLine(y, "FW", String(FW_VERSION) + "  " + boardName()); y += dy;
  if (g_demo) { infoLine(y, "WIFI", "off (demo mode)", C_AMBER); y += dy; }
  else {
    bool up = WiFi.status() == WL_CONNECTED;
    infoLine(y, "WIFI", up ? WiFi.SSID() + "  " + String(WiFi.RSSI()) + " dBm" : String("not connected"), up ? C_WHITE : C_AMBER); y += dy;
    infoLine(y, "IP", up ? WiFi.localIP().toString() : String("-")); y += dy;
  }
  infoLine(y, "ADS-B", adsbFeedHost()); y += dy;
  String st = snap.lastOkMs ? String(snap.n) + " aircraft, " + ago(snap.lastOkMs) : String("no data yet");
  if (!snap.ok && snap.lastErr) st = "error " + String(snap.lastErr);
  infoLine(y, "", st, snap.ok ? C_GREEN : C_AMBER); y += dy;
  char loc[32]; snprintf(loc, sizeof loc, "%.3f%c %.3f%c", fabsf(g_set.lat), g_set.lat >= 0 ? 'N' : 'S', fabsf(g_set.lon), g_set.lon >= 0 ? 'E' : 'W');
  infoLine(y, "HOME", loc); y += dy;
#if WX_FEATURES
  WxInfo w; wxGetInfo(w);
  if (!w.radarOn) infoLine(y, "WX", "radar off", C_GRAY);
  else if (g_demo) infoLine(y, "WX", "simulated", C_AMBER);
  else if (w.radarOkMs) infoLine(y, "WX", "ECCC " + ago(w.radarOkMs), C_GREEN);
  else infoLine(y, "WX", w.radarErr ? "error " + String(w.radarErr) : String("waiting"), C_AMBER);
  y += dy;
  if (!w.alertsOn) infoLine(y, "NWS", "alerts off", C_GRAY);
  else if (g_demo) infoLine(y, "NWS", "simulated", C_AMBER);
  else if (w.alertOkMs) infoLine(y, "NWS", String(w.nAlerts) + " active, " + ago(w.alertOkMs), C_GREEN);
  else infoLine(y, "NWS", w.alertErr ? "error " + String(w.alertErr) : String("waiting"), C_AMBER);
  y += dy;
#endif
#if RWY_FEATURES
  if (!g_set.rwy) infoLine(y, "RWY", "off", C_GRAY);
  else { int n; rwyNearby(g_set.lat, g_set.lon, n); infoLine(y, "RWY", String(n) + " within " + String(RWY_RADIUS_NM) + " NM"); }
  y += dy;
#endif
  uint32_t up = millis() / 1000;
  char ut[24]; snprintf(ut, sizeof ut, "%lud %luh %lum", (unsigned long)(up / 86400), (unsigned long)(up / 3600 % 24), (unsigned long)(up / 60 % 60));
  infoLine(y, "UP", ut); y += dy;
  infoLine(y, "MEM", String(ESP.getFreeHeap() / 1024) + " KB free" +
#if BOARD_WS35
           ", PSRAM " + String(ESP.getFreePsram() / 1024) + " KB"
#else
           ""
#endif
           , C_GRAY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIMCYAN, C_BLACK);
  tft.drawString("TAP TO GO BACK", 120, 304, 1);
}

static void showInfo() {
  int x, y;
  uint32_t t0 = millis();
  while (boardReadTouch(x, y, nullptr, nullptr) && millis() - t0 < 3000) delay(20);
  drawInfo();
  for (;;) {
    if (boardReadTouch(x, y, nullptr, nullptr)) break;
    if (millis() - t0 > 60000) break;
    delay(30);
  }
  t0 = millis();
  while (boardReadTouch(x, y, nullptr, nullptr) && millis() - t0 < 3000) delay(20);
}

// ---------- the menu ----------
MenuResult menuRun() {
#if BOARD_WS35
  int bright = g_set.bright;
#else
  int bright = 100;
#endif
#if WX_FEATURES
  int wx = g_set.wx, al = g_set.alerts;
#else
  int wx = 0, al = 0;
#endif
  S = { g_set.mode, nearestRange(g_set.rangeNm), g_set.sweep, ((g_set.heading % 360) + 360) % 360,
        bright, g_demo ? 1 : 0, wx, al
#if RWY_FEATURES
        , g_set.rwy
#endif
      };
  drawAll();
  Serial.println("[menu] open");

  int x, y;
  uint32_t w0 = millis();                                       // the finger that opened it
  while (boardReadTouch(x, y, nullptr, nullptr) && millis() - w0 < 3000) delay(20);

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
#if WX_FEATURES
      else if (choice(R_WX, 0, 2).hit(px, py))     { S.wx = 0; drawRow(R_WX); }
      else if (choice(R_WX, 1, 2).hit(px, py))     { S.wx = 1; drawRow(R_WX); }
      else if (choice(R_ALERTS, 0, 2).hit(px, py)) { S.alerts = 0; drawRow(R_ALERTS); }
      else if (choice(R_ALERTS, 1, 2).hit(px, py)) { S.alerts = 1; drawRow(R_ALERTS); }
#endif
#if RWY_FEATURES
      else if (choice(R_RWY, 0, 2).hit(px, py))    { S.rwy = 0; drawRow(R_RWY); }
      else if (choice(R_RWY, 1, 2).hit(px, py))    { S.rwy = 1; drawRow(R_RWY); }
#endif
      else if (B_INFO.hit(px, py))                 { showInfo(); drawAll(); lastTouch = millis(); }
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
