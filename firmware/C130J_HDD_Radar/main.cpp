// =====================================================================
//  C-130J HDD-style ADS-B traffic display  -  holiday edition
//  ESP32-2432S024R / ESP32-2432S024C / ESP32-2432S028R - auto-detected at boot
//
//  Boot:   CMDU-style power-up page. Hold the screen there ~2 s for setup.
//  Setup:  WiFi network "C130J-HDD-SETUP" -> 192.168.4.1 (WiFi + location).
//          Tap the screen to skip -> DEMO mode (simulated traffic, no WiFi),
//          remembered until someone holds the screen at boot again.
//  Run:    Tap the heading box for Santa. Tap anywhere else: screen "shatters"
//          and power-cycles itself 5 s later. 3.5": hold 2 s for the settings menu.
// =====================================================================
#include <SPI.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include "app.h"
#include "adsb.h"
#include "hdd_display.h"
#include "shatter.h"
#include "boot_screen.h"
#include "festive.h"
#include "board.h"
#include "updater.h"
#if WX_FEATURES
#include "wx.h"
#endif
#if DEVICE_MENU
#include "menu.h"
#if SND_FEATURES
#include "snd.h"
#endif
#endif

#if !BOARD_WS35
TFT_eSPI    tft;
TFT_eSprite spr(&tft);
#endif
Settings    g_set;
bool        g_demo = false;
uint32_t    g_frameMs = 0;
uint8_t     g_pass = 0;

static TrafficSnapshot snap;
static bool            touchArmed = false;
static bool            s_netProven = false;   // internet reached this boot (confirms a fresh update)
#if DEVICE_MENU
static bool     s_pressing = false;            // finger down on the radar
static uint32_t s_pressMs = 0;
static int      s_pressX = 0, s_pressY = 0;
static float    s_holdFrac = 0;                // progress toward opening the menu
static bool     s_needRelease = false;         // after the menu: ignore touch until the finger lifts
#endif

// ---------- settings ----------
static void loadSettings() {
  Preferences p;
  p.begin("hdd", true);
  g_set.lat       = p.getFloat("lat", DEFAULT_LAT);
  g_set.lon       = p.getFloat("lon", DEFAULT_LON);
  g_set.heading   = p.getInt("hdg", DEFAULT_HEADING);
  g_set.rangeNm   = p.getInt("rng", DEFAULT_RANGE_NM);
  g_set.fieldElev = p.getInt("elev", DEFAULT_FIELD_ELEV);
  g_set.mode      = p.getInt("mode", DEFAULT_MODE);
  g_set.sweep     = p.getInt("swp", SWEEP_STYLE);
  g_set.feed      = p.getString("feed", DEFAULT_FEED);
  g_set.demo      = p.getBool("demo", false);
  g_set.autoUpd   = p.getBool("upd", true);
#if BOARD_WS35
  g_set.bright    = p.getUChar("bri", 100);
  g_set.wx        = p.getBool("wx", true);
  g_set.alerts    = true;                  // alerts and runways are always on
  g_set.rwy       = true;
  g_set.milOnly   = p.getBool("mil", false);
  g_set.wxTor     = p.getBool("wtor", true);
  g_set.wxSvr     = p.getBool("wsvr", true);
  g_set.wxFfw     = p.getBool("wffw", true);
  g_set.wxWatch   = p.getBool("wwch", true);
  g_set.alertAll  = p.getBool("wall", true);
  g_set.sndWarn   = p.getBool("sndw", true);
  g_set.sndChime  = p.getBool("sndc", true);
#endif
  p.end();
}

static void saveSettings() {
  Preferences p;
  p.begin("hdd", false);
  p.putFloat("lat", g_set.lat);
  p.putFloat("lon", g_set.lon);
  p.putInt("hdg", g_set.heading);
  p.putInt("rng", g_set.rangeNm);
  p.putInt("elev", g_set.fieldElev);
  p.putInt("mode", g_set.mode);
  p.putInt("swp", g_set.sweep);
  p.putString("feed", g_set.feed);
  p.putBool("demo", g_set.demo);
  p.putBool("upd", g_set.autoUpd);
#if BOARD_WS35
  p.putUChar("bri", g_set.bright);
  p.putBool("wx", g_set.wx);
  p.putBool("mil", g_set.milOnly);
  p.putBool("wtor", g_set.wxTor);  p.putBool("wsvr", g_set.wxSvr);  p.putBool("wffw", g_set.wxFfw);
  p.putBool("wwch", g_set.wxWatch); p.putBool("wall", g_set.alertAll);
  p.putBool("sndw", g_set.sndWarn); p.putBool("sndc", g_set.sndChime);
#endif
  p.end();
  Serial.println("[cfg] settings saved");
}

