#pragma once
#include "app.h"

void adsbStart();                          // starts the background fetch task (core 0)
void adsbSnapshot(TrafficSnapshot& out);   // thread-safe copy of the latest data
