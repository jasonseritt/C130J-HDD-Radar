// Power-up software update. See updater.h for the overview.
#include "updater.h"
#include "app.h"
#include "board.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <Update.h>
#include "esp_ota_ops.h"
#include "mbedtls/pk.h"
#include "mbedtls/md.h"
#include "mbedtls/base64.h"

// Public half of the release signing key. Only firmware described by an
// update.json signed with the matching private key is ever installed.
static const char PUBKEY_PEM[] =
  "-----BEGIN PUBLIC KEY-----\n"
  "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEzGKyIw+wlPel/W54HkTtVyYq8r3u\n"
  "jJUwWAfVUJ9GeJ03/pIRpAiRUcKKkBK4AyNxVDLgQsps3I41qt7xObwY7g==\n"
  "-----END PUBLIC KEY-----\n";

// Keep fresh firmware "on probation" until updaterTick() confirms it, so the
// bootloader can roll back if it crashes or is power-cycled straight away.
// (The core calls this; C linkage so it replaces the core's weak default.)
extern "C" bool verifyRollbackLater() { return true; }

static bool s_confirmed = false;
static const char* NS = "upd";

const char* updaterVersion() { return FW_VERSION; }

// ---------- helpers ----------
static int cmpVersion(const char* a, const char* b) {      // "1.2.10" style
  for (;;) {
    long x = strtol(a, (char**)&a, 10), y = strtol(b, (char**)&b, 10);
    if (x != y) return x < y ? -1 : 1;
    if (*a != '.' && *b != '.') return 0;
    if (*a == '.') a++;
    if (*b == '.') b++;
  }
}

static bool verifySig(const String& msg, const char* sigB64) {
  unsigned char sig[160]; size_t sigLen = 0;
  if (mbedtls_base64_decode(sig, sizeof(sig), &sigLen,
                            (const unsigned char*)sigB64, strlen(sigB64)) != 0) return false;
  unsigned char hash[32];
  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (mbedtls_md(md, (const unsigned char*)msg.c_str(), msg.length(), hash) != 0) return false;
  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  bool ok = mbedtls_pk_parse_public_key(&pk, (const unsigned char*)PUBKEY_PEM, sizeof(PUBKEY_PEM)) == 0 &&
            mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof(hash), sig, sigLen) == 0;
  mbedtls_pk_free(&pk);
  return ok;
}

static void beginHttp(HTTPClient& http, WiFiClientSecure& sc, const String& url) {
  sc.setInsecure();                    // authenticity comes from the signature, not TLS
  http.useHTTP10(false);
  http.setReuse(false);
  http.setConnectTimeout(8000);
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent("C130J-HDD-Radar/" FW_VERSION " (ESP32)");
  http.begin(sc, url);
  http.addHeader("Accept-Encoding", "identity");
}

// ---------- screens (drawn straight to the panel) ----------
static const int BTN_Y = 228, BTN_H = 52;
static const int SKIP_X = 10, INST_X = 125, BTN_W = 105;

static void drawWrapped(const char* s, int y, int maxLines) {
  char line[40]; int n = 0, lines = 0;
  const char* p = s;
  while (*p && lines < maxLines) {
    const char* w = p;                       // next word
    while (*w == ' ') w++;
    const char* e = w;
    while (*e && *e != ' ') e++;
    int wl = e - w;
    if (n && n + 1 + wl > 34) {              // line full
      line[n] = 0; tft.drawString(line, 120, y + lines * 18, 2); lines++; n = 0;
      if (lines >= maxLines) break;
    }
    if (n) line[n++] = ' ';
    for (int i = 0; i < wl && n < 38; i++) line[n++] = w[i];
    p = e;
  }
  if (n && lines < maxLines) { line[n] = 0; tft.drawString(line, 120, y + lines * 18, 2); }
}

