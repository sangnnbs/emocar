# emocar — design notes

The reasoning behind the code, moved out of the source comments and the README. Dates are
when a fix was measured or made.

## State machine at a glance

Priority DIZZY > HAPPY > FAST > NORMAL. HAPPY says *where the car is*, and while it is held
FAST doesn't apply — so FAST only ever has to describe a car on a surface. DIZZY sits above
it because a shake happens in a hand: below HAPPY it could never show. Every condition has hysteresis (`*_EXIT_*`) and must hold long enough to
prove itself: a fingernail is louder than anything the car does, and only its shortness
tells it apart. The ladder itself is fast going up (`ENTER_HOLD_MS`) and slow coming down
(`EXIT_HOLD_MS`), so a reaction is instant and a feeling wears off.

Raw samples pass a median-of-3 despike first (`DESPIKE_MEDIAN3`). Thresholds were measured
on tinicar with the `../L3G4200D` telemetry sketch; retune there and copy, then run the host
tests (below).

**Registered states.** Each state but NORMAL has a flag in config.h (`STATE_FAST`,
`STATE_DIZZY`, `STATE_HAPPY`; DIZZY + HAPPY on as of 2026-10-10). A state switched off never
shows. With HAPPY off, a car held in a hand shows NORMAL, never FAST. The host tests
register all four. With only NORMAL on the gyro is not started at all: the car boots
straight to 🙂 with or without a working gyro (switching a state on from /configs then
reboots it once, to calibrate).

**Live tuning.** The state flags and every threshold below them in config.h are only
defaults: the server's `/configs` page changes them on the running car (`cfg.*`, saved in
`/cfg.bin` on flash, `CFG` commands in cmd.h) and **Export** writes the car's values back
into config.h. The saved file is stamped with a hash of the defaults it was made under, so
flashing a sketch with different defaults drops it — after Export + flash, nothing is lost.

## Animations

Each state plays `/anim<N>.qgif` from LittleFS; if the file is missing or invalid the
code-drawn placeholder face from `anim_data.h` (PROGMEM) is shown instead. Animations are
**uploaded over the USB cable, not compiled in** — see [server/README.md](server/README.md).

The car stores only the four active animations; the GIF library stays on the PC.
Uploaded animations survive power cycles and firmware reflashes (LittleFS is its own
partition). File frames stream from flash 1 KB at a time, so size is bounded by the
partition (896 KB, see `partitions.csv`), not RAM. An upload is capped at 150 frames so four
slots and the upload's temp file fit; a file up to the format's 255 frames still plays.

`mkanim.py` (no args) only regenerates the placeholder `anim_data.h` now.

The player never blocks: a frame is drawn when its delay elapses, and the gyro FIFO (32 samples
= 160 ms at 200 Hz) rides out the ~25 ms an SH1106 frame takes on the bus. A state change
restarts the new animation at frame 0 immediately.

## Picture screens

Seven moments show a picture where the car used to print words (`enum Screen` in anim.h):
the hold cue for WiFi on and for WiFi off, WiFi on, WiFi off, the setup hotspot, a GIF
arriving, and firmware accepted. PLANS.md — H has the table.

- **The picture is `/scr<N>.qgif` when one was pushed, else the built-in** from
  `screen_data.h` (PROGMEM: a still each, a four-frame loop for the two hold cues).
  `utils/tools/mkscreens.go` packs it from the PNGs in `screens/`, one per frame, drawn
  as the panel shows them; to change a picture, edit its PNG and run it. `screens/` is
  local only, like `gifs/`: the repo carries `screen_data.h`, not the PNGs. So a car that was
  only updated shows pictures, and removing a pushed one goes back to the built-in.
