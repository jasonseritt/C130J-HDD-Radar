// One firmware for the 2.4" R, 2.4" C and 2.8" R Cheap Yellow Displays.
//
// Detection (before the display is initialised):
//   1. CST820 answers on I2C 0x15 (SDA 33 / SCL 32)            -> 2.4" C
//   2. An XPT2046 answers on the separate touch bus 25/32/39/33 -> 2.8" R
//      (we read its internal temperature channel: a real chip gives a steady
//       mid-scale value, an empty bus reads 0 or 4095)
//   3. Otherwise                                                -> 2.4" R
//
// Panel: TFT_eSPI is built for ILI9341. The 2.4" R is always ILI9341. On the
// others we read the ILI9341 ID register (0xD3); anything else is treated as an
// ST7789 and gets a software reset + ST7789 init. Drawing commands are the
// same on both chips, so the rest of TFT_eSPI works unchanged.
#include "board.h"
#include <Wire.h>
#include <SPI.h>
#include <Preferences.h>
#if !BOARD_WS35   // 2.4" ornament boards only; the 3.5" board is in board_ws35.cpp

// ---------------------------------------------------------------- calibration
// screen = a * raw + b, per axis; swap = screen X comes from the raw Y channel
struct TouchCal { bool valid; bool swap; float ax, bx, ay, by; };
static TouchCal s_cal = { false, false, 0, 0, 0, 0 };
// Pressure that counts as a touch (2.4" R). Normally TOUCH_Z_THRESHOLD; a panel
// that rests "half-pressed" gets its own value, learned during calibration.
static uint16_t s_zThresh = TOUCH_Z_THRESHOLD;
static bool     s_zLearned = false;

static void calLoad() {
  Preferences p; p.begin("hdd", true);
  s_cal.valid = p.getBool("tc_ok", false);
  s_cal.swap  = p.getBool("tc_sw", false);
  s_cal.ax = p.getFloat("tc_ax", 0); s_cal.bx = p.getFloat("tc_bx", 0);
  s_cal.ay = p.getFloat("tc_ay", 0); s_cal.by = p.getFloat("tc_by", 0);
  s_zThresh = p.getUShort("tc_z", TOUCH_Z_THRESHOLD);
  p.end();
  if (s_zThresh != TOUCH_Z_THRESHOLD) Serial.printf("[touch] panel pressure threshold %u (learned)\n", s_zThresh);
}

static void calSave() {
  Preferences p; p.begin("hdd", false);
  p.putBool("tc_ok", s_cal.valid); p.putBool("tc_sw", s_cal.swap);
  p.putFloat("tc_ax", s_cal.ax); p.putFloat("tc_bx", s_cal.bx);
  p.putFloat("tc_ay", s_cal.ay); p.putFloat("tc_by", s_cal.by);
  p.end();
}

BoardType g_board     = BOARD_24R;
PanelType g_panelType = PANEL_ILI9341;
int       g_blPin     = 27;

// 2.8" touch bus
static const int T28_CLK = 25, T28_MOSI = 32, T28_MISO = 39, T28_CS = 33;
static SPIClass* s_touchSpi = nullptr;

// ---------------------------------------------------------------- detection
static bool probeCst820() {
  pinMode(CAP_RST, OUTPUT);
  digitalWrite(CAP_RST, LOW);  delay(10);
  digitalWrite(CAP_RST, HIGH); delay(60);        // CST8xx ACKs right after reset, may sleep later
  Wire.begin(CAP_SDA, CAP_SCL, 400000);
  bool found = false;
  for (int i = 0; i < 3 && !found; i++) {
    Wire.beginTransmission(CAP_ADDR);
    found = (Wire.endTransmission() == 0);
    if (!found) delay(10);
  }
  if (!found) {
    Wire.end();
    pinMode(CAP_RST, INPUT);
    pinMode(CAP_SDA, INPUT);
    pinMode(CAP_SCL, INPUT);
  }
  return found;
}

