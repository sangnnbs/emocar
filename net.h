// net.h — the car on WiFi.
// The radio is off at power-on and comes on from the touch pad or the USB `WIFI ON`
// (net.cpp says which restarts keep it on). On: the car joins the saved WiFi. Nothing
// saved, or no join within WIFI_JOIN_MS: the setup hotspot opens (the printed QR joins it),
// the setup page picks the home WiFi, the car saves it, the hotspot closes and the OLED
// shows the IP.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "anim.h"

void netBegin();              // name, routes, and the radio if this boot keeps it on
void netTick(uint32_t now);   // call every loop: web server, join progress, message timeout

bool netIsOn();
const char *netModeName();    // "off" | "setup" | "joining" | "online"
bool netBusy();               // an update is arriving or the car is about to restart
// These three return false, and do nothing, while netBusy().
bool netSetOn(bool on);       // radio on (join the saved WiFi, or open setup) or off
bool netForget();             // clear the saved WiFi and open the setup hotspot
void netShowInfo();           // name, address and firmware on the OLED for WIFI_IP_SHOW_MS
// A message the face replaces after WIFI_IP_SHOW_MS.
void netShowMsg(const char *l1, const char *l2 = "", const char *l3 = "");
void netShowScreen(Screen s);   // ...and a picture screen (anim.h), for as long

// The car's name: its hotspot and its <name>.local address. emocar-xxxx from the chip ID
// until one is saved. A new name is saved, then the car restarts into it a second later.
const char *netName();
bool netSetName(const char *name, char *err, size_t n);
