// touch.cpp — see touch.h.
#include <Arduino.h>
#include "config.h"
#include "touch.h"

const char *touchEventName(TouchEvent e) {
  switch (e) {
    case TOUCH_TAP:        return "tap";
    case TOUCH_DOUBLE:     return "double tap";
    case TOUCH_TRIPLE:     return "triple tap";
    case TOUCH_HOLD_READY: return "hold ready";
    case TOUCH_HOLD:       return "hold";
    case TOUCH_LONG:       return "long hold";
    default:               return "none";
  }
}

TouchEvent touchStep(TouchState &t, bool level, uint32_t now, const TouchTimes &c) {
  // A pad already touched at boot (a finger, or a shorted wire) is not a gesture: nothing
  // counts until it has read "not touched" once.
  if (!t.armed) {
    if (level) return TOUCH_NONE;
    t.armed = true;
    t.raw = false; t.rawSince = now;
  }
  if (level != t.raw) { t.raw = level; t.rawSince = now; }

  // A level counts once it has stayed TOUCH_DEBOUNCE_MS: a spike on the wire is no touch.
  if (t.raw != t.down && now - t.rawSince >= TOUCH_DEBOUNCE_MS) {
    t.down = t.raw;
    if (t.down) {
      t.downSince = t.rawSince;
      t.readySent = t.longSent = false;
      return TOUCH_NONE;
    }
    t.upSince = t.rawSince;                      // the moment the finger left
    t.heldMs = t.upSince - t.downSince;
    if (t.heldMs <= c.tapMaxMs) {
      if (++t.taps < 3) return TOUCH_NONE;       // one or two: wait and see if more follow
      t.taps = 0;
      return TOUCH_TRIPLE;
    }
    t.taps = 0;
    return !t.longSent && t.heldMs >= c.holdMs ? TOUCH_HOLD : TOUCH_NONE;
  }

  if (t.down) {
    uint32_t held = now - t.downSince;
    if (!t.longSent && held >= c.longMs) {
      t.longSent = t.readySent = true; t.taps = 0;
      return TOUCH_LONG;
    }
    if (!t.readySent && held >= c.holdMs) { t.readySent = true; t.taps = 0; return TOUCH_HOLD_READY; }
  } else if (t.taps && !t.raw && now - t.upSince >= c.tapGapMs) {
    TouchEvent e = t.taps == 1 ? TOUCH_TAP : TOUCH_DOUBLE;
    t.taps = 0;
    return e;
  }
  return TOUCH_NONE;
}

#ifdef ARDUINO
#include "cfg.h"

static TouchState st;

// Pulled down: a car with no pad wired reads "not touched" forever.
void touchBegin() { pinMode(PIN_TOUCH, INPUT_PULLDOWN); }

TouchEvent touchPoll(uint32_t now) {
  TouchTimes c = { cfg.touchTapMaxMs, cfg.touchTapGapMs, cfg.touchHoldMs, cfg.touchLongMs };
  return touchStep(st, digitalRead(PIN_TOUCH) == HIGH, now, c);
}

uint32_t touchHeldMs(uint32_t now) { return st.down ? now - st.downSince : 0; }
uint32_t touchLastMs() { return st.heldMs; }
#endif
