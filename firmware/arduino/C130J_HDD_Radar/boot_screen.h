#pragma once
#include "app.h"

// C-130J CMDU power-up page (colour bars, SN, swatches, checksums,
// holiday greeting, heartbeat dials). Drawn directly to the TFT in 16-bit colour.
void cmduDrawStatic();
void cmduAnimateFrame(uint32_t elapsedMs);   // bar wipe + heartbeat needles
void cmduHoldBar(float frac, uint16_t colour = C_CYAN);   // hold progress bar (0 = clear)
