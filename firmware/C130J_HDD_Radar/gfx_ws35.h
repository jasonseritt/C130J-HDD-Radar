#pragma once
// 3.5" desktop build only: draws the 240x320 layout natively at 320x480.
//
// All screens are written for a 240x320 portrait display. On the 3.5" board the
// objects called `tft` and `spr` are this class instead: every shape is redrawn at
// 4/3 scale (lines, circles and fills at full resolution, not a stretched bitmap)
// and text is drawn in anti-aliased B612, the open font Airbus designed for cockpit
// displays. The 240x320 layout becomes 320x427, which is the CMDU's own 3:4 shape;
// the panel's remaining height is black bands above and below.
//
// Everything is drawn into one full-screen frame buffer in PSRAM. The radar pushes
// the whole frame each time; direct drawing (power-up page, messages, shatter)
// pushes just the changed area at the next delay() or flush.
#include "config.h"
#if BOARD_WS35
#include <TFT_eSPI.h>

namespace ws35 {
  static const int PANEL_W = 320, PANEL_H = 480;
  static const int CONTENT_H = 427;                       // 320 * 4/3
  static const int OY = (PANEL_H - CONTENT_H) / 2;        // black band above the layout
  inline int sx(int32_t x) { return (int)lroundf(x * (4.0f / 3.0f)); }
  inline int sy(int32_t y) { return (int)lroundf(y * (4.0f / 3.0f)) + OY; }
  inline int sl(int32_t v) { return (int)lroundf(v * (4.0f / 3.0f)); }
}

extern TFT_eSPI    g_panel;     // the ST7796 itself
extern TFT_eSprite g_frame;     // 320x480 16-bit frame buffer in PSRAM

bool gfxInit();                 // create the frame buffer (after g_panel.init())
void gfxFlush();                // push anything drawn directly since the last push
void gfxFrameDone();            // push the whole frame (end of a radar frame)
void gfxDirty(int x0, int y0, int x1, int y1);   // panel pixels, end-exclusive

class Gfx {
 public:
  explicit Gfx(bool direct) : _direct(direct) {}

  // Set-up calls the 2.4" code makes; the 3.5" board does these in board_ws35.cpp.
  void init() {}
  void setRotation(uint8_t) {}
  void setColorDepth(int8_t) {}
  bool createSprite(int16_t, int16_t) { return true; }
  void setViewport(int32_t, int32_t, int32_t, int32_t, bool = true) {}
  void resetViewport() {}
  void pushSprite(int32_t, int32_t) { gfxFrameDone(); }
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return g_frame.color565(r, g, b); }

  // Shapes (coordinates are the 240x320 layout's)
  void fillScreen(uint32_t c);
  void fillSprite(uint32_t c) { fillScreen(c); }
  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c);
  void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c);
  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t c);
  void drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t c);
  void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c);
  void drawPixel(int32_t x, int32_t y, uint32_t c);
  void drawFinePixel(int32_t x, int32_t y, int n, uint32_t c);   // n x n panel pixels
  void drawWideLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c);  // ~2 panel px
  void drawBar(float x0, float y0, float x1, float y1, float widthPx, uint32_t c); // filled, sub-pixel ends
  void drawCircle(int32_t x, int32_t y, int32_t r, uint32_t c);
  void fillCircle(int32_t x, int32_t y, int32_t r, uint32_t c);
  void fillTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t c);

  // Text. Font numbers are the 2.4" build's: 1 = small, 2 = normal, 4 = large,
  // 7 = big digits; setFreeFont() for the HAPPY HOLIDAYS lettering.
  void setTextDatum(uint8_t d) { g_frame.setTextDatum(d); }
  void setTextColor(uint16_t fg) { _fg = fg; _bg = fg; }
  void setTextColor(uint16_t fg, uint16_t bg, bool = false) { _fg = fg; _bg = bg; }
  void setTextFont(uint8_t f) { _font = f; _free = nullptr; }
  void setFreeFont(const GFXfont* f) { _free = f; if (!f) _font = 1; }
  int16_t drawString(const char* s, int32_t x, int32_t y, uint8_t font);
  int16_t drawString(const char* s, int32_t x, int32_t y);
  int16_t drawString(const String& s, int32_t x, int32_t y, uint8_t font) { return drawString(s.c_str(), x, y, font); }
  int16_t drawString(const String& s, int32_t x, int32_t y) { return drawString(s.c_str(), x, y); }
  int16_t textWidth(const char* s, uint8_t font);
  int16_t textWidth(const char* s);
  // Panel-pixel drawing for the strips above/below the 3:4 layout (no scaling).
  int16_t drawStringNative(const char* s, int px, int py, uint8_t font);
  int16_t textWidthNative(const char* s, uint8_t font);
  void    fillRectNative(int px, int py, int w, int h, uint32_t c);
  int16_t textWidth(const String& s) { return textWidth(s.c_str()); }
  int16_t textWidth(const String& s, uint8_t font) { return textWidth(s.c_str(), font); }

 private:
  void mark(int x0, int y0, int x1, int y1) { if (_direct) gfxDirty(x0, y0, x1, y1); }
  int16_t drawText(const char* s, int32_t x, int32_t y, uint8_t font, bool useFree);
  bool _direct;
  uint16_t _fg = TFT_WHITE, _bg = TFT_WHITE;
  uint8_t _font = 1;
  const GFXfont* _free = nullptr;
};

#endif
