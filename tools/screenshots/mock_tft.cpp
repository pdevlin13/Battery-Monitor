// Frame buffer drawing, TFT_eSPI font rendering and a minimal PNG writer.
#include "TFT_eSPI.h"

#include "Arduino.h"

EspClass ESP;

// The library's own font tables (run `pio run -e esp32dev` once first so
// they have been downloaded).
#include "../../.pio/libdeps/esp32dev/TFT_eSPI/Fonts/Font16.c"
#include "../../.pio/libdeps/esp32dev/TFT_eSPI/Fonts/Font32rle.c"
#include "../../.pio/libdeps/esp32dev/TFT_eSPI/Fonts/Font7srle.c"

namespace {
struct FontInfo {
  const unsigned char* const* chars;
  const unsigned char* widths;
  int height;
  bool rle;
};

const FontInfo* font(int f) {
  static const FontInfo f2 = {chrtbl_f16, widtbl_f16, 16, false};
  static const FontInfo f4 = {chrtbl_f32, widtbl_f32, 26, true};
  static const FontInfo f7 = {chrtbl_f7s, widtbl_f7s, 48, true};
  switch (f) {
    case 2: return &f2;
    case 4: return &f4;
    case 7: return &f7;
    default: return nullptr;
  }
}
}  // namespace

uint16_t TFT_eSPI::reduce(uint16_t c) const {
  if (!depth8_) return c;
  // TFT_eSPI color16to8 then color8to16
  uint8_t c8 = ((c & 0xE000) >> 8) | ((c & 0x0700) >> 6) | ((c & 0x0018) >> 3);
  static const uint8_t blue[] = {0, 11, 21, 31};
  uint16_t o = (c8 & 0x1C) << 6 | (c8 & 0xC0) << 5 | (c8 & 0xE0) << 8;
  return o | (c8 & 0x1C) << 3 | blue[c8 & 0x03];
}

void TFT_eSPI::drawPixel(int x, int y, uint16_t c) {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  fb_[y * W + x] = reduce(c);
}

void TFT_eSPI::fillRect(int x, int y, int w, int h, uint16_t c) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) drawPixel(i, j, c);
}

void TFT_eSPI::drawRect(int x, int y, int w, int h, uint16_t c) {
  drawFastHLine(x, y, w, c);
  drawFastHLine(x, y + h - 1, w, c);
  drawFastVLine(x, y, h, c);
  drawFastVLine(x + w - 1, y, h, c);
}