// ---------- touch ----------
static bool readTouch(int& sx, int& sy) {
  uint16_t rx, ry;
  if (!boardReadTouch(sx, sy, &rx, &ry)) return false;
  if (TOUCH_DEBUG && touchArmed) Serial.printf("[touch] raw x=%u y=%u -> %d,%d\n", rx, ry, sx, sy);
  return true;
}

static bool touched() { int x, y; return readTouch(x, y); }

// ---------- boot ----------
// Power-up page. Returns true if the screen was held ~2 s to force setup.
// Hold ~2 s (cyan bar fills) = settings. Keep holding to ~6 s (amber bar fills)
// = touch calibration too. Returns 0 none, 1 settings, 2 settings + calibration.
static int bootSplash() {
  cmduDrawStatic();
  uint32_t start = millis(), held = 0;
  bool armed = false;                  // past 2 s: settings chosen
  while (millis() - start < BOOT_SCREEN_MS || held) {
    cmduAnimateFrame(millis() - start);
    if (touched()) {
      if (!held) held = millis();
      uint32_t h = millis() - held;
      if (h < 2000) cmduHoldBar(h / 2000.0f, C_CYAN);
      else {
        armed = true;
        bool cal = g_board != BOARD_24C;              // capacitive needs no calibration
        if (!cal) return 1;
        cmduHoldBar((h - 2000) / 4000.0f, C_AMBER);
        if (h >= 6000) return 2;
      }
    } else if (held) {
      if (armed) return 1;             // let go between 2 and 6 s
      held = 0;
      cmduHoldBar(0);
    }
    delay(20);
  }
  return armed ? 1 : 0;
}

// ---------- factory reset ----------
// Erases everything this firmware stores (location and display settings, demo
// choice, touch calibration) plus the saved WiFi, then restarts as a new unit.
static void factoryReset(WiFiManager* wm) {
  Serial.println("[cfg] FACTORY RESET");
  Preferences p;
  p.begin("hdd", false);
  p.clear();
  p.end();
  p.begin("upd", false);                // forget "skip this update" choices
  p.remove("skip");
  p.end();
  if (wm) wm->resetSettings();          // forget the WiFi network and password
  else    WiFi.disconnect(true, true);
  hddMessage("RESET", "Factory settings restored", "Restarting...");
  delay(1500);
  ESP.restart();
}

static const char RESET_MENU_HTML[] =
  "<form action='/factoryreset' method='get'><button class='D'>Factory reset</button></form><br/>";
static const char RESET_CONFIRM_HTML[] =
  "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>Factory reset</title><style>body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 12px}"
  "button{width:100%;padding:12px;font-size:16px;border:0;border-radius:4px;color:#fff;background:#dc3630}"
  "a{display:block;text-align:center;margin-top:16px}</style></head><body>"
  "<h2>Factory reset</h2><p>This erases the saved WiFi, your location and display settings, demo mode and the "
  "touch calibration, then restarts the display like a brand-new unit.</p>"
  "<form action='/factoryreset_do' method='post'><button>Erase everything and restart</button></form>"
  "<a href='/'>Cancel</a></body></html>";
static const char RESET_DONE_HTML[] =
  "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'></head>"
  "<body style='font-family:sans-serif;text-align:center;margin-top:40px'><h2>Erased</h2>"
  "<p>The display is restarting. Its setup network will reappear in a few seconds.</p></body></html>";

// ---------- WiFi setup ----------
static void drawSetupScreen() {
  tft.fillScreen(C_BLACK);
  tft.drawRect(3, 3, 234, 314, C_GRAY);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(C_GREEN, C_BLACK);
  tft.drawString("WIFI SETUP", 120, 18, 4);

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString("1. On a phone, join WiFi:", 12, 60, 2);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.drawString(AP_NAME, 28, 78, 2);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString("2. The setup page opens", 12, 102, 2);
  tft.drawString("   (or browse to 192.168.4.1)", 12, 120, 2);
  tft.drawString("3. Pick your home WiFi,", 12, 144, 2);
  tft.drawString("   enter location, Save", 12, 162, 2);

  tft.drawRect(14, 198, 212, 66, C_AMBER);
  tft.drawRect(15, 199, 210, 64, C_AMBER);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_AMBER, C_BLACK);
  tft.drawString("NO WIFI?", 120, 216, 4);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString("Tap screen for DEMO mode", 120, 246, 2);
}

