#pragma once
#include "app.h"

void adsbStart();                          // starts the background fetch task (core 0)
void adsbSnapshot(TrafficSnapshot& out);   // thread-safe copy of the latest data
#if DEVICE_MENU
String adsbFeedHost();                      // host of the feed in use (info screen)
void adsbStatus(uint8_t& n, uint32_t& lastOkMs, bool& ok, int16_t& lastErr);   // without copying tracks
#endif
