#pragma once
#include "app.h"

void santaStart(int cx, int cy, bool arcMode);   // ownship screen position + format
bool santaActive();
void santaDraw();                                // into spr; ends itself after SANTA_MS
void santaFooter();                              // replaces the footer while Santa is up
void santaAutoCheck();                           // call ~once a second: December schedule

bool festiveIsDecember();                        // from the clock, or the last month the unit knew
int  festiveYear();
bool snowEnabled();
void snowDraw();                                 // into spr