// Bit-banged XPT2046 conversion on the 2.8" touch pins (no SPI peripheral needed).
static uint16_t xptBitbang(uint8_t cmd) {
  digitalWrite(T28_CS, LOW);
  delayMicroseconds(2);
  for (int b = 7; b >= 0; b--) {
    digitalWrite(T28_MOSI, (cmd >> b) & 1);
    delayMicroseconds(2);
    digitalWrite(T28_CLK, HIGH); delayMicroseconds(2);
    digitalWrite(T28_CLK, LOW);
  }
  digitalWrite(T28_MOSI, LOW);
  delayMicroseconds(20);                         // conversion time
  uint16_t v = 0;
  for (int i = 0; i < 16; i++) {
    digitalWrite(T28_CLK, HIGH); delayMicroseconds(2);
    v = (v << 1) | digitalRead(T28_MISO);
    digitalWrite(T28_CLK, LOW);  delayMicroseconds(2);
  }
  digitalWrite(T28_CS, HIGH);
  return (v >> 3) & 0x0FFF;
}

static bool probeXpt28() {
  pinMode(T28_CS, OUTPUT);   digitalWrite(T28_CS, HIGH);
  pinMode(T28_CLK, OUTPUT);  digitalWrite(T28_CLK, LOW);
  pinMode(T28_MOSI, OUTPUT); digitalWrite(T28_MOSI, LOW);
  pinMode(T28_MISO, INPUT);
  delay(2);
  xptBitbang(0x87); xptBitbang(0x87);            // TEMP0, ref on - let the reference settle
  uint16_t lo = 4095, hi = 0;
  for (int i = 0; i < 4; i++) {
    uint16_t v = xptBitbang(0x87);
    lo = min(lo, v); hi = max(hi, v);
  }
  xptBitbang(0x80);                              // power the ADC back down
  Serial.printf("[board] 2.8\" touch probe: %u..%u\n", lo, hi);
  bool found = lo > 250 && hi < 3000 && (hi - lo) < 200;
  if (!found) {
    pinMode(T28_CLK, INPUT);
    pinMode(T28_MOSI, INPUT);
    pinMode(T28_CS, INPUT);
  }
  return found;
}

void boardDetect() {
  if      (FORCE_BOARD == 1) g_board = BOARD_24R;
  else if (FORCE_BOARD == 2) g_board = BOARD_24C;
  else if (FORCE_BOARD == 3) g_board = BOARD_28R;
  else if (probeCst820())    g_board = BOARD_24C;
  else if (probeXpt28())     g_board = BOARD_28R;
  else                       g_board = BOARD_24R;
  if (g_board == BOARD_24C && FORCE_BOARD == 2) probeCst820();   // still need I2C up

  g_blPin = (g_board == BOARD_28R) ? BL_PIN_28 : BL_PIN_24;
  pinMode(g_blPin, OUTPUT);
  digitalWrite(g_blPin, HIGH);
  if (g_board == BOARD_24R) {               // some 024R revisions use GPIO21 - drive both
    pinMode(BL_PIN_28, OUTPUT);             // (not on the C board: 21 is its touch INT)
    digitalWrite(BL_PIN_28, HIGH);
  }
  Serial.printf("[board] detected %s, backlight GPIO%d\n", boardName(), g_blPin);
}

void boardBacklight(bool on) {
  digitalWrite(g_blPin, on ? HIGH : LOW);
  if (g_board == BOARD_24R) digitalWrite(BL_PIN_28, on ? HIGH : LOW);
}

// ---------------------------------------------------------------- panel
static void st7789Init() {
  tft.writecommand(0x01); delay(150);            // SWRESET - clears the ILI9341 init
  tft.writecommand(0x11); delay(120);            // SLPOUT
  tft.writecommand(0x3A); tft.writedata(0x55);   // 16-bit colour
  tft.writecommand(0x36); tft.writedata(ST7789_MADCTL);
  tft.writecommand(ST7789_INVERT ? 0x21 : 0x20); // INVON for IPS panels
  tft.writecommand(0x13); delay(10);             // NORON
  tft.writecommand(0x29); delay(20);             // DISPON
}