void TFT_eSPI::drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
  int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
  int dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    drawPixel(x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

int TFT_eSPI::fontHeight(int f) const {
  const FontInfo* fi = font(f);
  return fi ? fi->height : 8;
}

int TFT_eSPI::textWidth(const char* s, int f) const {
  const FontInfo* fi = font(f);
  int w = 0;
  for (; fi && *s; s++)
    if (*s >= 32 && *s < 128) w += fi->widths[*s - 32];
  return w;
}

int TFT_eSPI::drawChar(char ch, int x, int y, int f) {
  const FontInfo* fi = font(f);
  if (!fi || ch < 32 || ch >= 128) return 0;
  int idx = ch - 32;
  int w = fi->widths[idx], h = fi->height;
  const unsigned char* d = fi->chars[idx];
  bool opaque = fg_ != bg_;
  if (opaque) fillRect(x, y, w, h, bg_);

  if (!fi->rle) {
    int bytes = (w + 6) / 8;   // as TFT_eSPI: width already has +1
    for (int r = 0; r < h; r++)
      for (int k = 0; k < bytes; k++) {
        uint8_t line = d[r * bytes + k];
        for (int b = 0; b < 8; b++)
          if (line & (0x80 >> b)) drawPixel(x + k * 8 + b, y + r, fg_);
      }
  } else {
    // RLE: bit 7 set = run of (n & 0x7F) + 1 ink pixels, else n + 1 blank.
    int total = w * h, pc = 0;
    while (pc < total) {
      uint8_t n = *d++;
      bool ink = n & 0x80;
      int run = (n & 0x7F) + 1;
      for (int i = 0; i < run && pc < total; i++, pc++)
        if (ink) drawPixel(x + pc % w, y + pc / w, fg_);
    }
  }
  return w;
}

int TFT_eSPI::drawString(const char* s, int x, int y, int f) {
  int cw = textWidth(s, f), ch = fontHeight(f);
  switch (datum_) {
    case TC_DATUM: x -= cw / 2; break;
    case TR_DATUM: x -= cw; break;
    case ML_DATUM: y -= ch / 2; break;
    case MC_DATUM: x -= cw / 2; y -= ch / 2; break;
    case MR_DATUM: x -= cw; y -= ch / 2; break;
    case BL_DATUM: y -= ch; break;
    case BC_DATUM: x -= cw / 2; y -= ch; break;
    case BR_DATUM: x -= cw; y -= ch; break;
    default: break;
  }
  int start = x;
  for (; *s; s++) x += drawChar(*s, x, y, f);
  return x - start;
}

// ---------------- PNG (stored, uncompressed deflate) ----------------
namespace {
uint32_t crcTable[256];
void crcInit() {
  for (uint32_t n = 0; n < 256; n++) {
    uint32_t c = n;
    for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    crcTable[n] = c;
  }
}
uint32_t crc(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFFu) {
  for (size_t i = 0; i < n; i++) c = crcTable[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return c;
}
void be32(FILE* f, uint32_t v) {
  uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  fwrite(b, 1, 4, f);
}
void chunk(FILE* f, const char* type, const uint8_t* data, size_t n) {
  be32(f, (uint32_t)n);
  uint32_t c = crc((const uint8_t*)type, 4);
  fwrite(type, 1, 4, f);
  if (n) { fwrite(data, 1, n, f); c = crc(data, n, c); }
  be32(f, c ^ 0xFFFFFFFFu);
}
}  // namespace

bool TFT_eSPI::savePng(const char* path, int scale) const {
  crcInit();
  int w = W * scale, h = H * scale;
  size_t rowLen = 1 + (size_t)w * 3;
  size_t rawLen = rowLen * h;
  uint8_t* raw = new uint8_t[rawLen];
  for (int y = 0; y < h; y++) {
    uint8_t* row = raw + y * rowLen;
    row[0] = 0;   // no filter
    for (int x = 0; x < w; x++) {
      uint16_t c = fb_[(y / scale) * W + x / scale];
      row[1 + x * 3]     = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
      row[1 + x * 3 + 1] = (uint8_t)(((c >> 5) & 0x3F) * 255 / 63);
      row[1 + x * 3 + 2] = (uint8_t)((c & 0x1F) * 255 / 31);
    }
  }
  // zlib stream of stored blocks
  size_t blocks = (rawLen + 65534) / 65535;
  size_t zLen = 2 + rawLen + blocks * 5 + 4;
  uint8_t* z = new uint8_t[zLen];
  size_t o = 0;
  z[o++] = 0x78; z[o++] = 0x01;
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < rawLen; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
  for (size_t p = 0; p < rawLen; p += 65535) {
    uint16_t n = (uint16_t)(rawLen - p < 65535 ? rawLen - p : 65535);
    z[o++] = p + n >= rawLen ? 1 : 0;
    z[o++] = n & 0xFF; z[o++] = n >> 8;
    z[o++] = ~n & 0xFF; z[o++] = (~n >> 8) & 0xFF;
    memcpy(z + o, raw + p, n);
    o += n;
  }
  uint32_t adler = b << 16 | a;
  z[o++] = adler >> 24; z[o++] = adler >> 16; z[o++] = adler >> 8; z[o++] = adler;

  FILE* f = fopen(path, "wb");
  if (!f) { delete[] raw; delete[] z; return false; }
  static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  fwrite(sig, 1, 8, f);
  uint8_t ihdr[13] = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w,
                      (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h,
                      8, 2, 0, 0, 0};
  chunk(f, "IHDR", ihdr, 13);
  chunk(f, "IDAT", z, o);
  chunk(f, "IEND", nullptr, 0);
  fclose(f);
  delete[] raw;
  delete[] z;
  return true;
}