static void drawCountdown(int secs) {
  char b[40];
  snprintf(b, sizeof(b), "  Demo mode in %d:%02d  ", secs / 60, secs % 60);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_GRAY, C_BLACK);
  tft.drawString(b, 120, 292, 2);
}

// Returns true if connected. On false the caller runs DEMO mode.
static bool wifiSetup(bool forcePortal) {
  WiFi.mode(WIFI_STA);
  WiFiManager wm;

  char bLat[16], bLon[16], bHdg[8], bRng[8], bElev[8], bMode[4], bSwp[4], bUpd[4], bFeed[200];
  snprintf(bLat, sizeof(bLat), "%.5f", g_set.lat);
  snprintf(bLon, sizeof(bLon), "%.5f", g_set.lon);
  snprintf(bHdg, sizeof(bHdg), "%d", g_set.heading);
  snprintf(bRng, sizeof(bRng), "%d", g_set.rangeNm);
  snprintf(bElev, sizeof(bElev), "%d", g_set.fieldElev);
  snprintf(bMode, sizeof(bMode), "%d", g_set.mode);
  snprintf(bSwp, sizeof(bSwp), "%d", g_set.sweep);
  snprintf(bUpd, sizeof(bUpd), "%d", g_set.autoUpd ? 1 : 0);
  strlcpy(bFeed, g_set.feed.c_str(), sizeof(bFeed));

  WiFiManagerParameter hdr("<hr><h3>Radar settings</h3><p>Starts at Little Rock AFB. Tip: get your own latitude/longitude "
                           "by long-pressing your house in Google Maps.</p>");
  WiFiManagerParameter pLat("lat", "Latitude (decimal degrees)", bLat, 15);
  WiFiManagerParameter pLon("lon", "Longitude (decimal degrees, west is negative)", bLon, 15);
  WiFiManagerParameter pHdg("hdg", "Display heading: direction at the top of the screen (0-359)", bHdg, 7);
  WiFiManagerParameter pRng("rng", "Range of outer ring, NM (2-160)", bRng, 7);
  WiFiManagerParameter pElev("elev", "Ground elevation, ft MSL", bElev, 7);
  WiFiManagerParameter pMode("mode", "Format: 0 = ARC, 1 = ROSE", bMode, 3);
  WiFiManagerParameter pSwp("swp", "Radar scan (ARC format): 0 = off, 1 = sweep line, 2 = scan marker", bSwp, 3);
  WiFiManagerParameter pUpd("upd", "Software updates at power-up: 1 = on, 0 = off", bUpd, 3);
  WiFiManagerParameter pFeed("feed", "ADS-B JSON URL (%LAT% %LON% %RAD% are filled in)", bFeed, 199);
  wm.addParameter(&hdr);
  wm.addParameter(&pLat);  wm.addParameter(&pLon);
  wm.addParameter(&pHdg);  wm.addParameter(&pRng);
  wm.addParameter(&pElev); wm.addParameter(&pMode);
  wm.addParameter(&pSwp);
  wm.addParameter(&pUpd);
  wm.addParameter(&pFeed);

  wm.setTitle("C-130J HDD Radar " FW_VERSION);
  std::vector<const char*> menu = { "wifi", "info", "update", "custom" };   // "update" = upload a new .bin (needs the OTA partition scheme)
  wm.setMenu(menu);
  wm.setCustomMenuHTML(RESET_MENU_HTML);
  WiFiManager* wmp = &wm;
  wm.setWebServerCallback([wmp]() {
    wmp->server->on("/factoryreset", HTTP_GET, [wmp]() {
      wmp->server->send(200, "text/html", RESET_CONFIRM_HTML);
    });
    wmp->server->on("/factoryreset_do", HTTP_POST, [wmp]() {
      wmp->server->send(200, "text/html", RESET_DONE_HTML);
      delay(800);                        // let the page reach the phone
      factoryReset(wmp);
    });
  });
  // Settings saved on the setup page. If WiFi doesn't come up right after the
  // save (e.g. only the radar settings were changed), we reboot below instead
  // of sitting on the setup screen; the reboot reconnects with the stored WiFi.
  static volatile bool s_portalSaved;
  s_portalSaved = false;
  wm.setSaveParamsCallback([]() { s_portalSaved = true; });
  wm.setConnectTimeout(20);
  wm.setConfigPortalBlocking(false);
  wm.setAPCallback([](WiFiManager*) { drawSetupScreen(); });

  hddMessage("WIFI", "Connecting...", nullptr);
  bool ok = forcePortal ? wm.startConfigPortal(AP_NAME) : wm.autoConnect(AP_NAME);

  bool skipped = false, saved = false;
  if (!ok) {                                   // portal is up: wait for save, tap, or timeout
    while (touched()) delay(20);               // let go of the boot-hold first
    uint32_t start = millis();
    int lastShown = -1;
    for (;;) {
      if (wm.process() || WiFi.status() == WL_CONNECTED) { ok = true; break; }
      if (s_portalSaved) { saved = true; delay(1500); break; }   // page has had its reply
      if (touched()) { skipped = true; break; }
      int left = PORTAL_TIMEOUT_S - (int)((millis() - start) / 1000);
      if (left < 0) break;
      if (left != lastShown) { drawCountdown(left); lastShown = left; }
      delay(10);
    }
    if (wm.getConfigPortalActive()) wm.stopConfigPortal();
  }

  // Store any changed settings (unchanged if the portal never ran)
  Settings n = g_set;
  n.lat       = atof(pLat.getValue());
  n.lon       = atof(pLon.getValue());
  n.heading   = ((atoi(pHdg.getValue()) % 360) + 360) % 360;
  n.rangeNm   = constrain(atoi(pRng.getValue()), 2, 160);
  n.fieldElev = atoi(pElev.getValue());
  n.mode      = atoi(pMode.getValue()) ? 1 : 0;
  n.sweep     = constrain(atoi(pSwp.getValue()), 0, 2);
  n.autoUpd   = atoi(pUpd.getValue()) != 0;
  n.feed      = String(pFeed.getValue());
  n.feed.trim();
  if (n.feed.length() < 8) n.feed = DEFAULT_FEED;
  if (n.lat == 0 && n.lon == 0) { n.lat = g_set.lat; n.lon = g_set.lon; }
  n.demo = (ok || saved) ? false : (skipped ? true : g_set.demo);   // a tap-to-skip is remembered

  bool changed = n.lat != g_set.lat || n.lon != g_set.lon || n.heading != g_set.heading ||
                 n.rangeNm != g_set.rangeNm || n.fieldElev != g_set.fieldElev ||
                 n.mode != g_set.mode || n.sweep != g_set.sweep || n.autoUpd != g_set.autoUpd || n.feed != g_set.feed || n.demo != g_set.demo;
  if (changed) { g_set = n; saveSettings(); }

  if (saved && WiFi.status() != WL_CONNECTED) {
    Serial.println("[wifi] settings saved, restarting to connect");
    hddMessage("SAVED", "Restarting...", nullptr);
    delay(1500);
    ESP.restart();
  }

  if (ok) Serial.printf("[wifi] connected, IP %s\n", WiFi.localIP().toString().c_str());
  else    Serial.println(skipped ? "[wifi] skipped -> demo" : "[wifi] timed out -> demo (this boot)");
  return ok;
}

