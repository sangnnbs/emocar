// cmd.h — line-framed command protocol over USB serial, spoken by the Go server in server/:
//   STATUS          -> OK {fw, api, slot files, heap, uptime, wifi, display profile}
//   ZERO            -> OK; the telemetry orientation restarts from the current pose
//   TELEM <s>       -> (no reply) stream telemetry for <s> seconds, 0 stops; see telem.h
//   GET <n>         -> OK <len> + <len> raw bytes of the slot's .qgif
//   PUT <n> <len>   -> READY <chunk>, then the payload a chunk at a time, each
//                      answered ACK <got> once it is on flash, then OK <bytes>
//   CFG             -> OK {"cur":{NAME:value,...},"def":{...}}  (state conditions, cfg.h)
//   CFG SET NAME=v NAME=v ...  -> the same, after applying and saving all of them;
//                      ERR <why> and nothing changed if any one is rejected
//   CFG RESET       -> the same, back to the config.h defaults
//   NAME            -> OK <name>: the hotspot and <name>.local name
//   NAME <name>     -> OK <name>, saved, and the car restarts into it a second later;
//                      ERR <why> for anything but 1-15 of a-z 0-9 -
//   WIFI            -> OK off|setup|joining|online
//   WIFI ON|OFF     -> the same, after switching the radio (what the touch pad's hold does)
//   BOOT            -> OK <frames> <bytes>: the startup screen, 0 0 = none
//   BOOT <len> | GET | DEL  -> as PUT / as GET / OK, for the startup screen
//   SCREEN <n> [<len> | GET | DEL]  -> the same four for picture screen n (enum Screen in
//                      anim.h); none = the built-in, which GET then sends
// A line longer than CMD_LINE_MAX is answered ERR and ignored, never cut short.
// Replies start with OK / ERR / READY / ACK; any other line is telemetry or a debug log.
// A PUT blocks the loop for the transfer. The same slots take uploads over WiFi (net.cpp).
#pragma once
#include <stddef.h>

void cmdPoll();   // call every loop
int statusJson(char *buf, size_t n);   // the STATUS body, also served at GET /status over WiFi