- **Pushed over USB only**, with `SCREEN <n>` (cmd.h), from a card on the Go server's page.
  It is the startup screen's path with an index: same temp file, same checks. `SCREEN <n>
  GET` sends the built-in when nothing was pushed, so the page shows what the car shows.
- **At most 7 frames** (`SCREEN_MAX_FRAMES`): two 4 KB flash blocks each, so seven of them
  fit beside four full faces, the upload's temp file and the startup screen. Counted, not
  yet measured on a full car.
- **Same player, same timing**: a screen stays for `WIFI_IP_SHOW_MS` like the text it
  replaced, then the face returns. While a GIF is arriving the loop is blocked, so that
  screen stays on its first frame.
- **The hold cue is a picture only when the hold switches the WiFi.** It loops while the
  pad stays held: the sign builds up when letting go switches the WiFi on, and empties when
  it switches it off. A still would be the same picture as the WiFi on / off screen that
  follows, so the motion is what says "not yet". With the hold set to another action on
  `/configs`, the `HOLD` text stays, since it names the action.
- Index order is append-only, like the states: a pushed file keeps its meaning by number.
  anim.h, `utils/tools/mkscreens.go`, the server's `numScreens` and the page's `SCREENS` list share it.

## Boot, serial and debug log

Boot sequence on the OLED: blank → `CALIBRATING keep still`
(1.5 s, car on the floor; a tap or a bump is fine, being picked up makes it wait) → 🙂.
`CALIB_UI 0` (the default) hides the calibration screen: the panel stays blank through it.
With only NORMAL registered calibration is skipped entirely, so it goes blank → 🙂. `GYRO ERROR` means no ACK at 0x69, wrong WHO_AM_I or no data — see
the checklist in wiring.md. The car keeps retrying every 2 s, so reseating the wire is enough;
no reset needed. During an upload the OLED shows `UPDATING` for a second or two.

Serial (115200) carries the animation upload protocol (`cmd.*`), whose replies are the
lines starting `OK` / `ERR` / `READY` / `ACK`. Production builds print nothing else.
For development, `DEBUG_LOG 1` in config.h adds debug lines: boot, calibration, gyro faults, `>>> OLD -> NEW` on every state
change, and every `DEBUG_PRINT_MS` a line of `gx gy gz | peak |gx| |gy| |gz| | rms |
ctx roll | swings x/y/z spin-ms | state`. Faults also show on the OLED. The sensor stream
for the server's dashboard (`/dashboard`, telem.*) runs only while the server asks for it
(`TELEM`), so a car nobody is watching stays silent.

⚠️ The calibration window is where things go wrong silently: if the car is moving during
those 1.5 s the motion is averaged into the zero-rate bias, and every reading afterwards
carries the offset. A stuck state with a constant non-zero axis at rest is this, not a
sensor fault — reset with the car flat and still.

## Calibration (P4.1)

A bias measured while the car is being *turned* is silently poisoned: the offset is baked
in and every later reading carries it, so the car can sit motionless reading 18 dps and
never return to NORMAL (the "+18.5 dps gz" incident). A tap, a bump of the table or a
rumble through the floor is not that — it rattles the gyro but turns nothing, is brief, and
averages to zero. The old all-samples-steady test threw the whole window away over it.

So the `CALIB_MS` window is cut into `CALIB_BLOCK_MS` blocks, each block is averaged (a
rattle cancels inside it), and the bias is the mean of the blocks within `CALIB_AGREE_DPS`
of the per-axis median. The median is what makes a tap harmless: it cannot move it without
spoiling half the window. A tap spoils a block or two and is outvoted; a hand turns the car
at a different rate every moment, so its blocks never agree. The window rolls one block at
a time, so a disturbance delays calibration and never restarts it.

A gyro that answers on I²C but delivers no samples (a wedged chip does the one without the
other) fails calibration and is re-initialised.

`CALIB_UI 0` (2026-09-26, MVP): the panel shows nothing until the face appears instead of
showing `CALIBRATING`. The `emocar` splash with the pin numbers was dropped for production
on 2026-10-10. `GYRO ERROR` screens are unaffected — those say something is broken,
not that the car is busy.

## Jitter and re-zeroing (P4.2)

Stillness is judged by *jitter* — the wobble around the window mean, i.e. RMS with any
constant offset removed (var = E[g²] − E[g]²) — never by the mean itself. A wrong bias moves
the mean without moving the jitter: the poisoned bias above read +18.5 dps on gz while the
sample-to-sample wobble stayed at ±0.5, so a level test sees a violently spinning car and a
jitter test sees a perfectly still one.

While jitter stays below `REST_JITTER_DPS` for `REZERO_AFTER_MS`, the residual mean leaks
into the bias with time constant `REZERO_TAU_MS`. This corrects temperature drift and —
the reason it exists — lets a car whose bias was poisoned at boot recover by itself once it
is set down, instead of being wrong until the next reset.

## Despike (2026-09-20)

The FIFO hands over an impossible sample every few seconds: one axis off by exactly 256 LSB
(17.9 dps at FS 2000) for exactly one sample, on a car lying untouched on a desk. 256 is one
count in the *high* byte — a torn read, the low byte from one sample and the high byte from
the next. A gyro at rest is where that is most likely, because its raw value hovers around
zero and so crosses the 0xFFFF→0x0000 rollover constantly. CTRL_REG4's BDU bit is the
register-level cure and it is on, but BDU protects the output registers; samples read
through the FIFO do not pass through them.

Measured: 5 spikes in 30 s untouched, every one exactly 256 LSB. One is enough to lift the
50-sample RMS from 0.6 to 2.6 and flip the face to FAST. It is also almost certainly the
"+18.5 dps gz" that poisoned a boot calibration — same magnitude, random axis, car still.

A median of three kills an isolated outlier outright and leaves everything else alone: the
odd one out is never the middle one, and real motion moves all three together. It costs one
sample of lag (5 ms). The history is kept of *raw* samples, so a spike cannot bias the next
two decisions.

## Gyro reset state and watchdog

An ESP32 reset does not power-cycle the gyro, so it still holds whatever the last run left:
FIFO on, stream mode, 32 samples queued and OVRN set (dumped on the bench). `gyroBegin()`
puts it back in the state the callers assume — FIFO off so calibration reads live data, and
bypass mode, which also empties the FIFO so stream mode starts clean.

A wedged sensor is indistinguishable from a perfectly still car by any measure of the data
— zero jitter, zero motion. Only the absence of *new* samples gives it away. Without the
watchdog the car keeps showing whichever face it computed last, which reads as a stuck
emotion rather than a fault (seen four times on the bench in one session). After
`GYRO_TIMEOUT_MS` without samples it shows `GYRO ERROR` and re-inits every `GYRO_RETRY_MS`.

Boot used to `halt()` on a gyro that did not answer, which turned a jostled wire — or a chip
that missed the first boot after a flash — into a manual reset. Same policy now as the
watchdog: say what is wrong, keep trying, come back by itself.

## A panel that lost power

The panel is set up once at boot. Pulled out and plugged back (or a loose wire), it wakes
up switched off with its settings gone, and takes every frame without showing one: a blank
screen until the next reset. The car can't see the plug, but it can ask: a read from the
panel returns its status byte, and bit 6 says "switched off" (measured: `0x02` running,
`0x42` after power-up). Every `DISP_CHECK_MS` `displayTick()` reads it; on "off" it sets the
panel up again and sends the screen U8g2 still holds, so a text screen comes back too.

U8g2's init waits 120 ms on a reset pin this panel doesn't have. With the frame that
follows, that overran the gyro FIFO (160 ms deep), so the wait is skipped here.

## A panel that lost power

The panel is set up once at boot. Pulled out and plugged back (or a loose wire), it wakes
up switched off with its settings gone, and takes every frame without showing one: a blank
screen until the next reset. The car can't see the plug, but it can ask: a read from the
panel returns its status byte, and bit 6 says "switched off" (measured: `0x02` running,
`0x42` switched off). Every `DISP_CHECK_MS` `displayTick()` reads it; on "off" it sets the
panel up again and sends the screen U8g2 still holds, so a text screen comes back too.

U8g2's init waits 120 ms on a reset pin this panel doesn't have. With the frame that
follows, that overran the gyro FIFO (160 ms deep), so the wait is skipped here.

## Touch pad

A TTP223 on GPIO3, HIGH while touched (`touch.*`). Read in `loop()`, no interrupt: the
gestures are tens of milliseconds and longer, and the loop comes round every few.

| Gesture | Is | Reported | Does, by default |
|---|---|---|---|
| tap | one touch released within `TOUCH_TAP_MAX_MS` (800 ms) | once `TOUCH_TAP_GAP_MS` (500 ms) has passed with no second tap | nothing |
| double tap | two taps, the second begun within the gap | once the gap has passed with no third tap | nothing |
| triple tap | three taps | at the third release | name, address and firmware on the OLED for 5 s |
| hold ready | still touched at `TOUCH_HOLD_MS` (3 s) | at that moment | the OLED shows what letting go does: a WiFi sign building up arc by arc, or emptying, in a loop. A hold set to another action shows `HOLD` and names it |
| hold | released between the hold time and `TOUCH_LONG_MS` (8 s) | at the release | WiFi on / off |
| long hold | still touched at `TOUCH_LONG_MS` | at that moment, once | forget the saved WiFi, open the setup hotspot |

- **What a gesture does is a setting**, like the times: `TOUCH_*_DO` in config.h are the
  defaults, `cfg` holds the live values, the server's `/configs` page changes them. The
  actions are nothing, show name and address, WiFi on/off, forget the WiFi (`TouchAction`).
  Not on the Page: it is a developer's choice, not an owner's.
- **A hold is reported at the release**, not at 3 s: a finger on its way to a long hold
  (forget the WiFi) must not do the hold's action (WiFi on/off) first. The hold screen at
  3 s is how the owner knows when to let go; it replaces the LED the plan had, because the
  board's LED is on SDA.
- A touch longer than a tap and shorter than a hold is a hold given up: nothing happens,
  and taps before it are dropped.
- **A single or double tap waits for the gap**, since another tap may follow; a triple tap
  doesn't wait. With nothing on tap and double tap, nothing is seen to wait.
- **A pad already touched at boot is ignored until it is let go**: a shorted wire would
  otherwise be an 8 s hold and forget the WiFi at every switch-on.
- Nothing acts while an update is arriving or the car is about to restart.
- A level counts once it has stayed `TOUCH_DEBOUNCE_MS` (30 ms), so a spike on the wire is
  no touch and a drop-out inside a touch doesn't split it in two.
- The pin is pulled down: a car with no pad reads "not touched" forever. Such a car
  switches its WiFi with `WIFI ON` / `WIFI OFF` over USB.
- Measured on the car (2026-12-13, first build: tap / hold / long hold only): taps of 162,
  232, 401 and 441 ms, so the tap limit is 800 ms, not the 500 ms it started at; holds of
  2.1 and 4.8 s; the long hold at 8.03 s. Nothing reported in 10 s untouched. Second build
  (the table above): triple taps with taps of 117–168 ms, holds let go at 3.3 and 3.4 s,
  the long hold at 8.00 s.
- The logic is `touchStep(state, level, now, times)`, with no pin in it, so it runs on the
  host (`test/touch_test.cpp`).

## WiFi off and on

The radio costs ~80–100 mA, half the battery, so it is **off at power-on** and switched by
the touch pad's hold (or `WIFI ON` / `WIFI OFF` over USB). Off is `WiFi.mode(WIFI_OFF)`:
no web server, no mDNS, no hotspot. On joins the saved WiFi, or opens the setup hotspot
when nothing is saved or the join fails.

Two restarts come back with the radio on, or the car would leave the WiFi by itself:

- **A restart the car did while the radio was on** — an update, a rename, a state switched
  on from the Page (the gyro needs a boot to calibrate). A flag in memory that a restart
  keeps and a power-on doesn't (`RTC_NOINIT`), honoured only when the reset reason is a
  software restart.
- **Firmware still on trial after an update.** It is confirmed by answering `/status`, so
  it must be reachable; otherwise the next power cycle would roll it back. This also covers
  the update from a firmware older than the flag (v0.4.x, where WiFi was always on).

Not saved on flash on purpose: a car switched off and on again starts with the radio off,
whatever it was doing before.

## The priority ladder

The commit hold depends on which way the state moves along the ladder (DIZZY > HAPPY >
FAST > NORMAL): going up takes `ENTER_HOLD_MS`, coming down `EXIT_HOLD_MS`. Fast attack,
slow decay — a startle is instant, calming down lingers, and a big reaction does not snap
off as if nothing happened. These holds gate the state flip, not the conditions.

The ladder rank lives in `PRIORITY[]`, separate from the enum, because the enum is slot
order and append-only: DIZZY is slot 2 but ranks above HAPPY (slot 3). HAPPY outranks
FAST because it reports *where the car is*; DIZZY outranks HAPPY because shaking only
happens in a hand, so anything below HAPPY could never show it.

## FAST

FAST is a *floor* state: the context bit decides the situation first, so no threshold has
to be chosen to avoid being tripped by handling.

`FAST_ENTER_RMS` went 4.0 → 2.5 once the context bit took over, then back to 4.0 on
2026-09-20: on the real car a fingernail tap, a nudge or a knock on the table read as FAST.
A tap spikes RMS to 40+, so no placeable level rejects it — `FAST_HOLD_MS` carries that
fix. A touch is loud but brief and only lifts the RMS for about one `RMS_WINDOW_MS`; real
rolling is quieter but goes on, so the dwell must sit clearly above that window. The level
still matters for a *continuously* trembling surface, so it sits above the small stuff and
well clear of the 0.5–0.6 resting noise floor. Leaving is immediate on level alone;
`EXIT_HOLD_MS` decides how long the face stays.

Soft surfaces (bed, sofa, carpet) damp most of what a table transmits: if a car pushed
across one stops reaching FAST, lower `FAST_ENTER_RMS` toward 3.0 — the dwell keeps taps
out on its own now, which the 2.5 experiment did not have.

## DIZZY

Two triggers:

- **Shake:** `SHAKE_SWINGS` (6) swings past ±`SHAKE_DPS` (400), either direction, within
  `SHAKE_WINDOW_MS` (2 s), on any one of gx, gy, gz. Each axis counts on its own; counts are
  never added across axes. A swing is the axis crossing the line; that side only counts again
  once it falls back under `SHAKE_REARM_DPS` (200), so hovering around 400 is one swing.
- **Spin:** |gz| above `SPIN_GZ_DPS` (300) one way for `SPIN_HOLD_MS` (5 s): the car driving
  in circles. A dip shorter than `SPIN_DIP_MS` (200 ms) doesn't break it; a reversal starts over.

DIZZY shows from the trigger until `DIZZY_AFTER_MS` (2 s) after the last swing or the end of
the spin, step-down included. It outranks HAPPY: shaken in a hand, the car goes dizzy, then
back to HAPPY.

Recorded on the car with the dashboard on 2026-10-10 (one peak per 40 ms, so the car sees a
little more):

| Motion | rms | peaks | swings past 400, best 2 s (gx/gy/gz) |
|---|---|---|---|
| held still in a hand | ≤ 80 | ≤ 110 | 0/0/0 |
| pickup / put down | 83–257 | 101–403 | 0/0/1 |
| hard shake | 300–787 | 300–1095, all axes | 10/11/5 |

gz alone missed that shake (5 < 6), which is why every axis counts. Its gentler second half
reached 6 on no axis, so DIZZY ended about 5 s before the shaking did.

The spin numbers are not measured yet. A steady spin has almost no jitter, so the rest-time
bias correction is also gated on a small mean (`REZERO_MAX_DPS`); otherwise a 5 s spin was
being learned as bias. Earlier DIZZY rules — a floor spin at 40 dps, then rms + any-axis flips
— are in git history.

## Context bit — floor vs hand

Enter on roll travel: a car on wheels cannot turn about its long axis, a hand does it
constantly. Leave on stillness: a set-down car settles (rms 0.5), a hand does not (rms
never fell below ~10 while held, so `HAND_SETTLE_MS` of quiet really means "put down").
Sticky on purpose: holding the car level for a moment must not read as putting it down.

Travel is *unsigned*: tilting one way and back nets zero as a signed angle, yet it is still
something only a hand can do. 25° within the 2 s window needs |gy| averaging 12.5 dps; a car
rolling on the floor peaks around 6.

The accumulator survives quiet *samples*: gy crosses zero several times a second during
real handling, and clearing on the first quiet sample wiped the gesture before it reached
the threshold (measured: 8 s of handling never got past 5°). Only a continuous
`HAND_QUIET_MS` — the car lying flat — clears it.

`HAND_ROLL_MS` applies the brief-vs-sustained rule to roll: travel only counts once |gy|
has been above the noise floor continuously for that long. A tap rings gy hard for a few
ms and used to donate a couple of degrees each time, so a fidgeting finger could walk the
car into HAPPY without lifting it. A pickup turns the car for hundreds of ms and only loses
this much off the front of each burst.

Measured 2026-09-06 on the bare board:

| Situation | Reading |
|---|---|
| at rest on a desk | rms 0.5–0.6, per-axis \|g\| < 0.5 (bias variance, not motion) |
| held in a palm, casual | rms p50 35, p90 75, spikes to 255 |
| a pickup / yank burst | rms 150–380, gz pk 400–730 |
| car rolling (tinicar, unconfirmed) | pk ≈ 6; spin \|gz\| ≈ 60 |
| hard shake in a hand (2026-10-10) | rms 300–787, peaks to 1095, swings past 400 in 2 s gx 10 / gy 11 / gz 5 |

## Registered states

Detectors are gated with plain `if (STATE_X)`, not `#if`: the compiler drops the dead
calls, but a disabled state keeps compiling and cannot rot while it waits. The context bit
runs whenever any of FAST/DIZZY/HAPPY is on, not just HAPPY — it is also what keeps FAST
off while the car is in a hand. With only NORMAL registered the gyro is never
started, so a missing or dead gyro cannot hold the display, or USB uploads, hostage on an
error screen.

