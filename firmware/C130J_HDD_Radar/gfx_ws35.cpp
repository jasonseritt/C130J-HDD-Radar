// 3.5" desktop build only: see gfx_ws35.h.
#include "app.h"
#if BOARD_WS35
#include "fonts_b612.h"

TFT_eSPI    g_panel;
TFT_eSprite g_frame(&g_panel);
Gfx         tft(true);      // direct drawing: shown at the next delay()/flush
Gfx         spr(false);     // radar frame: shown when the frame is complete

using namespace ws35;

static TaskHandle_t s_drawTask = nullptr;        // only this task pushes to the panel
static int s_dx0 = PANEL_W, s_dy0 = PANEL_H, s_dx1 = 0, s_dy1 = 0;   // dirty area
static const uint8_t* s_loaded = nullptr;        // smooth font currently loaded

bool gfxInit() {
  s_drawTask = xTaskGetCurrentTaskHandle();
  g_frame.setColorDepth(16);
  if (!g_frame.createSprite(PANEL_W, PANEL_H)) return false;      // PSRAM when available
  g_frame.setTextWrap(false, false);   // smooth fonts wrap at the edge by default; the 2.4" fonts never did
  g_frame.fillSprite(TFT_BLACK);
  return true;
}

void gfxDirty(int x0, int y0, int x1, int y1) {
  if (x0 < s_dx0) s_dx0 = x0;
  if (y0 < s_dy0) s_dy0 = y0;
  if (x1 > s_dx1) s_dx1 = x1;
  if (y1 > s_dy1) s_dy1 = y1;
}

void gfxFlush() {
  if (xTaskGetCurrentTaskHandle() != s_drawTask) return;        // e.g. the network task
  int x0 = max(0, s_dx0), y0 = max(0, s_dy0);
  int x1 = min(PANEL_W, s_dx1), y1 = min(PANEL_H, s_dy1);
  s_dx0 = PANEL_W; s_dy0 = PANEL_H; s_dx1 = 0; s_dy1 = 0;
  if (x1 <= x0 || y1 <= y0) return;
  g_frame.pushSprite(x0, y0, x0, y0, x1 - x0, y1 - y0);
}

void gfxFrameDone() {
  s_dx0 = PANEL_W; s_dy0 = PANEL_H; s_dx1 = 0; s_dy1 = 0;
  g_frame.pushSprite(0, 0);
}

// ---------- shapes ----------
void Gfx::fillScreen(uint32_t c) {
  g_frame.fillSprite(c);
  mark(0, 0, PANEL_W, PANEL_H);
}

void Gfx::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c) {
  if (w <= 0 || h <= 0) return;
  int x0 = sx(x), y0 = sy(y), x1 = sx(x + w), y1 = sy(y + h);   // shared edges stay shared
  if (x1 <= x0) x1 = x0 + 1;
  if (y1 <= y0) y1 = y0 + 1;
  g_frame.fillRect(x0, y0, x1 - x0, y1 - y0, c);
  mark(x0, y0, x1, y1);
}

void Gfx::drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c) {
  if (w <= 0 || h <= 0) return;
  int x0 = sx(x), y0 = sy(y), x1 = sx(x + w), y1 = sy(y + h);
  g_frame.drawRect(x0, y0, max(1, x1 - x0), max(1, y1 - y0), c);
  mark(x0, y0, x1, y1);
}

void Gfx::drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t c) {
  if (w <= 0) return;
  int x0 = sx(x), x1 = sx(x + w), y0 = sy(y);
  g_frame.drawFastHLine(x0, y0, max(1, x1 - x0), c);
  mark(x0, y0, x1, y0 + 1);
}

void Gfx::drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t c) {
  if (h <= 0) return;
  int x0 = sx(x), y0 = sy(y), y1 = sy(y + h);
  g_frame.drawFastVLine(x0, y0, max(1, y1 - y0), c);
  mark(x0, y0, x0 + 1, y1);
}

void Gfx::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c) {
  int a = sx(x0), b = sy(y0), d = sx(x1), e = sy(y1);
  g_frame.drawLine(a, b, d, e, c);
  mark(min(a, d), min(b, e), max(a, d) + 1, max(b, e) + 1);
}

void Gfx::drawPixel(int32_t x, int32_t y, uint32_t c) {     // one layout pixel = a 1-2 px block
  int x0 = sx(x), y0 = sy(y), x1 = sx(x + 1), y1 = sy(y + 1);
  g_frame.fillRect(x0, y0, max(1, x1 - x0), max(1, y1 - y0), c);
  mark(x0, y0, x1, y1);
}

void Gfx::drawFinePixel(int32_t x, int32_t y, int n, uint32_t c) {
  int x0 = sx(x), y0 = sy(y);
  g_frame.fillRect(x0, y0, n, n, c);
  mark(x0, y0, x0 + n, y0 + n);
}

void Gfx::drawWideLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c) {
  int a = sx(x0), b = sy(y0), d = sx(x1), e = sy(y1);
  g_frame.drawLine(a, b, d, e, c);
  g_frame.drawLine(a + 1, b, d + 1, e, c);
  g_frame.drawLine(a, b + 1, d, e + 1, c);
  mark(min(a, d), min(b, e), max(a, d) + 2, max(b, e) + 2);
}

