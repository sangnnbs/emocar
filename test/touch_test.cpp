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

static TouchState st;
static uint32_t now;
static std::vector<TouchEvent> seen;
static int stepMs = 5;                           // loop period

static void reset(int step = 5) { st = TouchState{}; now = 1000; seen.clear(); stepMs = step; }

static void play(bool level, int ms) {
  for (int t = 0; t < ms; t += stepMs) {
    now += stepMs;
    TouchEvent e = touchStep(st, level, now);
    if (e != TOUCH_NONE) seen.push_back(e);
  }
}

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
  reset(); play(false, 5000);
  expect("nothing touched: no event", {});

  reset(); play(true, 150); play(false, 200);
  expect("150 ms touch: tap", {TOUCH_TAP});

  reset(); play(true, 150);
  expect("a tap is reported at the release, not before", {});

  reset(); play(true, TOUCH_TAP_MAX_MS - 20); play(false, 200);
  expect("just under the tap limit: tap", {TOUCH_TAP});

  reset(); play(true, 1200); play(false, 200);
  expect("1.2 s touch: a hold given up, no event", {});

  reset(); play(true, TOUCH_HOLD_MS + 300);
  expect("held past the hold time: nothing until the release", {});
  play(false, 200);
  expect("...then hold at the release", {TOUCH_HOLD});

  reset(); play(true, TOUCH_LONG_MS - 200); play(false, 200);
  expect("released just before the long hold: hold", {TOUCH_HOLD});

  reset(); play(true, TOUCH_LONG_MS + 50);
  expect("still touched at the long hold time: long hold, at once", {TOUCH_LONG});
  play(true, 3000); play(false, 500);
  expect("...and nothing more, held on or released", {TOUCH_LONG});

  reset(); play(true, 10); play(false, 500);
  expect("10 ms spike: no event", {});

  reset(); play(true, 500); play(false, 10); play(true, 500); play(false, 200);
  expect("10 ms drop-out inside a touch: one touch (1 s, no event), not two taps", {});

  reset(); play(true, 150); play(false, 200); play(true, 150); play(false, 200);
  expect("two taps: two taps", {TOUCH_TAP, TOUCH_TAP});

  reset(); play(true, TOUCH_LONG_MS + 50); play(false, 300); play(true, 150); play(false, 200);
  expect("a tap after a long hold is a tap again", {TOUCH_LONG, TOUCH_TAP});

  reset(40); play(true, 160); play(false, 200);
  expect("slow loop (40 ms): a 160 ms tap is still a tap", {TOUCH_TAP});

  reset(); now = 0xFFFFFF00u; play(true, TOUCH_HOLD_MS + 500); play(false, 200);
  expect("millis() wrapping during a hold: hold", {TOUCH_HOLD});

  reset(); play(true, 150); play(false, 200);
  bool len = st.heldMs >= 140 && st.heldMs <= 160;
  printf("%s the length of the last touch is kept (%lu ms)\n", len ? "ok  " : "FAIL",
         (unsigned long)st.heldMs);
  failures += !len;

  printf("\n%s\n", failures ? "FAILED" : "all touch tests passed");
  return failures ? 1 : 0;
}