void boardPanelSetup() {
  if (FORCE_PANEL == 1)            g_panelType = PANEL_ILI9341;
  else if (FORCE_PANEL == 2)       g_panelType = PANEL_ST7789;
  else if (g_board == BOARD_24R)   g_panelType = PANEL_ILI9341;
  else {
    uint8_t id2 = tft.readcommand8(0xD3, 2);
    uint8_t id3 = tft.readcommand8(0xD3, 3);
    Serial.printf("[board] panel ID4 read: %02X %02X\n", id2, id3);
    g_panelType = (id2 == 0x93 && id3 == 0x41) ? PANEL_ILI9341 : PANEL_ST7789;
  }
  if (g_panelType == PANEL_ST7789) st7789Init();
  else tft.invertDisplay(g_board == BOARD_28R ? INVERT_28 : INVERT_24);
  Serial.printf("[board] panel: %s\n", g_panelType == PANEL_ST7789 ? "ST7789" : "ILI9341");

  // tft.init() drives TOUCH_CS (GPIO33) as an output. On the C board that pin
  // is I2C SDA; on the 2.8" it's the touch chip-select on a separate bus.
  calLoad();
  if (s_cal.valid) Serial.printf("[touch] calibration loaded (swap=%d)\n", s_cal.swap);
  if (g_board == BOARD_24C) {
    Wire.end();
    Wire.begin(CAP_SDA, CAP_SCL, 400000);
    Wire.beginTransmission(CAP_ADDR);            // keep the controller awake
    Wire.write(0xFE); Wire.write(0x01);          // DisAutoSleep
    Wire.endTransmission();
  } else if (g_board == BOARD_28R) {
    s_touchSpi = new SPIClass(VSPI);
    s_touchSpi->begin(T28_CLK, T28_MISO, T28_MOSI, T28_CS);
    pinMode(T28_CS, OUTPUT);
    digitalWrite(T28_CS, HIGH);
  }
}

// ---------------------------------------------------------------- touch
static bool readCst820(uint16_t& rx, uint16_t& ry) {
  Wire.beginTransmission(CAP_ADDR);
  Wire.write(0x01);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)CAP_ADDR, 6) != 6) return false;
  uint8_t b[6];
  for (int i = 0; i < 6; i++) b[i] = Wire.read();
  if (b[1] == 0) return false;                   // no finger
  rx = ((b[2] & 0x0F) << 8) | b[3];
  ry = ((b[4] & 0x0F) << 8) | b[5];
  return true;
}

static int16_t mid3(int16_t a, int16_t b, int16_t c) {   // average of the closest two
  int16_t dab = abs(a - b), dac = abs(a - c), dbc = abs(b - c);
  if (dab <= dac && dab <= dbc) return (a + b) / 2;
  if (dac <= dab && dac <= dbc) return (a + c) / 2;
  return (b + c) / 2;
}

static bool readXpt28(uint16_t& rx, uint16_t& ry) {
  // Same sequence as Paul Stoffregen's XPT2046_Touchscreen: each transfer
  // returns the result of the previous command.
  s_touchSpi->beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(T28_CS, LOW);
  s_touchSpi->transfer(0xB1);                                 // Z1
  int16_t z1 = s_touchSpi->transfer16(0xC1) >> 3;             // Z2
  int z = z1 + 4095;
  int16_t z2 = s_touchSpi->transfer16(0x91) >> 3;             // X
  z -= z2;
  int16_t d[6] = {0};
  if (z >= T28_Z_THRESHOLD) {
    s_touchSpi->transfer16(0x91);                             // first X is noisy
    d[0] = s_touchSpi->transfer16(0xD1) >> 3;
    d[1] = s_touchSpi->transfer16(0x91) >> 3;
    d[2] = s_touchSpi->transfer16(0xD1) >> 3;
    d[3] = s_touchSpi->transfer16(0x91) >> 3;
  }
  d[4] = s_touchSpi->transfer16(0xD0) >> 3;                   // last Y, power down
  d[5] = s_touchSpi->transfer16(0) >> 3;
  digitalWrite(T28_CS, HIGH);
  s_touchSpi->endTransaction();
  if (z < T28_Z_THRESHOLD) return false;
  rx = mid3(d[0], d[2], d[4]);
  ry = mid3(d[1], d[3], d[5]);
  return true;
}