void Gfx::drawBar(float x0, float y0, float x1, float y1, float widthPx, uint32_t c) {
  const float k = 4.0f / 3.0f;
  float a = x0 * k, b = y0 * k + OY, d = x1 * k, e = y1 * k + OY;
  if (widthPx <= 1.5f) {                                  // hairline: a plain 1 px panel line
    int ax = lroundf(a), ay = lroundf(b), bx = lroundf(d), by = lroundf(e);
    g_frame.drawLine(ax, ay, bx, by, c);
    mark(min(ax, bx), min(ay, by), max(ax, bx) + 1, max(ay, by) + 1);
    return;
  }
  float dx = d - a, dy = e - b, len = sqrtf(dx * dx + dy * dy);
  if (len < 0.5f) { g_frame.fillRect(lroundf(a) - 1, lroundf(b) - 1, 3, 3, c); mark(lroundf(a) - 1, lroundf(b) - 1, lroundf(a) + 2, lroundf(b) + 2); return; }
  float px = -dy / len * widthPx * 0.5f, py = dx / len * widthPx * 0.5f;
  int ax = lroundf(a + px), ay = lroundf(b + py), bx = lroundf(a - px), by = lroundf(b - py);
  int cx = lroundf(d - px), cy = lroundf(e - py), ex = lroundf(d + px), ey = lroundf(e + py);
  g_frame.fillTriangle(ax, ay, bx, by, cx, cy, c);
  g_frame.fillTriangle(ax, ay, cx, cy, ex, ey, c);
  mark(min(min(ax, bx), min(cx, ex)), min(min(ay, by), min(cy, ey)),
       max(max(ax, bx), max(cx, ex)) + 1, max(max(ay, by), max(cy, ey)) + 1);
}

void Gfx::drawCircle(int32_t x, int32_t y, int32_t r, uint32_t c) {
  int cx = sx(x), cy = sy(y), rr = sl(r);
  g_frame.drawCircle(cx, cy, rr, c);
  mark(cx - rr, cy - rr, cx + rr + 1, cy + rr + 1);
}

void Gfx::fillCircle(int32_t x, int32_t y, int32_t r, uint32_t c) {
  int cx = sx(x), cy = sy(y), rr = sl(r);
  g_frame.fillCircle(cx, cy, rr, c);
  mark(cx - rr, cy - rr, cx + rr + 1, cy + rr + 1);
}

void Gfx::fillTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t c) {
  int a = sx(x0), b = sy(y0), d = sx(x1), e = sy(y1), f = sx(x2), g = sy(y2);
  g_frame.fillTriangle(a, b, d, e, f, g, c);
  mark(min(a, min(d, f)), min(b, min(e, g)), max(a, max(d, f)) + 1, max(b, max(e, g)) + 1);
}

// ---------- text ----------
static const uint8_t* smoothFor(uint8_t font) {
  switch (font) {
    case 4:  return B612_30;
    case 7:  return B612B_64;
    case 2:  return B612_16;
    default: return B612_10;            // font 1 (GLCD) and anything else
  }
}

static void useSmooth(uint8_t font) {
  const uint8_t* f = smoothFor(font);
  if (f == s_loaded) return;
  if (s_loaded) g_frame.unloadFont();
  g_frame.loadFont(f);
  s_loaded = f;
}

static void useFree(const GFXfont* f) {
  if (s_loaded) { g_frame.unloadFont(); s_loaded = nullptr; }
  g_frame.setFreeFont(f == &FreeSansBold18pt7b ? &FreeSansBold24pt7b : f);   // 18 pt x 4/3
}

int16_t Gfx::drawText(const char* s, int32_t x, int32_t y, uint8_t font, bool free) {
  if (free) useFree(_free); else useSmooth(font);
  bool fill = _bg != _fg;                          // like the built-in fonts' background box
  g_frame.setTextColor(_fg, _bg, fill);
  int px = sx(x), py = sy(y);
  int w = g_frame.drawString(s, px, py);
  int h = g_frame.fontHeight();
  mark(px - w - 2, py - h - 2, px + w + 2, py + h + 2);   // generous: any datum
  return (int16_t)lroundf(w * 0.75f);
}

int16_t Gfx::drawString(const char* s, int32_t x, int32_t y, uint8_t font) { return drawText(s, x, y, font, false); }
int16_t Gfx::drawString(const char* s, int32_t x, int32_t y) { return drawText(s, x, y, _font, _free != nullptr); }

int16_t Gfx::drawStringNative(const char* s, int px, int py, uint8_t font) {
  useSmooth(font);
  bool fill = _bg != _fg;
  g_frame.setTextColor(_fg, _bg, fill);
  int w = g_frame.drawString(s, px, py);
  int h = g_frame.fontHeight();
  mark(px - w - 2, py - h - 2, px + w + 2, py + h + 2);
  return (int16_t)w;
}

int16_t Gfx::textWidthNative(const char* s, uint8_t font) {
  useSmooth(font);
  return (int16_t)g_frame.textWidth(s);
}

void Gfx::fillRectNative(int px, int py, int w, int h, uint32_t c) {
  if (w <= 0 || h <= 0) return;
  g_frame.fillRect(px, py, w, h, c);
  mark(px, py, px + w, py + h);
}

int16_t Gfx::textWidth(const char* s, uint8_t font) {
  useSmooth(font);
  return (int16_t)lroundf(g_frame.textWidth(s) * 0.75f);
}

int16_t Gfx::textWidth(const char* s) {
  if (_free) { useFree(_free); return (int16_t)lroundf(g_frame.textWidth(s) * 0.75f); }
  return textWidth(s, _font);
}

#endif
