#pragma once
// Minimal PNG decoder for the weather radar image (3.5" desktop build).
// Handles non-interlaced 8-bit greyscale, RGB, RGBA, grey+alpha, and palette
// images (1/2/4/8-bit). Each pixel is passed to a classifier and only the class
// byte is kept, so a 320x320 image ends up as 100 KB of classes.
// Inflate uses the ESP32 ROM's miniz (no extra library); the host test uses zlib.
#include <stdint.h>
#include <stddef.h>

typedef uint8_t (*PngClassify)(uint8_t r, uint8_t g, uint8_t b, uint8_t a);

// Returns 0 on success, otherwise a negative error code (see png_mini.cpp).
// out must hold expectW * expectH bytes; the image must be exactly that size.
int pngDecodeClasses(const uint8_t* png, size_t len, int expectW, int expectH,
                     uint8_t* out, PngClassify classify);