static long mapClamp(long v, long a, long b, long w) {
  return constrain(map(v, a, b, 0, w - 1), 0L, w - 1);
}

static uint16_t s_lastZ = 0;        // pressure from the last touch check, read the same way the threshold sees it

static bool readResistiveRaw(uint16_t& rx, uint16_t& ry) {
  if (g_board == BOARD_28R) return readXpt28(rx, ry);
  if (tft.getTouchRawZ() < s_zThresh) return false;
  delay(2);
  uint16_t z = tft.getTouchRawZ();                     // debounce noise
  if (z < s_zThresh) return false;
  s_lastZ = z;                                         // (Z read after X/Y reads lower, so keep this one)
  tft.getTouchRaw(&rx, &ry);
  return true;
}

static bool s_touchFault = false;   // panel reads "pressed" non-stop: ignore it
bool boardTouchFault() { return s_touchFault; }
bool boardTouchAdjusted() { return s_zLearned; }

bool boardReadTouch(int& sx, int& sy, uint16_t* rawX, uint16_t* rawY) {
  if (s_touchFault) return false;
  long x, y;
  uint16_t rx = 0, ry = 0;
  if (g_board == BOARD_24C) {
    if (!readCst820(rx, ry)) return false;
    long a = rx, b = ry;
    if (CAP_SWAP_XY) { long t = a; a = b; b = t; }
    x = a; y = b;
    if (CAP_INVERT_X) x = 239 - x;
    if (CAP_INVERT_Y) y = 319 - y;
  } else if (s_cal.valid) {
    if (!readResistiveRaw(rx, ry)) return false;
    float u = s_cal.swap ? ry : rx, v = s_cal.swap ? rx : ry;
    x = lroundf(s_cal.ax * u + s_cal.bx);
    y = lroundf(s_cal.ay * v + s_cal.by);
  } else if (g_board == BOARD_28R) {
    if (!readXpt28(rx, ry)) return false;
    long a = rx, b = ry;
    if (T28_SWAP_XY) { long t = a; a = b; b = t; }
    x = mapClamp(a, T28_RAW_X_MIN, T28_RAW_X_MAX, 240);
    y = mapClamp(b, T28_RAW_Y_MIN, T28_RAW_Y_MAX, 320);
    if (T28_INVERT_X) x = 239 - x;
    if (T28_INVERT_Y) y = 319 - y;
  } else {
    if (tft.getTouchRawZ() < s_zThresh) return false;
    delay(2);
    if (tft.getTouchRawZ() < s_zThresh) return false;   // debounce noise
    tft.getTouchRaw(&rx, &ry);
    long a = rx, b = ry;
    if (TOUCH_SWAP_XY) { long t = a; a = b; b = t; }
    x = mapClamp(a, TOUCH_RAW_X_MIN, TOUCH_RAW_X_MAX, 240);
    y = mapClamp(b, TOUCH_RAW_Y_MIN, TOUCH_RAW_Y_MAX, 320);
    if (TOUCH_INVERT_X) x = 239 - x;
    if (TOUCH_INVERT_Y) y = 319 - y;
  }
  sx = constrain(x, 0, 239);
  sy = constrain(y, 0, 319);
  if (rawX) *rawX = rx;
  if (rawY) *rawY = ry;
  return true;
}

