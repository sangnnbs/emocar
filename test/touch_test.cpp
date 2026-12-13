// touch_test.cpp — the touch pad's gesture logic on the host, against a fake clock.
//
// touchStep() takes the pad's level and the time, so it runs here with no pin. Each
// scenario plays a level for some milliseconds at a loop period and collects the events.
//
//   cd test && make test
#include <cstdint>
#include <cstdio>
#include <vector>

uint32_t millis() { return 0; }                  // the stub Arduino.h declares it

#include "touch.cpp"

static const TouchTimes T = { TOUCH_TAP_MAX_MS, TOUCH_TAP_GAP_MS, TOUCH_HOLD_MS, TOUCH_LONG_MS };
static const int GAP = TOUCH_TAP_GAP_MS;

static TouchState st;
static uint32_t now;
static std::vector<TouchEvent> seen;
static int stepMs = 5;                           // loop period

// A car that booted with the pad untouched.
static void reset(int step = 5) {
  st = TouchState{}; now = 1000; seen.clear(); stepMs = step;
  touchStep(st, false, now, T);
}

static void play(bool level, int ms) {
  for (int t = 0; t < ms; t += stepMs) {
    now += stepMs;
    TouchEvent e = touchStep(st, level, now, T);
    if (e != TOUCH_NONE) seen.push_back(e);
  }
}
static void tap(int ms = 150, int pause = 150) { play(true, ms); play(false, pause); }

static int failures;
static void expect(const char *name, std::vector<TouchEvent> want) {
  bool ok = seen == want;
  printf("%s %s\n", ok ? "ok  " : "FAIL", name);
  if (!ok) {
    failures++;
    printf("     got:");
    for (TouchEvent e : seen) printf(" [%s]", touchEventName(e));
    printf("\n     want:");
    for (TouchEvent e : want) printf(" [%s]", touchEventName(e));
    printf("\n");
  }
}

int main() {
  // ---- taps
  reset(); play(false, 5000);
  expect("nothing touched: no event", {});

  reset(); tap();
  expect("one tap: nothing yet, more may follow", {});
  play(false, GAP);
  expect("...then tap, once the gap has passed", {TOUCH_TAP});

  reset(); tap(); tap(); play(false, GAP);
  expect("two taps: double tap", {TOUCH_DOUBLE});

  reset(); tap(); tap(); play(true, 150); play(false, 40);
  expect("three taps: triple tap at the third release, no waiting", {TOUCH_TRIPLE});
  play(false, 2000);
  expect("...and nothing after it", {TOUCH_TRIPLE});

  reset(); tap(); tap(); tap(); tap(); play(false, GAP);
  expect("four taps: triple tap, then a tap", {TOUCH_TRIPLE, TOUCH_TAP});

  reset(); tap(150, GAP + 100); tap(150, GAP + 100); tap(150, GAP + 100);
  expect("three slow taps, each after the gap: three taps, not a triple", {TOUCH_TAP, TOUCH_TAP, TOUCH_TAP});

  reset(); tap(TOUCH_TAP_MAX_MS - 20); tap(TOUCH_TAP_MAX_MS - 20); tap(TOUCH_TAP_MAX_MS - 20);
  expect("three taps just under the tap limit: triple tap", {TOUCH_TRIPLE});

  reset(); tap(440, 200); tap(400, 200); tap(440, 200);
  expect("three taps as long as the ones measured on the car: triple tap", {TOUCH_TRIPLE});

  // ---- holds
  reset(); play(true, 1200); play(false, GAP + 200);
  expect("1.2 s touch: a hold given up, no event", {});

  reset(); play(true, TOUCH_HOLD_MS + 300);
  expect("still touched at the hold time: hold ready, once", {TOUCH_HOLD_READY});
  play(false, 200);
  expect("...then hold at the release", {TOUCH_HOLD_READY, TOUCH_HOLD});

  reset(); play(true, TOUCH_LONG_MS - 200); play(false, 200);
  expect("released just before the long hold: hold", {TOUCH_HOLD_READY, TOUCH_HOLD});

  reset(); play(true, TOUCH_LONG_MS + 50);
  expect("still touched at the long hold time: long hold, at once", {TOUCH_HOLD_READY, TOUCH_LONG});
  play(true, 3000); play(false, 500);
  expect("...and nothing more, held on or released", {TOUCH_HOLD_READY, TOUCH_LONG});

  reset(); tap(); tap(); play(true, TOUCH_HOLD_MS + 300); play(false, GAP + 200);
  expect("two taps then a hold: the hold only, the taps are dropped", {TOUCH_HOLD_READY, TOUCH_HOLD});

  reset(); tap(); tap(); play(true, 1200); play(false, GAP + 200);
  expect("two taps then a hold given up: nothing", {});

  reset(); play(true, TOUCH_LONG_MS + 50); play(false, 300); tap(); play(false, GAP);
  expect("a tap after a long hold is a tap again", {TOUCH_HOLD_READY, TOUCH_LONG, TOUCH_TAP});

  // ---- noise and timing
  reset(); play(true, 10); play(false, GAP + 500);
  expect("10 ms spike: no event", {});

  reset(); play(true, 500); play(false, 10); play(true, 500); play(false, GAP + 200);
  expect("10 ms drop-out inside a touch: one touch (1 s, no event), not two taps", {});

  reset(); tap(); play(true, 10); play(false, GAP + 200);
  expect("a spike after a tap doesn't make it a double tap", {TOUCH_TAP});

  reset(40); tap(160, 160); tap(160, 160); tap(160, 160);
  expect("slow loop (40 ms): three 160 ms taps are still a triple tap", {TOUCH_TRIPLE});

  reset(); play(true, 100); stepMs = 9000; play(true, 9000); stepMs = 5; play(true, 100);
  expect("a loop stalled past both hold times: long hold only, no hold ready after it", {TOUCH_LONG});

  reset(); now = 0xFFFFFF00u; touchStep(st, false, now, T);
  play(true, TOUCH_HOLD_MS + 500); play(false, 200);
  expect("millis() wrapping during a hold: hold", {TOUCH_HOLD_READY, TOUCH_HOLD});

  // ---- a pad already touched at boot
  st = TouchState{}; now = 1000; seen.clear(); stepMs = 5;
  play(true, TOUCH_LONG_MS + 2000);
  expect("touched since boot (finger or shorted wire): nothing, however long", {});
  play(false, 300); tap(); tap(); tap();
  expect("...and once let go, gestures work", {TOUCH_TRIPLE});

  reset(); tap();
  bool len = st.heldMs >= 140 && st.heldMs <= 160;
  printf("%s the length of the last touch is kept (%lu ms)\n", len ? "ok  " : "FAIL",
         (unsigned long)st.heldMs);
  failures += !len;

  printf("\n%s\n", failures ? "FAILED" : "all touch tests passed");
  return failures ? 1 : 0;
}