## USB upload link

The serial link replaced a WiFi AP + HTTP server whose ~80–100 mA cost half the battery
life (WiFi returns behind a button — see PLANS.md). A command line is followed by a
fixed-length raw payload — the serial equivalent of Content-Length — streamed straight to
LittleFS, never buffered in RAM.

One chunk is in flight at a time, ACKed only once it is on flash. USB CDC is not reliable
end to end: the driver's ISR drops whatever doesn't fit its RX queue and nothing
retransmits it. Measured: 33 KB sent at once lost two thirds while LittleFS erased, and
even a lone 1 KB burst lost 369 bytes into the stock 256-byte queue — hence `CMD_RX_BUF`
4096. The TX timeout is 0 so a car with no terminal never stalls in a write, but that drops
bytes on a large payload, so `GET` raises it for the transfer. `cmdPoll()` serves one
command per loop so the gyro FIFO keeps draining.

## The Page — WiFi link (planned 2026-11-08; connect + cards built in E2–E3, 2026-11-29)

The app lives at `https://sangnnbs.github.io/emocar/`. Users open it in **Chrome** and
connect the car over WiFi: put the car on the home WiFi and give the Page its IP. State
cards, the GIF editor and state settings work over that link. There is no USB link in the
Page; `/configs` and `/dashboard` stay in the Go server.