const char* boardName() {
  switch (g_board) {
    case BOARD_24C: return "024C-type (CST820 capacitive)";
    case BOARD_28R: return "028R-type (XPT2046 on its own bus, backlight 21)";
    default:        return "024R-type (XPT2046 on the display bus)";
  }
}

// ---------------------------------------------------------------- calibration UI
bool boardNeedsCalibration() {
  return g_board != BOARD_24C && !s_cal.valid;
}

static void drawCross(int x, int y, uint16_t c) {
  tft.drawFastHLine(x - 10, y, 21, c);
  tft.drawFastVLine(x, y - 10, 21, c);
  tft.drawCircle(x, y, 5, c);
}

// Wait for a press, average it, wait for release. Gives up (false) once millis() passes
// `deadline`, whether nobody taps (unit left on the tree) or a press never lets go.
static bool waitTap(uint16_t& ax, uint16_t& ay, uint32_t deadline) {
  uint16_t rx, ry;
  auto late = [&] { return (int32_t)(millis() - deadline) > 0; };
  for (;;) {
    while (!readResistiveRaw(rx, ry)) { if (late()) return false; delay(10); }
    delay(60);                                    // let the press settle
    uint32_t sx = 0, sy = 0; int n = 0;
    for (int i = 0; i < 16; i++) {
      if (readResistiveRaw(rx, ry)) { sx += rx; sy += ry; n++; }
      delay(8);
    }
    uint32_t t = millis();
    while (millis() - t < 150) {                    // release
      if (readResistiveRaw(rx, ry)) t = millis();
      if (late()) return false;
      delay(10);
    }
    if (n >= 8) { ax = sx / n; ay = sy / n; return true; }
  }
}

