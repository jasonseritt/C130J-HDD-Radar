#pragma once
#include "app.h"

void hddBegin();                                   // set geometry from g_set.mode
void hddDraw(const TrafficSnapshot& s);            // draw one frame into spr
bool hddInSantaZone(int x, int y);                // touch on the heading box?
void hddStartSanta();
void hddMessage(const char* big, const char* l2, const char* l3);  // status screen (direct to tft)