**Why it can work from github.io.** An https page calling `http://192.168.x.x` is mixed
content, which Chrome allows only for a local address, behind a one-time Local Network
Access prompt. Measured 2026-11-08, Chrome 156 on the Linux PC: after Allow, the request
reached the car and failed only on CORS — the car sent no `Access-Control-Allow-Origin`. So
the car has to send CORS headers; nothing else stands in the way. Two traps from that test:
GitHub's own 404 page sends `connect-src 'self'`, so it can't be used as a test page, and the
prompt appears only for a request started by a real click.

### 1. Car joins the home WiFi — once per home

The Page can't do this: a device on the car's hotspot has no internet, so it can't load
github.io. The car serves this step itself (feature A).

```
User            Phone/PC (Chrome)              emocar
 │ scan sticker QR ─▶ joins hotspot emocar-5674 ─▶ │
 │                  opens http://192.168.4.1 ─────▶ │ setup page
 │ pick WiFi, password, Join ─▶ POST /save ───────▶ │ joins home WiFi
 │                  ◀── Done: IP 192.168.1.22 ───── │ OLED: 192.168.1.22
 │                      [Open the emocar Page]      │ hotspot closes
 │                  device falls back to home WiFi
```

The Done screen links to `https://sangnnbs.github.io/emocar/#car=192.168.1.22`, so the IP
is never typed.