// ---------- Arduino ----------
const char* g_resetWhy = "?";             // why the unit last restarted (INFO page)

void setup() {
  Serial.begin(115200);
  {
    static const char* why[] = { "unknown", "power-on", "external", "software", "PANIC (crash)", "interrupt watchdog",
                                 "task watchdog", "other watchdog", "deep sleep", "brownout (power dip)", "SDIO" };
    int r = (int)esp_reset_reason();
    g_resetWhy = r >= 0 && r < 11 ? why[r] : "?";
    Serial.printf("\n[boot] reset reason: %s\n", g_resetWhy);
  }
  boardDetect();                      // before tft.init(): which CYD is this? backlight on
  tft.init();
  tft.setRotation(0);                 // portrait
  boardPanelSetup();                  // ILI9341 or ST7789, inversion, touch bus
  tft.fillScreen(C_BLACK);

  // Half-height frame buffer (two passes per frame) leaves room for HTTPS.
  spr.setColorDepth(8);
  if (!spr.createSprite(240, BUF_H)) {
    hddMessage("ERROR", "Frame buffer alloc failed", nullptr);
    for (;;) delay(1000);
  }

  loadSettings();
#if BOARD_WS35
  boardSetBrightness(g_set.bright);
#endif
  updaterBootInit();
  int hold = bootSplash();
  bool force = hold > 0;
#if DEVICE_MENU
  if (menuTakePortalRequest()) force = true;       // "WIFI SETUP" chosen in the on-device menu
#endif
  // Resistive panels: calibrate on first boot, or after a long (~6 s) hold at boot.
  if (boardNeedsCalibration() || hold == 2) {
    boardCalibrate();
    cmduDrawStatic();                    // back to the power-up page look
    if (boardTouchFault() || boardTouchAdjusted()) force = false;   // that "hold" was the panel, not a person
  }

  if (g_set.demo && !force) g_demo = true;          // remembered "no WiFi" choice
  else                      g_demo = !wifiSetup(force);

  if (g_demo) WiFi.mode(WIFI_OFF);
  else        configTzTime(TZ_STRING, "pool.ntp.org", "time.google.com");

  // One update check per power-up (may install and restart from in here).
  if (!g_demo && g_set.autoUpd) s_netProven = updaterCheck();

  hddBegin();
  adsbStart();
#if SND_FEATURES
  sndBegin();
#endif
#if WX_FEATURES
  wxStart();
#endif
  Serial.printf("[boot] v" FW_VERSION " %s, %s, free heap %u, largest block %u\n", boardName(), g_demo ? "DEMO" : "LIVE",
                ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  if (shatterActive()) {
    shatterUpdate();
    return;
  }

#if DEVICE_MENU
  // Quick tap: Santa (top band) or crack. Hold MENU_HOLD_MS: on-device menu.
  {
    int tx, ty;
    uint32_t tnow = millis();
    bool down = readTouch(tx, ty);
    if (down && s_needRelease) down = false;       // same finger (or a stuck panel) after the menu
    else if (!down) s_needRelease = false;
    if (down) {
      touchArmed = false;
      if (!s_pressing) { s_pressing = true; s_pressMs = tnow; s_pressX = tx; s_pressY = ty; }
      else if (tnow - s_pressMs >= MENU_HOLD_MS) {
        s_pressing = false;
        s_holdFrac = 0;
        if (menuRun() == MENU_SANTA) hddStartSanta();
        s_needRelease = true;
        hddBegin();
        return;
      }
    } else {
      touchArmed = true;
      if (s_pressing) {
        s_pressing = false;
        if (tnow - s_pressMs < TAP_MAX_MS) {
          if (hddInSantaZone(s_pressX, s_pressY)) hddStartSanta();
          else { shatterTrigger(s_pressX, s_pressY); return; }
        }
      }
    }
    s_holdFrac = (s_pressing && tnow - s_pressMs > 350)
                 ? (float)(tnow - s_pressMs - 350) / (MENU_HOLD_MS - 350) : 0.0f;
  }
#else
  int tx, ty;
  if (readTouch(tx, ty)) {
    if (touchArmed) {
      touchArmed = false;              // re-arms only after the finger lifts
      if (hddInSantaZone(tx, ty)) {
        hddStartSanta();
      } else {
        shatterTrigger(tx, ty);
        return;
      }
    }
  } else {
    touchArmed = true;
  }
#endif

  static uint32_t lastSec = 0;
  uint32_t now = millis();
  if (now - lastSec > 1000) {
    lastSec = now;
    santaAutoCheck();
    updaterTick(s_netProven || snap.lastOkMs != 0);
  }

  static uint32_t lastFrame = 0;
  if (now - lastFrame < FRAME_MS) return;
  lastFrame = now;

  adsbSnapshot(snap);
  g_frameMs = now;
  for (g_pass = 0; g_pass < 320 / BUF_H; g_pass++) {
    int y0 = g_pass * BUF_H;
    // Draw in screen coordinates: the viewport datum shifts later passes up.
    // (Pass 0 uses no viewport: TFT_eSprite::fillSprite() would memset the
    //  unclipped viewport height and overrun the half-height buffer.)
    if (y0) spr.setViewport(0, -y0, 240, 320, true);
    else    spr.resetViewport();
    hddDraw(snap);
#if DEVICE_MENU
    if (s_holdFrac > 0) menuDrawHoldRing(s_pressX, s_pressY, s_holdFrac);
#endif
    spr.resetViewport();
    spr.pushSprite(0, y0);
  }
  g_pass = 0;
}
