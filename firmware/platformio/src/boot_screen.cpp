// C-130J CMDU-style power-up page, holiday edition.
// Top: colour bars with "AFETS", SN band, colour swatch table.
// Bottom: "HAPPY HOLIDAYS 2026" with twinkling red/green letters,
// heartbeat dials in the corners.
#include "boot_screen.h"

static const int BAR_H = 102;
static const int DIAL_R = 15;
static const int DIAL_Y = 302;
static const int DIAL_LX = 32, DIAL_RX = 208;
static int  s_wipeX;
static bool s_labelDone;
static int  s_twinkle;

static uint16_t rgb(int r, int g, int b) { return tft.color565(r, g, b); }

static uint16_t lerpCol(const uint8_t a[3], const uint8_t b[3], float t) {
  return rgb(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t);
}

// top colour, bottom colour for the four bars
static const uint8_t BARS[4][2][3] = {
  { {215,  70,  70}, { 95,  35,  40} },   // red
  { { 70, 195,  75}, { 50, 135,  60} },   // green
  { { 40,  85, 205}, { 30,  65, 170} },   // blue
  { {230, 240, 235}, {110, 170, 180} },   // white -> grey-cyan
};

static void barRows(int bar, int x0, int x1) {
  for (int y = 0; y < BAR_H; y++)
    tft.drawFastHLine(x0, y, x1 - x0, lerpCol(BARS[bar][0], BARS[bar][1], (float)y / BAR_H));
}

struct Swatch { const char* name; uint8_t r, g, b; };
static const Swatch SW[] = {
  {"WHITE", 230,235,230}, {"RED", 230,75,60},    {"GREEN", 85,200,65},     {"BLUE", 45,110,230},
  {"CYAN", 70,205,190},   {"MAGENTA",210,115,220},{"YELLOW", 220,220,95},  {"ORANGE", 240,130,45},
  {"TAN", 200,190,150},   {"BROWN", 160,110,100},{"AMBER", 220,200,80},    {"YELLOW GREEN",190,220,65},
  {"BLUISH GREEN",65,190,150},{"SKY BLUE",125,200,230},{"LAVENDER",180,170,240},{"ROSE",230,135,200},
  {"GRAY", 150,165,170},  {"DARK GRAY",110,115,115},
};

static void drawDial(int cx) {
  uint16_t g = rgb(60, 200, 80);
  tft.drawCircle(cx, DIAL_Y, DIAL_R, g);
  tft.drawCircle(cx, DIAL_Y, DIAL_R - 1, g);
}

static void drawNeedle(int cx, float deg) {
  tft.fillCircle(cx, DIAL_Y, DIAL_R - 2, C_BLACK);
  float a = deg * DEG_TO_RAD;
  float s = sinf(a), c = cosf(a);
  int tx = cx + (int)((DIAL_R - 3) * s), ty = DIAL_Y - (int)((DIAL_R - 3) * c);
  int bx = (int)(2 * c), by = (int)(2 * s);
  tft.fillTriangle(cx - bx, DIAL_Y - by, cx + bx, DIAL_Y + by, tx, ty, rgb(205, 235, 205));
}

// Bar label in Font 4: right edge at the blue/white boundary, so it starts
// on the green bar and stays white-on-colour (like the real "...ESS").
static void drawBarLabel() {
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(C_WHITE);
  tft.drawString(BAR_LABEL, 177, 64, 4);
}

// Christmas-light letters: alternate red/green, swapping each call.
static void drawHolidayLine(const char* s, int baselineY, int phase) {
  const uint16_t RED = rgb(235, 40, 40), GRN = rgb(40, 210, 70);
  tft.setFreeFont(&FreeSansBold18pt7b);
  tft.setTextDatum(L_BASELINE);
  int x = 120 - tft.textWidth(s) / 2;
  char one[2] = {0, 0};
  int n = 0;
  for (const char* p = s; *p; p++) {
    one[0] = *p;
    if (*p != ' ') {
      tft.setTextColor(((n + phase) & 1) ? RED : GRN);
      tft.drawString(one, x, baselineY);
      n++;
    }
    x += tft.textWidth(one);
  }
  tft.setFreeFont(nullptr);          // back to the numbered fonts
  tft.setTextFont(1);
}

static void drawHoliday(int phase) {
  drawHolidayLine("HAPPY", 214, phase);
  drawHolidayLine("HOLIDAYS", 254, phase + 1);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(rgb(255, 200, 60), C_BLACK);
  tft.drawString(HOLIDAY_YEAR, 120, 267, 7);       // 7-segment font
}

void cmduDrawStatic() {
  tft.fillScreen(C_BLACK);

  // blue + white bars now; red/green wipe in during cmduAnimateFrame()
  barRows(2, 120, 180);
  barRows(3, 180, 240);
  s_wipeX = 0;
  s_labelDone = false;
  s_twinkle = -1;

  // SN band
  tft.fillRect(0, BAR_H, 240, 22, rgb(28, 31, 31));
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(rgb(80, 220, 90));
  char sn[24]; snprintf(sn, sizeof(sn), "SN: %s", CMDU_SERIAL);
  tft.drawString(sn, 120, BAR_H + 11, 2);

  // swatch table
  tft.setTextDatum(TL_DATUM);
  for (int i = 0; i < (int)(sizeof(SW) / sizeof(SW[0])); i++) {
    int x = (i % 4) * 60, y = 126 + (i / 4) * 10;
    const Swatch& s = SW[i];
    tft.fillRect(x, y, 60, 10, rgb(s.r, s.g, s.b));
  }
  for (int i = 0; i < (int)(sizeof(SW) / sizeof(SW[0])); i++) {     // names spill, like the real one
    int x = (i % 4) * 60, y = 126 + (i / 4) * 10;
    const Swatch& s = SW[i];
    tft.setTextColor(rgb(s.r * 0.35f, s.g * 0.35f, s.b * 0.35f));
    tft.drawString(s.name, x + 2, y + 1, 1);
  }

  drawDial(DIAL_LX);
  drawDial(DIAL_RX);
}

void cmduAnimateFrame(uint32_t el) {
  // red/green wipe over the first 450 ms, then the bar label
  int target = min(120, (int)(el * 120 / 450));
  while (s_wipeX < target) {
    int x1 = min(target, s_wipeX + 8);
    int bar = s_wipeX < 60 ? 0 : 1;
    if (bar == 0 && x1 > 60) x1 = 60;
    barRows(bar, s_wipeX, x1);
    s_wipeX = x1;
  }
  if (!s_labelDone && s_wipeX >= 120) { drawBarLabel(); s_labelDone = true; }

  int tw = (int)(el / 500);                      // twinkle every 0.5 s
  if (tw != s_twinkle) { s_twinkle = tw; drawHoliday(tw); }

  drawNeedle(DIAL_LX, el * 0.30f);     // ~1.2 s per rev
  drawNeedle(DIAL_RX, el * 0.18f + 200);
}

void cmduHoldBar(float frac, uint16_t colour) {
  int w = (int)(constrain(frac, 0.0f, 1.0f) * 240);
  tft.fillRect(0, 316, 240, 4, C_BLACK);
  if (w > 0) tft.fillRect(0, 316, w, 4, colour);
}
