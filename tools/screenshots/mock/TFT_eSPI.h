#pragma once
#include <algorithm>
// Host stand-in for TFT_eSPI: draws into a 320x170 frame buffer using the
// library's real font data (fonts 2, 4 and 7), the same text datums and the
// same 8-bit sprite colour reduction, so screenshots match the panel.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define ML_DATUM 3
#define MC_DATUM 4
#define MR_DATUM 5
#define BL_DATUM 6
#define BC_DATUM 7
#define BR_DATUM 8

#define TFT_BLACK    0x0000
#define TFT_WHITE    0xFFFF
#define TFT_RED      0xF800
#define TFT_GREEN    0x07E0
#define TFT_BLUE     0x001F
#define TFT_CYAN     0x07FF
#define TFT_YELLOW   0xFFE0
#define TFT_ORANGE   0xFDA0
#define TFT_DARKGREY 0x7BEF

class TFT_eSPI {
 public:
  static const int W = 320, H = 170;
  TFT_eSPI() { fillScreen(TFT_BLACK); }

  int width() const { return W; }
  int height() const { return H; }

  void fillScreen(uint16_t c) { fillRect(0, 0, W, H, c); }
  void fillSprite(uint16_t c) { fillScreen(c); }
  void drawPixel(int x, int y, uint16_t c);
  void fillRect(int x, int y, int w, int h, uint16_t c);
  void drawRect(int x, int y, int w, int h, uint16_t c);
  void drawFastVLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c);
  // Filled triangle: each pixel row between the edges, as TFT_eSPI does.
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    for (int y = std::min({y0, y1, y2}); y <= std::max({y0, y1, y2}); y++) {
      int lo = 1 << 30, hi = -(1 << 30);
      const int e[3][4] = {{x0, y0, x1, y1}, {x1, y1, x2, y2}, {x2, y2, x0, y0}};
      for (auto& v : e) {
        if ((y < v[1] && y < v[3]) || (y > v[1] && y > v[3])) continue;
        int x = v[1] == v[3] ? v[0] : v[0] + (v[2] - v[0]) * (y - v[1]) / (v[3] - v[1]);
        if (v[1] == v[3]) { lo = std::min({lo, v[0], v[2]}); hi = std::max({hi, v[0], v[2]}); }
        lo = std::min(lo, x); hi = std::max(hi, x);
      }
      if (hi >= lo) fillRect(lo, y, hi - lo + 1, 1, c);
    }
  }

  void setTextColor(uint16_t fg, uint16_t bg) { fg_ = fg; bg_ = bg; }
  void setTextDatum(uint8_t d) { datum_ = d; }
  int  textWidth(const char* s, int font) const;
  int  fontHeight(int font) const;
  int  drawString(const char* s, int x, int y, int font);

  void setColorDepth(int bits) { depth8_ = bits == 8; }
  void setRotation(int) {}
  void invertDisplay(bool) {}

  // Write the frame as a PNG, each pixel scaled up `scale` times.
  bool savePng(const char* path, int scale) const;

 protected:
  uint16_t fb_[W * H];
  uint16_t fg_ = TFT_WHITE, bg_ = TFT_BLACK;
  uint8_t  datum_ = TL_DATUM;
  bool     depth8_ = false;

  uint16_t reduce(uint16_t c) const;
  int drawChar(char ch, int x, int y, int font);
};

class TFT_eSprite : public TFT_eSPI {
 public:
  explicit TFT_eSprite(TFT_eSPI*) {}
  bool createSprite(int, int) { return true; }
  void pushSprite(int, int) {}
};
