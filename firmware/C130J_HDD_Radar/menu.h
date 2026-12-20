#pragma once
// On-device settings menu (DEVICE_MENU in config.h). Opened by holding a finger
// on the radar; every change applies and saves on the spot, with no phone or reboot
// (except LIVE/DEMO and WIFI SETUP, which restart the unit to switch networks).
#include "app.h"
#if DEVICE_MENU

enum MenuResult { MENU_CLOSED, MENU_SANTA };

MenuResult menuRun();                                  // blocking; returns when the menu closes
void menuDrawHoldRing(int x, int y, float frac);       // "keep holding" feedback on the radar frame
bool menuTakePortalRequest();                          // true once after "WIFI SETUP" was chosen

#endif