static void drawPrompt(const char* newVer, const char* notes) {
  tft.fillScreen(C_BLACK);
  tft.drawRect(2, 2, 236, 316, C_DIMCYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.drawString("SOFTWARE UPDATE", 120, 30, 4);
  tft.drawFastHLine(20, 50, 200, C_DIMCYAN);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_GRAY, C_BLACK);  tft.drawString("INSTALLED", 24, 72, 2);
  tft.setTextColor(C_WHITE, C_BLACK); tft.drawString(FW_VERSION, 130, 72, 2);
  tft.setTextColor(C_GRAY, C_BLACK);  tft.drawString("AVAILABLE", 24, 92, 2);
  tft.setTextColor(C_GREEN, C_BLACK); tft.drawString(newVer, 130, 92, 2);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_WHITE, C_BLACK);
  drawWrapped(notes, 128, 5);

  tft.drawRect(SKIP_X, BTN_Y, BTN_W, BTN_H, C_AMBER);
  tft.drawRect(SKIP_X + 1, BTN_Y + 1, BTN_W - 2, BTN_H - 2, C_AMBER);
  tft.setTextColor(C_AMBER, C_BLACK);
  tft.drawString("SKIP", SKIP_X + BTN_W / 2, BTN_Y + BTN_H / 2, 4);
  tft.fillRect(INST_X, BTN_Y, BTN_W, BTN_H, C_DIMGREEN);
  tft.drawRect(INST_X, BTN_Y, BTN_W, BTN_H, C_GREEN);
  tft.setTextColor(C_WHITE, C_DIMGREEN);
  tft.drawString("INSTALL", INST_X + BTN_W / 2, BTN_Y + BTN_H / 2, 4);
}

static void drawPromptCountdown(int s) {
  char b[40];
  snprintf(b, sizeof(b), "   Installs by itself in %d s   ", s);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_GRAY, C_BLACK);
  tft.drawString(b, 120, 298, 2);
}

static void drawProgressScreen(const char* newVer) {
  tft.fillScreen(C_BLACK);
  tft.drawRect(2, 2, 236, 316, C_DIMCYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_CYAN, C_BLACK);
  tft.drawString("UPDATING", 120, 110, 4);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString(String("Software ") + newVer, 120, 140, 2);
  tft.setTextColor(C_AMBER, C_BLACK);
  tft.drawString("Do not unplug", 120, 220, 2);
  tft.drawRect(20, 170, 200, 16, C_DIMCYAN);
}

static void drawProgress(float f) {
  int w = (int)(196 * constrain(f, 0.0f, 1.0f));
  tft.fillRect(22, 172, w, 12, C_GREEN);
}

