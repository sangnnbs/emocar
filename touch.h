// touch.h — the touch pad (TTP223 on PIN_TOUCH): taps and holds, read without blocking.
//
//   TAP    touched, released within TOUCH_TAP_MAX_MS
//   HOLD   released between TOUCH_HOLD_MS and TOUCH_LONG_MS
//   LONG   still touched at TOUCH_LONG_MS: reported once, at that moment
//
// A HOLD is reported at the release, not at TOUCH_HOLD_MS: a finger on its way to a LONG
// must not do the HOLD's action first. A touch longer than a tap and shorter than a hold
// is a hold given up, and reports nothing.
#pragma once
#include <stdint.h>

enum TouchEvent : uint8_t { TOUCH_NONE, TOUCH_TAP, TOUCH_HOLD, TOUCH_LONG };
const char *touchEventName(TouchEvent e);

// The gesture logic alone (no pin): feed it the pad's level and the time. Tested on the
// host in test/touch_test.cpp.
struct TouchState {
  bool raw, down, longSent;
  uint32_t rawSince;     // when the level last changed
  uint32_t downSince;    // when the current touch began
  uint32_t heldMs;       // length of the last finished touch
};
TouchEvent touchStep(TouchState &t, bool level, uint32_t now);

void touchBegin();
TouchEvent touchPoll(uint32_t now);   // call every loop
uint32_t touchHeldMs(uint32_t now);   // how long the pad has been touched; 0 = not touched
uint32_t touchLastMs();               // length of the last finished touch
