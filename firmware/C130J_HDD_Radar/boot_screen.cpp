// C-130J CMDU-style power-up page.
// Top: solid colour bars, SN band, colour swatch table. Heartbeat dials in the corners.
// Middle: in December "HAPPY HOLIDAYS <year>" with twinkling red/green letters;
// the rest of the year a power-up sequence (POWER OK, IBIT PASSED, SOFTWARE, BOOTING).
#include "boot_screen.h"
#include "festive.h"

static const int BAR_H = 102;
static const int DIAL_R = 15;
static const int DIAL_Y = 302;
static const int DIAL_LX = 32, DIAL_RX = 208;
static int  s_wipeX;
static int  s_twinkle;
static bool s_holiday;
static int  s_seqShown;

static uint16_t rgb(int r, int g, int b) { return tft.color565(r, g, b); }

// the four solid bars
static const uint8_t BARS[4][3] = {
  { 200,  60,  60 },   // red
  {  65, 190,  70 },   // green
  {  35,  80, 200 },   // blue
  { 175, 215, 220 },   // white / grey-cyan
};

static void barRows(int bar, int x0, int x1) {
  tft.fillRect(x0, 0, x1 - x0, BAR_H, rgb(BARS[bar][0], BARS[bar][1], BARS[bar][2]));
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

// Power-up sequence (outside December): one line at a time.
static const int SEQ_X = 28, SEQ_Y0 = 198, SEQ_DY = 20;
static void drawSeqLine(int i, uint32_t el) {
  uint16_t G = rgb(80, 220, 90), W = rgb(225, 235, 230);
  const int RX = 240 - SEQ_X;                     // results right-aligned here
  int y = SEQ_Y0 + i * SEQ_DY;
  char v[16];
  const char* label = nullptr; const char* res = nullptr;
  switch (i) {
    case 0: label = "POWER"; res = "OK"; break;
    case 1: label = "IBIT"; res = "PASSED"; break;
    case 2: {
      int a = 0, b = 0, c = 0;
      sscanf(FW_VERSION, "%d.%d.%d", &a, &b, &c);
      snprintf(v, sizeof v, "%02d.%02d.%02d", a, b, c);
      label = "SOFTWARE"; res = v; break;
    }
    default: {
      int dots = (int)(el / 350) % 4;            // BOOTING, BOOTING., ...
      char b[16]; snprintf(b, sizeof b, "BOOTING%.*s   ", dots, "...");
      tft.setTextDatum(TL_DATUM);
      tft.setTextColor(G, C_BLACK);
      tft.drawString(b, SEQ_X, y, 2);
      return;
    }
  }
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(W, C_BLACK);
  tft.drawString(label, SEQ_X, y, 2);
  tft.setTextDatum(TR_DATUM);
  tft.setTextColor(G, C_BLACK);
  tft.drawString(res, RX, y, 2);
  int lw = tft.textWidth(label, 2), rw = tft.textWidth(res, 2);
  if (i < 2) {                                    // dot leader between label and result
    int x0 = SEQ_X + lw + 6, x1 = RX - rw - 6;
    for (int x = x0; x <= x1 - 2; x += 5) tft.fillRect(x, y + 11, 2, 2, G);
  }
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
  char yr[8]; snprintf(yr, sizeof yr, "%d", festiveYear());
  tft.drawString(yr, 120, 267, 7);                 // 7-segment font
}

void cmduDrawStatic() {
  tft.fillScreen(C_BLACK);

  // blue + white bars now; red/green wipe in during cmduAnimateFrame()
  barRows(2, 120, 180);
  barRows(3, 180, 240);
  s_wipeX = 0;
  s_twinkle = -1;
  s_holiday = festiveIsDecember();
  s_seqShown = 0;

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
  if (s_holiday) {
    int tw = (int)(el / 500);                    // twinkle every 0.5 s
    if (tw != s_twinkle) { s_twinkle = tw; drawHoliday(tw); }
  } else {
    static const uint16_t AT[4] = { 500, 1200, 1900, 2600 };   // ms each line appears
    while (s_seqShown < 4 && el >= AT[s_seqShown]) { drawSeqLine(s_seqShown, el); s_seqShown++; }
    if (s_seqShown == 4) drawSeqLine(3, el);     // animate the BOOTING dots
  }

  drawNeedle(DIAL_LX, el * 0.30f);     // ~1.2 s per rev
  drawNeedle(DIAL_RX, el * 0.18f + 200);
}

void cmduHoldBar(float frac, uint16_t colour) {
  int w = (int)(constrain(frac, 0.0f, 1.0f) * 240);
  tft.fillRect(0, 316, 240, 4, C_BLACK);
  if (w > 0) tft.fillRect(0, 316, w, 4, colour);
}