### 2. The Page connects to the car

```
Chrome (github.io/emocar/)                    emocar (192.168.1.22)
 │ IP from #car=…, or typed, or remembered
 │ GET http://192.168.1.22/status  (targetAddressSpace: 'local')
 │ ┌───────────────────────────────────────────────┐
 │ │ first time only: "sangnnbs.github.io wants to │
 │ │ access devices on your local network" [Allow] │
 │ └───────────────────────────────────────────────┘
 │ ─────────────────────────────────────────────▶ │
 │ ◀── 200 {fw, api, w, h, slots…}                │
 │     + Access-Control-Allow-Origin              │
 │ is it an emocar? (fw + api fields) → save IP
 │ ● connected · 192.168.1.22 · fw dev
```

- The permission is per site and per browser: asked once, then remembered.
- Blocked or dismissed → the Page shows how to re-allow it (lock icon → Site settings →
  Local network).

### 3. Using it

```
Chrome                                         emocar
 │ GET /anim/0..3 ────────────────────────────▶ │
 │ ◀── .qgif × 4 → qgif.wasm decodes → 4 cards  │
 │
 │ upload GIF → editor → Apply
 │ OPTIONS /anim/2 (CORS preflight) ───────────▶ │ allows POST from github.io
 │ POST /anim/2 (.qgif) ───────────────────────▶ │ /anim.tmp → check → rename → plays
 │ ◀── 200 → card updated
 │
 │ settings  : GET/POST /cfg ──────────────────▶ │ WiFi twin of USB CFG
 │ meters    : GET /telem, ~4 a second ───────▶ │ one snapshot of the motion values
 │
 │ every ~3 s: GET /status → dot stays ●, or turns ○ not connected
```

