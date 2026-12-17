#pragma once
#include "app.h"

void demoStart();                          // seed aircraft + start the 1 Hz sim task
void demoSnapshot(TrafficSnapshot& out);
// exposed for testing
void demoInit();
void demoTick(float dt);
void demoPublish();
