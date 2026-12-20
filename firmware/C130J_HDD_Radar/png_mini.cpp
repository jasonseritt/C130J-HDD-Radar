#include "png_mini.h"
#if !defined(PNG_MINI_HOST)
#include <Arduino.h>     // brings in sdkconfig (CONFIG_IDF_TARGET_*)
#endif
#if defined(PNG_MINI_HOST) || defined(CONFIG_IDF_TARGET_ESP32S3)   // 3.5" build only
#include <string.h>
#include <stdlib.h>

#if defined(PNG_MINI_HOST)
  #include <zlib.h>
  #define PM_MALLOC(n) malloc(n)
  static bool pmInflate(const uint8_t* src, size_t srcLen, uint8_t* dst, size_t dstLen) {
    uLongf out = dstLen;
    return uncompress(dst, &out, src, srcLen) == Z_OK && out == dstLen;
  }
#else
  #include <Arduino.h>
  #include <esp_heap_caps.h>
  #include "esp32s3/rom/miniz.h"
  // Big buffers live in PSRAM.
  #define PM_MALLOC(n) heap_caps_malloc((n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
  static bool pmInflate(const uint8_t* src, size_t srcLen, uint8_t* dst, size_t dstLen) {
    // ROM miniz; ~11 KB decompressor state on the calling task's stack.
    size_t n = tinfl_decompress_mem_to_mem(dst, dstLen, src, srcLen, TINFL_FLAG_PARSE_ZLIB_HEADER);
    return n == dstLen;
  }
#endif

static uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

static inline uint8_t paeth(int a, int b, int c) {
  int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
  if (pa <= pb && pa <= pc) return (uint8_t)a;
  return (uint8_t)(pb <= pc ? b : c);
}

// Errors: -1 not PNG, -2 bad chunk, -3 unsupported format, -4 size mismatch,
//         -5 out of memory, -6 inflate failed, -7 bad filter, -8 no data
int pngDecodeClasses(const uint8_t* png, size_t len, int expectW, int expectH,
                     uint8_t* out, PngClassify classify) {
  static const uint8_t SIG[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
  if (len < 33 || memcmp(png, SIG, 8) != 0) return -1;

  uint32_t w = 0, h = 0; uint8_t depth = 0, ctype = 0, interlace = 0;
  uint8_t pal[256][4]; int palN = 0;
  for (int i = 0; i < 256; i++) { pal[i][0] = pal[i][1] = pal[i][2] = 0; pal[i][3] = 255; }
  int trnsGrey = -1;

  // pass 1: header, palette, total IDAT size
  size_t idatTotal = 0, pos = 8;
  while (pos + 12 <= len) {
    uint32_t n = be32(png + pos);
    const uint8_t* type = png + pos + 4;
    const uint8_t* d = png + pos + 8;
    if (n > len - pos - 12) return -2;
    if (!memcmp(type, "IHDR", 4) && n >= 13) {
      w = be32(d); h = be32(d + 4); depth = d[8]; ctype = d[9]; interlace = d[12];
    } else if (!memcmp(type, "PLTE", 4)) {
      palN = (int)(n / 3); if (palN > 256) palN = 256;
      for (int i = 0; i < palN; i++) { pal[i][0] = d[i * 3]; pal[i][1] = d[i * 3 + 1]; pal[i][2] = d[i * 3 + 2]; }
    } else if (!memcmp(type, "tRNS", 4)) {
      if (ctype == 3) for (uint32_t i = 0; i < n && i < 256; i++) pal[i][3] = d[i];
      else if (ctype == 0 && n >= 2) trnsGrey = (d[0] << 8) | d[1];
    } else if (!memcmp(type, "IDAT", 4)) {
      idatTotal += n;
    } else if (!memcmp(type, "IEND", 4)) break;
    pos += 12 + n;
  }
  if ((int)w != expectW || (int)h != expectH) return -4;
  if (interlace) return -3;
  int chans;
  switch (ctype) {
    case 0: chans = 1; break;
    case 2: chans = 3; break;
    case 3: chans = 1; break;
    case 4: chans = 2; break;
    case 6: chans = 4; break;
    default: return -3;
  }
  if (ctype == 3 ? !(depth == 1 || depth == 2 || depth == 4 || depth == 8) : depth != 8) return -3;
  if (idatTotal == 0) return -8;

  // pass 2: gather the zlib stream
  uint8_t* z = (uint8_t*)PM_MALLOC(idatTotal);
  if (!z) return -5;
  size_t zl = 0; pos = 8;
  while (pos + 12 <= len) {
    uint32_t n = be32(png + pos);
    if (!memcmp(png + pos + 4, "IDAT", 4)) { memcpy(z + zl, png + pos + 8, n); zl += n; }
    if (!memcmp(png + pos + 4, "IEND", 4)) break;
    pos += 12 + n;
  }

  size_t bpp = (ctype == 3) ? 1 : (size_t)chans;                 // filter byte distance
  size_t stride = (ctype == 3) ? (w * depth + 7) / 8 : w * chans;
  size_t rawLen = (stride + 1) * h;
  uint8_t* raw = (uint8_t*)PM_MALLOC(rawLen);
  if (!raw) { free(z); return -5; }
  bool ok = pmInflate(z, zl, raw, rawLen);
  free(z);
  if (!ok) { free(raw); return -6; }

  // unfilter in place, row by row, then classify
  uint8_t* prev = nullptr;
  for (uint32_t y = 0; y < h; y++) {
    uint8_t* row = raw + y * (stride + 1);
    uint8_t f = row[0];
    uint8_t* p = row + 1;
    switch (f) {
      case 0: break;
      case 1: for (size_t i = bpp; i < stride; i++) p[i] += p[i - bpp]; break;
      case 2: if (prev) for (size_t i = 0; i < stride; i++) p[i] += prev[i]; break;
      case 3:
        for (size_t i = 0; i < stride; i++) {
          int a = i >= bpp ? p[i - bpp] : 0, b = prev ? prev[i] : 0;
          p[i] += (uint8_t)((a + b) >> 1);
        }
        break;
      case 4:
        for (size_t i = 0; i < stride; i++) {
          int a = i >= bpp ? p[i - bpp] : 0, b = prev ? prev[i] : 0, c = (prev && i >= bpp) ? prev[i - bpp] : 0;
          p[i] += paeth(a, b, c);
        }
        break;
      default: free(raw); return -7;
    }
    uint8_t* o = out + y * w;
    for (uint32_t x = 0; x < w; x++) {
      uint8_t r, g, b, a = 255;
      switch (ctype) {
        case 6: r = p[x * 4]; g = p[x * 4 + 1]; b = p[x * 4 + 2]; a = p[x * 4 + 3]; break;
        case 2: r = p[x * 3]; g = p[x * 3 + 1]; b = p[x * 3 + 2]; break;
        case 4: r = g = b = p[x * 2]; a = p[x * 2 + 1]; break;
        case 0: r = g = b = p[x]; if (trnsGrey == r) a = 0; break;
        default: {                                     // palette
          int idx;
          if (depth == 8) idx = p[x];
          else { int per = 8 / depth, sh = 8 - depth * (1 + x % per); idx = (p[x / per] >> sh) & ((1 << depth) - 1); }
          r = pal[idx][0]; g = pal[idx][1]; b = pal[idx][2]; a = pal[idx][3];
        }
      }
      o[x] = classify(r, g, b, a);
    }
    prev = p;
  }
  free(raw);
  return 0;
}

#endif
