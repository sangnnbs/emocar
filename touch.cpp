// touch.cpp — see touch.h.
#include <Arduino.h>
#include "config.h"
#include "touch.h"

const char *touchEventName(TouchEvent e) {
  switch (e) {
    case TOUCH_TAP:  return "tap";
    case TOUCH_HOLD: return "hold";
    case TOUCH_LONG: return "long hold";
    default:         return "none";
  }
}

TouchEvent touchStep(TouchState &t, bool level, uint32_t now) {
  if (level != t.raw) { t.raw = level; t.rawSince = now; }

  // A level counts once it has stayed TOUCH_DEBOUNCE_MS: a spike on the wire is no touch.
  if (t.raw != t.down && now - t.rawSince >= TOUCH_DEBOUNCE_MS) {
    t.down = t.raw;
    if (t.down) { t.downSince = t.rawSince; t.longSent = false; return TOUCH_NONE; }
    t.heldMs = t.rawSince - t.downSince;         // up to the moment the finger left
    if (t.longSent) return TOUCH_NONE;
    if (t.heldMs <= TOUCH_TAP_MAX_MS) return TOUCH_TAP;
    if (t.heldMs >= TOUCH_HOLD_MS) return TOUCH_HOLD;
    return TOUCH_NONE;
  }
  if (t.down && !t.longSent && now - t.downSince >= TOUCH_LONG_MS) {
    t.longSent = true;
    return TOUCH_LONG;
  }
  return TOUCH_NONE;
}

#ifdef ARDUINO
static TouchState st;

// Pulled down: a car with no pad wired reads "not touched" forever.
void touchBegin() { pinMode(PIN_TOUCH, INPUT_PULLDOWN); }

TouchEvent touchPoll(uint32_t now) {
  return touchStep(st, digitalRead(PIN_TOUCH) == HIGH, now);
}

uint32_t touchHeldMs(uint32_t now) { return st.down ? now - st.downSince : 0; }
uint32_t touchLastMs() { return st.heldMs; }
#endif
