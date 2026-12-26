// anim.h — non-blocking .qgif player, one animation per CarState.
// Each state plays /anim<N>.qgif from LittleFS when present and valid, else the
// PROGMEM placeholder from anim_data.h.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "motion.h"

// .qgif header, either container version:
//   v2: "QGF2" | u8 format | u16 w | u16 h | u16 frames | u16 delay[frames] | frames
//   v1 (mono1 only): u8 frames | u16 w | u16 h | u16 delay[frames] | frames
struct QgifInfo {
  uint16_t frames;
  uint32_t headerLen;    // bytes before the delay table (5 = v1, 11 = v2)
  uint32_t dataOff;      // first frame byte
};

// Validate a header against this build's display profile and the total file length.
#define QGIF_HDR_MAX 11
bool qgifParse(const uint8_t *hdr, uint32_t fileLen, QgifInfo &out);
// Same, for a LittleFS file. `size` is the file length when it opened.
bool qgifCheckFile(const char *path, QgifInfo &out, uint32_t &size);
const char *dispFormatName();                               // "mono1" | "gray4" | "rgb565"
void animSlotPath(int slot, char *buf, size_t n);

void animBegin();                                           // display init + validate all slots
void animMessage(const char *l1, const char *l2 = "", const char *l3 = "");
void animShow(CarState s);                                  // switch animation (restarts at frame 0)
void animTick();                                            // call every loop
void animReload(int slot);                                  // revalidate a slot after an upload
bool animSlotInfo(int slot, uint16_t &frames, uint32_t &bytes); // true if a valid file backs the slot
uint32_t animSlotRev(int slot);                              // changes whenever the slot is replaced
bool animBuiltin(int slot, const uint8_t *&data, uint32_t &len); // the slot's PROGMEM .qgif, if valid

// A moment the car marks with a picture instead of words: SCREEN_PATH_FMT when the Go server
// pushed one (SCREEN in cmd.h), else the built-in from screen_data.h. Append-only: a pushed
// file keeps its meaning by index, and utils/tools/mkscreens.go and the server list these in this order.
enum Screen : uint8_t {
  SCR_HOLD_ON,     // the pad held to TOUCH_HOLD_MS: letting go switches the WiFi on
  SCR_HOLD_OFF,    // ...switches it off
  SCR_WIFI_ON,     // the WiFi came on and is joining
  SCR_WIFI_OFF,
  SCR_SETUP,       // the setup hotspot is open: scan the sticker
  SCR_RECEIVING,   // a GIF is arriving
  SCR_UPDATED,     // new firmware accepted, restarting
  SCREEN_COUNT
};
void animScreen(Screen s);                                  // plays until the next animShow() or animMessage()
bool animScreenInfo(int s, uint16_t &frames, uint32_t &bytes);   // true if a pushed file backs it
void animScreenPath(int s, char *buf, size_t n);
bool animScreenBuiltin(int s, const uint8_t *&data, uint32_t &len);
void animScreenRemove(int s);                               // back to the built-in
bool animScreenCommitTmp(int s, uint32_t len, QgifInfo &info, char *err, size_t errLen);

// Uploads (USB and WiFi) land in ANIM_TMP_PATH, then animCommitTmp checks the file is a
// `len`-byte .qgif for this display and renames it over the slot. On false, `err` says why
// and the temp file is gone.
bool animUploadLenOk(uint32_t len);
bool animCommitTmp(int slot, uint32_t len, QgifInfo &info, char *err, size_t errLen);

// The startup screen: BOOT_ANIM_PATH, at most BOOT_MAX_FRAMES, looping from power-on until
// the first animShow(). It arrives over USB only (cmd.cpp BOOT), through the same tmp file.
bool animShowBoot();
bool animBootInfo(uint16_t &frames, uint32_t &bytes);
void animBootRemove();
bool animBootCommitTmp(uint32_t len, QgifInfo &info, char *err, size_t errLen);
