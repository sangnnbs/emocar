// touch.h — the touch pad (TTP223 on PIN_TOUCH): taps and holds, read without blocking.
//
//   TAP / DOUBLE   one or two taps, reported once no further tap follows within tapGapMs
//   TRIPLE         three taps, reported at the third release
//   HOLD_READY     still touched at holdMs: the moment to say "let go now" on the screen
//   HOLD           released between holdMs and longMs
//   LONG           still touched at longMs: reported once, at that moment
//
// A tap is a touch released within tapMaxMs; taps belong together when each begins within
// tapGapMs of the one before ending. A HOLD is reported at the release, not at holdMs: a
// finger on its way to a LONG must not do the HOLD's action first. A touch longer than a
// tap and shorter than a hold is a hold given up: it reports nothing and ends a tap run.
//
// What each gesture does is cfg.touch*Do (TOUCH_*_DO in config.h); the times are cfg too.
#pragma once
#include <stdint.h>

enum TouchEvent : uint8_t {
  TOUCH_NONE, TOUCH_TAP, TOUCH_DOUBLE, TOUCH_TRIPLE, TOUCH_HOLD_READY, TOUCH_HOLD, TOUCH_LONG
};
const char *touchEventName(TouchEvent e);

// What a gesture can be set to do (TOUCH_*_DO). Append only: saved settings hold the number.
enum TouchAction : uint8_t { DO_NOTHING, DO_INFO, DO_WIFI, DO_FORGET, TOUCH_ACTION_COUNT };

struct TouchTimes { uint32_t tapMaxMs, tapGapMs, holdMs, longMs; };

// The gesture logic alone (no pin): feed it the pad's level and the time. Tested on the
// host in test/touch_test.cpp.
struct TouchState {
  bool raw, down, armed, readySent, longSent;
  uint8_t taps;          // taps so far in the current run
  uint32_t rawSince;     // when the level last changed
  uint32_t downSince;    // when the current touch began
  uint32_t upSince;      // when the last touch ended
  uint32_t heldMs;       // length of the last finished touch
};
TouchEvent touchStep(TouchState &t, bool level, uint32_t now, const TouchTimes &c);

void touchBegin();
TouchEvent touchPoll(uint32_t now);   // call every loop; the times come from cfg
uint32_t touchHeldMs(uint32_t now);   // how long the pad has been touched; 0 = not touched
uint32_t touchLastMs();               // length of the last finished touch
