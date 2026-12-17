#pragma once
// Power-up software update from the project's GitHub Pages site.
//
//  * One check per power-up, right after WiFi connects. Nothing else is sent.
//  * The update file (update.json) is signed with the project's private key;
//    the unit checks that signature with the public key below before it
//    downloads anything, and checks the download's SHA-256 before installing.
//  * New firmware has to prove itself (reach the internet, or run 2 minutes).
//    If it reboots before that, the bootloader switches back to the old
//    firmware, which then remembers not to install that version again.

void updaterBootInit();          // early in setup(): notice a rolled-back update
bool updaterCheck();             // after WiFi: may show the prompt, install and restart. true = checked OK
void updaterTick(bool netOk);    // about once a second from loop(): confirms a fresh update
const char* updaterVersion();    // FW_VERSION