void boardCalibrate() {
  if (g_board == BOARD_24C) return;               // capacitive needs none
  const int P[3][2] = { {24, 24}, {215, 24}, {24, 295} };   // TL, TR, BL
  uint16_t rx[3], ry[3];
  tft.fillScreen(C_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_GREEN, C_BLACK);
  tft.drawString("TOUCH CALIBRATION", 120, 130, 2);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.drawString("Tap the centre of each +", 120, 156, 2);
  tft.drawString("(a stylus works best)", 120, 176, 2);
  {                                               // the boot-hold finger may still be down
    // Wait for the screen to read "not touched". Some 2.4" R panels rest
    // half-pressed (raw Z ~1400 untouched where a normal panel reads ~50).
    // If the pressure sits steady for 8 s with nobody touching, learn it as
    // this panel's resting level and raise its threshold above it. If the
    // screen never lets go at all, run without touch rather than hang here.
    uint16_t a, b;
    uint32_t t = millis(), start = millis(), lastLog = 0, steadySince = millis();
    uint16_t zMin = 0xFFFF, zMax = 0;
    bool shown = false;
    while (millis() - t < 400) {
      if (!readResistiveRaw(a, b)) { delay(10); continue; }
      t = millis();
      uint16_t z = g_board == BOARD_24R ? s_lastZ : 0;
      if (millis() - lastLog > 500) {
        lastLog = millis();
        Serial.printf("[touch] waiting for release: raw x=%u y=%u z=%u\n", a, b, z);
      }
      if (!shown && millis() - start > 1500) {           // probably not a finger: say so
        shown = true;
        tft.fillRect(0, 196, 240, 24, C_BLACK);
        tft.setTextColor(C_AMBER, C_BLACK);
        tft.drawString("Please don't touch the screen", 120, 206, 2);
      }
      if (g_board == BOARD_24R && !s_zLearned) {
        if (z < zMin) zMin = z;
        if (z > zMax) zMax = z;
        if (zMax - zMin > 500) { zMin = zMax = z; steadySince = millis(); }   // moving: a finger
        if (millis() - steadySince > 8000 && zMax + 350 < 2800) {
          s_zThresh = zMax + 350;
          s_zLearned = true;
          Preferences p; p.begin("hdd", false); p.putUShort("tc_z", s_zThresh); p.end();
          Serial.printf("[touch] panel rests at Z %u-%u: threshold set to %u\n", zMin, zMax, s_zThresh);
          tft.fillRect(0, 196, 240, 24, C_BLACK);
          tft.setTextColor(C_GREEN, C_BLACK);
          tft.drawString("Touch panel adjusted", 120, 206, 2);
          delay(1500);
          tft.fillRect(0, 196, 240, 24, C_BLACK);
          t = millis();
          continue;                                     // re-check with the new threshold
        }
      }
      if (millis() - start > 20000) {
        s_touchFault = true;
        Serial.println("[touch] FAULT: touch never releases - touch disabled this power-up");
        tft.fillScreen(C_BLACK);
        tft.setTextColor(C_AMBER, C_BLACK);
        tft.drawString("TOUCH FAULT", 120, 140, 4);
        tft.setTextColor(C_WHITE, C_BLACK);
        tft.drawString("Screen reads as pressed.", 120, 172, 2);
        tft.drawString("Running without touch.", 120, 192, 2);
        delay(3000);
        return;
      }
      delay(10);
    }
  }
  const uint32_t deadline = millis() + CAL_TIMEOUT_S * 1000UL;   // one limit for all three points
  for (int i = 0; i < 3; i++) {
    drawCross(P[i][0], P[i][1], C_CYAN);
    if (!waitTap(rx[i], ry[i], deadline)) {         // nobody there, or stuck: carry on with defaults
      Serial.println("[touch] calibration skipped: no taps, or a press that never released");
      tft.fillScreen(C_BLACK);
      tft.setTextColor(C_AMBER, C_BLACK);
      tft.drawString("CALIBRATION SKIPPED", 120, 150, 2);
      tft.setTextColor(C_WHITE, C_BLACK);
      tft.drawString("Asks again next power-up", 120, 172, 2);
      delay(1500);
      return;
    }
    drawCross(P[i][0], P[i][1], C_GRAY);
    Serial.printf("[touch] cal point %d raw %u,%u\n", i, rx[i], ry[i]);
  }
  // Which raw channel moves when we go left->right (TL->TR)?
  int dxx = abs((int)rx[1] - (int)rx[0]), dxy = abs((int)ry[1] - (int)ry[0]);
  bool swap = dxy > dxx;
  float u0 = swap ? ry[0] : rx[0], u1 = swap ? ry[1] : rx[1];   // along screen X
  float v0 = swap ? rx[0] : ry[0], v2 = swap ? rx[2] : ry[2];   // along screen Y
  bool ok = fabsf(u1 - u0) > 300 && fabsf(v2 - v0) > 300;
  if (ok) {
    s_cal.swap = swap;
    s_cal.ax = (float)(P[1][0] - P[0][0]) / (u1 - u0);
    s_cal.bx = P[0][0] - s_cal.ax * u0;
    s_cal.ay = (float)(P[2][1] - P[0][1]) / (v2 - v0);
    s_cal.by = P[0][1] - s_cal.ay * v0;
    s_cal.valid = true;
    calSave();
    Serial.printf("[touch] calibrated: swap=%d x=%.4f*u%+.1f y=%.4f*v%+.1f\n",
                  swap, s_cal.ax, s_cal.bx, s_cal.ay, s_cal.by);
  }
  tft.fillScreen(C_BLACK);
  tft.setTextColor(ok ? C_GREEN : C_AMBER, C_BLACK);
  tft.drawString(ok ? "CALIBRATION SAVED" : "CALIBRATION FAILED", 120, 150, 2);
  if (!ok) { tft.setTextColor(C_WHITE, C_BLACK); tft.drawString("Using defaults - hold at boot to retry", 120, 172, 2); }
  delay(1200);
}

#endif  // !BOARD_WS35
