#pragma once
#include "app.h"

void shatterTrigger(int x, int y);   // freeze the current frame and crack it at (x,y)
bool shatterActive();
void shatterUpdate();                // call every loop while active