static void statusLine(const char* big, const char* small, uint16_t col) {
  tft.fillRect(10, 100, 220, 130, C_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(col, C_BLACK);
  tft.drawString(big, 120, 140, 4);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString(small, 120, 175, 2);
}

// true = install, false = skip
static bool askUser(const char* newVer, const char* notes) {
  drawPrompt(newVer, notes);
  int x, y;
  uint32_t t0 = millis();
  while (boardReadTouch(x, y, nullptr, nullptr) && millis() - t0 < 3000) delay(20);   // finger off first
  uint32_t start = millis();
  int shown = -1;
  for (;;) {
    int left = UPDATE_PROMPT_S - (int)((millis() - start) / 1000);
    if (left <= 0) return true;
    if (left != shown) { drawPromptCountdown(left); shown = left; }
    if (boardReadTouch(x, y, nullptr, nullptr) && y >= BTN_Y - 10 && y <= BTN_Y + BTN_H + 10) {
      bool inst = x >= INST_X - 5;
      while (boardReadTouch(x, y, nullptr, nullptr)) delay(20);
      return inst;
    }
    delay(20);
  }
}

// ---------- install ----------
static bool install(const String& url, uint32_t size, const char* shaHex, const char* newVer) {
  drawProgressScreen(newVer);
  WiFiClientSecure sc;
  HTTPClient http;
  beginHttp(http, sc, url);
  int code = http.GET();
  if (code != 200) {
    Serial.printf("[upd] download HTTP %d\n", code);
    http.end();
    return false;
  }
  int len = http.getSize();
  if (len != (int)size) {
    Serial.printf("[upd] size mismatch %d vs %u\n", len, size);
    http.end();
    return false;
  }
  if (!Update.begin(size, U_FLASH)) {
    Serial.printf("[upd] Update.begin failed: %s\n", Update.errorString());
    http.end();
    return false;
  }
  mbedtls_md_context_t md;
  mbedtls_md_init(&md);
  mbedtls_md_setup(&md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0);
  mbedtls_md_starts(&md);

  WiFiClient* s = http.getStreamPtr();
  static uint8_t buf[2048];
  uint32_t got = 0, lastData = millis();
  float lastDrawn = -1;
  bool ok = true;
  while (got < size) {
    int avail = s->available();
    if (avail <= 0) {
      if (!s->connected() || millis() - lastData > 15000) { ok = false; break; }
      delay(2);
      continue;
    }
    int n = s->readBytes(buf, std::min<uint32_t>(std::min(avail, (int)sizeof(buf)), size - got));
    if (n <= 0) continue;
    lastData = millis();
    mbedtls_md_update(&md, buf, n);
    if (Update.write(buf, n) != (size_t)n) { ok = false; break; }
    got += n;
    float f = (float)got / size;
    if (f - lastDrawn > 0.01f) { drawProgress(f); lastDrawn = f; }
  }
  http.end();
  unsigned char hash[32];
  mbedtls_md_finish(&md, hash);
  mbedtls_md_free(&md);

  char hex[65];
  for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", hash[i]);
  if (!ok || got != size) {
    Serial.printf("[upd] download stopped at %u of %u\n", got, size);
    Update.abort();
    return false;
  }
  if (strcasecmp(hex, shaHex) != 0) {
    Serial.println("[upd] SHA-256 mismatch - not installing");
    Update.abort();
    return false;
  }
  if (!Update.end(true)) {               // only now does the new firmware become bootable
    Serial.printf("[upd] Update.end failed: %s\n", Update.errorString());
    return false;
  }
  return true;
}

// ---------- public ----------
void updaterBootInit() {
  Preferences p;
  p.begin(NS, false);
  String pending = p.getString("pend", "");
  if (pending.length() && pending != FW_VERSION) {
    // We installed `pending`, but we're still the old firmware: it rolled back.
    Serial.printf("[upd] update to %s did not stick - won't offer it again\n", pending.c_str());
    p.putString("bad", pending);
    p.remove("pend");
  }
  p.end();
  Serial.printf("[upd] firmware %s\n", FW_VERSION);
}

bool updaterCheck() {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClientSecure sc;
  HTTPClient http;
  beginHttp(http, sc, UPDATE_URL);
  int code = http.GET();
  if (code != 200) {
    Serial.printf("[upd] check: HTTP %d\n", code);
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();

  JsonDocument m;
  if (deserializeJson(m, body)) { Serial.println("[upd] check: bad JSON"); return false; }
  const char* ver   = m["version"] | "";
  const char* notes = m["notes"]   | "";
  const char* path  = m["url"]     | "";
  uint32_t    size  = m["size"]    | 0;
  const char* sha   = m["sha256"]  | "";
  const char* sig   = m["sig"]     | "";
  if (!ver[0] || !path[0] || !size || strlen(sha) != 64 || !sig[0]) { Serial.println("[upd] check: incomplete"); return false; }

  String msg = String(UPDATE_PRODUCT "|") + ver + "|" + size + "|" + sha;
  if (!verifySig(msg, sig)) { Serial.println("[upd] check: SIGNATURE INVALID - ignoring"); return false; }
  Serial.printf("[upd] latest %s (signed OK)\n", ver);

  if (cmpVersion(ver, FW_VERSION) <= 0) return true;              // up to date
  Preferences p;
  p.begin(NS, true);
  String skip = p.getString("skip", ""), bad = p.getString("bad", "");
  p.end();
  if (skip == ver || bad == ver) { Serial.printf("[upd] %s skipped earlier\n", ver); return true; }
  if (size > UPDATE_MAX_SIZE) { Serial.println("[upd] too big for this unit"); return true; }

  if (!askUser(ver, notes)) {
    p.begin(NS, false); p.putString("skip", ver); p.end();
    Serial.printf("[upd] user skipped %s\n", ver);
    return true;
  }

  String url = path;
  if (!url.startsWith("http")) {                                 // relative to update.json
    String base = UPDATE_URL;
    url = base.substring(0, base.lastIndexOf('/') + 1) + url;
  }
  if (install(url, size, sha, ver)) {
    // Only a complete, verified image counts as installed. If this unit later boots
    // the old firmware with "pend" set, the new one failed to start and rolled back.
    // (Setting it before the download made an unplug mid-download look like a
    // rollback, and that version was never offered again.)
    p.begin(NS, false); p.putString("pend", ver); p.end();
    statusLine("UPDATED", "Restarting...", C_GREEN);
    Serial.printf("[upd] installed %s, restarting\n", ver);
    delay(1500);
    ESP.restart();
  }
  statusLine("UPDATE FAILED", "Will try again next power-up", C_AMBER);
  delay(3000);
  return true;                                                   // the check itself worked
}

void updaterTick(bool netOk) {
  if (s_confirmed) return;
  if (!netOk && millis() < 120000) return;
  s_confirmed = true;
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.printf("[upd] firmware %s confirmed\n", FW_VERSION);
  }
  Preferences p;
  p.begin(NS, false);
  if (p.getString("pend", "") == FW_VERSION) p.remove("pend");
  p.end();
}