### 4. Next visit

```
open github.io/emocar/ → IP remembered → GET /status → ● connected (no prompt)
```

### 5. When it goes wrong

| Case | The Page |
|---|---|
| Car off, WiFi lost, or the router gave it a new IP | ○ not connected, retries every few seconds, "check the IP on the car's screen" + IP box |
| Wrong IP — another device or nothing answers | "No emocar at this address" |
| Local Network Access blocked | how to re-allow it in site settings |
| IP keeps changing | type the car's name, `emocar-5674`, instead — the Page reads a name with no dot as `<name>.local` (needs mDNS) — or reserve the IP in the router |

A fixed IP in the firmware was rejected: a friend's router may use `192.168.0.x` or
`10.0.0.x`, and a hard-coded address can clash with another device. A DHCP reservation in
the router gives the same result without either problem.

### Firmware this needs

1. CORS headers on every reply, and a 204 to `OPTIONS` — built (E1, 2026-11-29).
2. `MDNS.begin` — built (E1); `emocar-5674.local` resolves from the PC.
3. `/cfg` and `/telem` routes — built (E4): `/cfg` is the WiFi twin of the USB `CFG`
   command, `/telem` one snapshot for the live meters.
4. The `#car=<ip>` link on the setup page's Done screen — built (E5). The button stays grey
   until the device has internet again: the hotspot stays up 5 s, then the device needs a
   moment to rejoin its own WiFi.
