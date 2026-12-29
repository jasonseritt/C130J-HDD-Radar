#pragma once
// Alert sounds through the ES8311 codec and the board's speaker (3.5" desktop build).
#include "app.h"
#if SND_FEATURES

enum SndId { SND_DING, SND_KLAXON };

void sndBegin();             // codec + I2S; safe to call if the codec is missing
void sndPlay(SndId id, bool force = false);   // queued, plays in the background; KLAXON / CHIME menu switches unless forced
bool sndOk();                // codec answered at start-up

#endif