5. `POST /wifi/forget` — built (E5): the Page's Forget WiFi. The car clears the saved WiFi
   and opens the setup hotspot again, so setup can be redone without the router going away.

## Animation player

Frames are handed to the panel driver in qgif polarity; the SH1106 backend inverts (qgif
bit 1 = dark, U8g2 bit 1 = lit). A frame's delay is counted from the start of its draw
(~25 ms on the bus).

## Tests

`motion.*` is pure logic — no I2C, no display — so it runs on the host against a fake clock,
and so does the touch pad's gesture logic (`touchStep`):

```bash
make -C test test        # compiles motion.cpp with a stub Arduino.h and asserts each scenario
```

Scenarios cover the four states and the floor/hand context bit: pushed on the floor must
not read as held, a pickup must reach HAPPY and stay there however violently it is then
handled *except* by a shake on any axis or a 5 s gz spin, which reach DIZZY for 2 s past the motion.
Pickups, two yanks out and back, gz hovering at 400, 5 swings, 6 swings over 3 s, 4 + 4
swings split across two axes, a slow or
broken or reversing spin, a wiggle and a knock must not reach DIZZY. A steady spin must not
be learned as bias, and rms must come back to rest after a hard shake (it used to go NaN).
The blind spot is the magnitudes — a scenario is only as honest as the numbers fed into
it, so thresholds still have to be confirmed on real hardware (`/dashboard`, `/configs`).
