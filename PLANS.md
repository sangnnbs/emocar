# Plans

One track: **WiFi + the emocar Page on GitHub Pages**, so cars with no USB port can be set
up, given new GIFs, tuned and updated from a browser.

- Planned 2026-10-11. Feature A (WiFi setup) done 2026-11-01, B (GIFs from a browser) done
  2026-11-08.
- **Direction change 2026-11-08:** the full app — state cards, GIF editor, `/configs`,
  `/dashboard` — lives at `https://sangnnbs.github.io/emocar/`, connects to the car by
  **WiFi**, and is **Chrome only**. How the WiFi link works, and why it can work from
  github.io, is in [DESIGN.md — The Page — WiFi link](DESIGN.md#the-page--wifi-link-planned-2026-11-08-connect--cards-built-in-e2e3-2026-11-29).

Earlier plans (state machine v2, the GIF upload tool options) are done or dropped. They
live in git history (`26690b1:PLANS.md`).

## Why

- Production cars hide the USB port. Users are friends, not strangers.
- WiFi was removed on 2026-09-20 because the radio cost ~80–100 mA it never slept off — half
  the battery. It comes back **only while the touch pad turns it on** (feature D). Until D
  landed, WiFi was a build flag (`WIFI_ENABLED`, on in releases); D2 removes it.
- The Go server in `server/` stays for USB development and is the base of the WASM
  converter; nothing here replaces it.

## Devices

| | Android phone | PC (Windows / macOS / Linux) | iPhone / iPad |
|---|---|---|---|
| First setup (car's own setup page) | scan the sticker QR → `http://192.168.4.1` | join `emocar-XXXX` by hand → `192.168.4.1` | scan the QR → `192.168.4.1` |
| The Page over WiFi | Chrome | Chrome | no — Chrome on iOS is WebKit |

First setup can't happen on the Page: a device on the car's hotspot has no internet. The
car's IP shows on the setup page's Done screen, and on the OLED after a triple tap.

## Design

### WiFi on the car

Core libraries only: `WiFi`, `WebServer`, `DNSServer`, `ESPmDNS`, `Preferences`.

```mermaid
stateDiagram-v2
    [*] --> Off
    Off --> Joining: hold 3 s, WiFi saved
    Off --> Setup: hold 3 s, nothing saved
    Joining --> Online: joined
    Joining --> Setup: 15 s, join failed
    Setup --> Online: joined from the setup page
    Online --> Joining: WiFi lost
    Joining --> Off: hold 3 s
    Setup --> Off: hold 3 s
    Online --> Off: hold 3 s
    Off --> Setup: hold 8 s (forget)
    Online --> Setup: hold 8 s (forget)
```

| State | Radio | Serves |
|---|---|---|
| Off | off (battery) | nothing |
| Setup | hotspot `emocar-XXXX`, password `emocar-setup`, DNS answers everything with the car | setup page (`/`, `/scan`, `/save`, `/join`, `/status`) |
| Joining / Online | home WiFi, `emocar-xxxx.local` | car API (below) |

Released (v0.4.x): the A3 behaviour (boot joins the saved WiFi, falls back to Setup after
15 s). The Off state and the touch transitions are feature D, on branch `feat-touch`. Which
restarts keep the radio on: DESIGN.md — WiFi off and on.

- Per-car names from the chip ID (`emocar-xxxx`); one printed QR sticker per car (name,
  password, `http://192.168.4.1`). No captive popup on the Samsung A50, so the sticker
  carries the URL.
- **A car can be renamed (feature F, planned 2026-12-06):** `NAME <name>` over USB, 1–15 of
  `a-z 0-9 -`. The name is the hotspot and the `<name>.local` address, so it is saved on the
  car and read at boot; the car restarts into a new one (same path as an update's restart).
  It has its own `nvs` namespace: Forget WiFi clears `wifi`, and the name must outlive that.
  USB only — a car is named on the desk, before its port is hidden and its sticker printed.
- **The face never stops:** joining is a step in `loop()`, and nothing reboots (a reboot
  recalibrates the gyro).
- No password on the car's API on the home WiFi — accepted for friends.
- No fixed IP in the firmware: a friend's router may use another subnet. A DHCP
  reservation in the router, or `emocar-xxxx.local` (mDNS), covers a changing IP.

### Car API — core `WebServer`

| Route | Status | Does |
|---|---|---|
| `GET /` | built | starter page: loads `app/<FW_VERSION>/` from Pages (any browser, same origin) |
| `GET /status` | built | fw version, API version, display w/h/format, `maxFrames`, state, slots `[{frames, bytes, rev}]` (`rev` changes on every upload) |
| `GET /anim/<n>` | built | raw `.qgif` of slot n (the built-in GIF if the slot has no file) |
| `POST /anim/<n>` | built | raw body streamed to `/anim.tmp` → check → rename → plays |
| CORS + `OPTIONS` | built | `Access-Control-Allow-Origin` on every API route, preflight for POST |
| `GET`/`POST /cfg` | built | WiFi twin of the USB `CFG` command: `GET` → `{cur, def}`; `POST` a `NAME=value …` text body = `CFG SET` (the Page's state settings) |
| `GET /telem` | built | one snapshot of what the states read — state, hand, rms, roll, swings, spin — polled for the settings' live meters. No stream: `/dashboard` keeps the USB `TELEM` |
| `POST /wifi/forget` | built | clears the saved WiFi, answers, then opens the setup hotspot — no reboot (the Page's Forget WiFi) |
| `POST /update` | built | raw app `.bin` streamed into the spare app slot (`Update`) → image check → `{"ok":true}` → reboot 1 s later. Refused with 400 and no reboot: not an app image, cut off, larger than the slot, empty, a reboot already pending. 403 for a browser `Origin` other than the Page's (`UPDATE_ORIGIN`); no `Origin` (curl) is let in |

### The Page

- **Site root** `sangnnbs.github.io/emocar/` — `web/index.html` + `page.js`: the connect box (E2);
  `app.js` under it draws the state cards + editor through `page.js`'s `carFetch` (E3).
- **One link:** WiFi. The Page calls the car API with `fetch(…, {targetAddressSpace:
  'local'})` (one Local Network Access prompt per browser).
- **Connect:** IP from `#car=<ip>` (the setup page's Done link), typed, or remembered.
  The car's name works in place of the IP: a name with no dot, `emocar-proto`, is read as
  `emocar-proto.local` (F, 2026-12-13). It needs mDNS on the device.
  A status dot shows connected / not connected; `/status` every ~3 s.
- **Converter = `server/qgif` compiled to WASM** (B3), byte-identical to the Go server. No
  GIF storage anywhere — the car keeps only the converted `.qgif`.
- An https page is a secure context, so `crypto.subtle` is available.

### Flash layout — `partitions.csv` (C1, 2026-12-05)

OTA needs two app slots, so each firmware must fit one. The default layout's slot is
1.25 MB (1,310,720 B) and the WiFi build reached 1,268,963 B = 97% of it at E5, with
`/update`, the touch pad and the clock still to come. ~650 KB of the build is the precompiled
WiFi/lwIP/WPA stack — our own code is ~110 KB (built-in GIFs 77 KB); mDNS alone is ~38 KB.
So the sketch folder carries its own table, which arduino-cli picks up by itself:

| Partition | Offset | Size | Holds |
|---|---|---|---|
| nvs | 0x9000 | 20 KB | saved WiFi, the car's name |
| otadata | 0xe000 | 8 KB | which app slot boots |
| app0 | 0x10000 | 1.5 MB | firmware |
| app1 | 0x190000 | 1.5 MB | firmware (update target) |
| spiffs | 0x310000 | 896 KB | LittleFS: GIFs, `cfg.bin` |
| coredump | 0x3F0000 | 64 KB | |

Measured with this table: WiFi build **1,268,897 B = 80% of the 1.5 MB slot** (1,572,864 B),
WiFi off 497,224 B. With `/update` (C2): 1,276,291 B = 81%.

- Flashed **once over USB** before the port is hidden. A car that had the default layout
  loses its GIFs and state settings on that flash (LittleFS moves); `nvs` does not move.
- **Never changed after the first car ships**: OTA can't rewrite the partition table.
- **Uploads are capped at 150 frames** (`ANIM_MAX_FRAMES`): 4 slots + `/anim.tmp` at 150
  frames = 770 KB of the 896 KB. `/status` reports it as `maxFrames` and the Page refuses a
  longer GIF before sending. A file up to the format's 255 frames still plays, so a car
  left on the default layout keeps its faces.
- Ways to lift the cap, if wanted: GIF compression (QGIF v3), fewer built-in GIFs.

### Firmware updates — the browser carries the file

```mermaid
sequenceDiagram
    actor U as User
    participant D as The Page (Chrome)
    participant P as GitHub Pages
    participant C as emocar
    U->>D: pick v0.5.0 → Update
    opt older than the installed version
        D-->>U: confirm: state settings may reset
    end
    D->>P: GET fw/v0.5.0/emocar.bin (same origin)
    D->>C: POST /update
    C->>C: write the spare app slot → check the image → reboot
    loop until /status shows the new version
        D->>C: GET /status
    end
    alt the car answers /status
        C->>C: mark the new firmware valid
        D-->>U: updated to v0.5.0
    else a reset before that (crash at boot, power cycle)
        C->>C: bootloader rolls back to the old version
        D-->>U: update failed, still the old version
    end
```

- The car never downloads anything itself: no HTTPS on the car (~140 KB saved), no root
  certificates that can go stale.
- Release assets send no CORS header (checked), so CI mirrors every release's firmware to
  Pages as `fw/<tag>/emocar.bin`. The list comes from the Releases API (CORS `*`, 60 req/h).
- **Dropdown:** newest first, latest / installed / pre-release labels, older versions allowed
  with a confirm; only releases with firmware attached.
- **Hard floor:** never list anything older than the first WiFi release — a USB-only firmware
  on a car with no USB would end its updates for good.
- **Rollback (C2, 2026-12-05):** core 3.3.11 has `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`.
  The sketch defines `verifyRollbackLater()` → `true` and marks the new firmware valid at
  the first `GET /status` it answers: the car started and can be reached, so it can be
  updated again. Any reset before that boots the previous firmware. Chosen over
  "display and gyro start": the display can't report a failure and a Normal-only car never
  starts the gyro. A build without WiFi sent by mistake never answers, so a power cycle
  undoes it.
- **Waiting for the gyro at boot** (a car held in the hand can't be calibrated; a gyro
  that doesn't answer is retried forever): the car serves USB and WiFi during that wait.
  Before 2026-12-05 it served nothing, so a car updated while held answered 40 s late —
  the Page gives up after 60 s — and a car with a dead gyro could not be updated at all.
- **Cost of that rule:** new firmware that is fine but can't get on the WiFi (the car fell
  back to the setup hotspot) is also undone by the next power cycle. The Page polls
  `/status` anyway; by curl, ask for it once after the update.
- **Who may update:** `/update` checks `Origin` — the Page's, or none (curl). Every other
  route stays open to any origin; firmware is the one upload that can't be undone from a
  car with no USB.
- Measured on the desk (C3 Super Mini, home WiFi): 1.28 MB in 10–14 s, the car answers
  `/status` again 4–5 s after the reply. The face is frozen meanwhile (`UPDATING` + percent).

### CI

| Workflow | What it does |
|---|---|
| `pages.yml` | on push to `main` (app paths), release published, dispatch: the Page at the site root + `app/dev/` from `main` + `app/<tag>/` for every tag that has `web/app.js` + `fw/<tag>/emocar.bin` for every published release from v0.4.0 on (`FW_FLOOR`); rebuilt whole each run |
| `release.yml` | on tag `v*`: builds the firmware (arduino-cli 1.6.0, core 3.3.11, U8g2 2.36.19 pinned; the tag as `FW_VERSION`) and the Go server (Linux x64/ARM64, Windows x64), opens a **draft** release with the files. By dispatch: builds only, version `dev` |

Release steps: push the tag → check the draft, write the notes → publish. Publishing starts
`pages.yml`, which puts the firmware where the Page can fetch it. Then check that
`fw/<tag>/emocar.bin` is served (see Open — Pages after a release).

- No `~/.arduino15` cache: a tag's run can only read its own tag's cache (or `main`'s), and
  releases are months apart, so it would never be hit. The install is paid on each release.
- The version flag is `-DFW_VERSION="v0.4.0"` inside `compiler.cpp.extra_flags`; with
  backslashes before the quotes the compile fails (`stray '\' in program`).

## Features and steps

Every step ends in a check on the desk. A feature is done when its **Done** check passes
on every device the Devices table allows. Work happens on one branch per feature (or step),
merged by PR; boxes are ticked at merge time.

### A. WiFi setup — done 2026-11-01 (PR #1)

1. [x] Join a hard-coded home WiFi; IP on the OLED → ping it
2. [x] Hotspot `emocar-XXXX` + setup page + `/scan` + `/save` → a phone joins by the QR
3. [x] Saved WiFi rejoins after a reboot; the setup page says why a join failed

**Done:** first setup works from all three devices; range test with the C3 antenna on the car.

Tested: Samsung A50. Not yet: iPhone, PC, range.

### B. GIFs from a browser — done 2026-11-08 (PRs #2–#5)

1. [x] `GET /status` (with the firmware version), `GET /anim/<n>` → curl
2. [x] `POST /anim/<n>` → curl a `.qgif` made by the Go server; the car plays it
3. [x] `qgif.go` → WASM → its output matches the Go server's byte for byte
4. [x] `web/` app (state cards, upload, editor, apply) loaded through the starter page
5. [x] CI deploys `app/<tag>/` to Pages; the starter page loads it (Chrome on the PC)

Not yet tested: the Pages-loaded app on the A50, a GIF upload through it.

### E. The Page at github.io — done 2026-12-05 (PRs #7–#16)

**Needs:** A, B.

1. [x] Car: CORS headers + `OPTIONS` + `MDNS.begin` → from a test page on github.io, Chrome
   reads `/status` after the LNA prompt; `emocar-xxxx.local` resolves from the PC
2. [x] The Page at the site root: connect box (`#car=`, typed, remembered), status dot,
   the error cases from DESIGN.md → connected to the car from the PC and the A50
3. [x] State cards + editor in the Page over WiFi (B4's app, cross-origin) → change a state's GIF
4. [x] `/cfg` + `/telem` routes → state settings in the Page over WiFi (list + detail, live
   meters) → tune Dizzy and Happy from the PC and the A50
5. [x] `#car=<ip>` link on the setup page's Done screen → setup → Page with no typing

**Done:** everything a user does — states on/off, GIFs, state settings — done from the Page
over WiFi. `/dashboard` and Export stay in the Go server.

No USB link in the Page (dropped 2026-12-05): production cars hide the USB port, and the Go
server already covers USB for development.

### C. Firmware from a browser — done 2026-12-06 (PRs #18, #19)

**Needs:** C1 after the WiFi code is near its final size (E1, E4) and before a car ships
with USB hidden. C4 needs E2.

1. [x] Measure the real WiFi build → keep the default layout, or switch to `partitions.csv`
   (USB flash once, GIFs pushed again, frame cap)
2. [x] `POST /update` + rollback check → curl a `.bin`; a broken `.bin` rolls back
3. [x] CI firmware job + `fw/<tag>/emocar.bin` mirrored to Pages
4. [x] Firmware dropdown in the Page (Releases API, older-version confirm, hard floor)

**Done:** update and go back a version from the Page. 2026-12-06, released as `v0.4.0`, on
the Page at github.io: `v0.4.0-rc2` → `v0.4.0` → back to `v0.4.0-rc2` (the older-version
confirm: cancel changes nothing, accept updates) → `v0.4.0`. 29–41 s each: 16–32 s sending,
the car answers 5–12 s after its reply. Faces and state settings byte-identical afterwards.
The first two were done in Vietnamese: labels, progress texts and the confirm read right.

### F. Car name — release v0.4.2

**Needs:** A. Why: the prototype car is `emocar-proto`, not `emocar-afa8`. A released
firmware must carry the feature, or an update from the Page gives the car its chip name back.

1. [x] `NAME <name>` over USB: saved, the car restarts with that hotspot; `NAME` prints it;
   anything but 1–15 of `a-z 0-9 -` is refused → rename the prototype, scan for the hotspot
2. [x] Sticker `qr/emocar-proto.svg`; README: how to name a car
3. [ ] The Page connects by name: `emocar-proto` typed in the connect box → connected to
   `emocar-proto.local`, from the PC and the A50
4. [ ] Release `v0.4.2` (tag → draft → notes → publish) → `fw/v0.4.2/emocar.bin` served by
   Pages, byte-identical to the release file
5. [ ] The prototype on the released `v0.4.2` (app file over USB at `0x10000`) → still
   `emocar-proto`
6. [ ] With the prototype on the home WiFi: `emocar-proto.local` resolves; the name stays
   after Forget WiFi and after an update from the Page

**Done:** a renamed car keeps its name through an update from the Page.

Steps 1 and 2 were tested on the prototype with a desk build, 2026-12-06. `v0.4.1` went to
the OLED fix (2026-12-13), so the name ships in `v0.4.2`. Step 3 is written, not yet tried
against a car. Not in v0.4.2: the name in `/status`, showing or setting it from the Page.

### G. Startup screen — dev only (Go server)

Goal: the dev pushes a logo or loading animation from the Go server over USB;
the car plays it while it boots and calibrates, then shows the face. No Page
change.

**Done:** a logo and a spinner pushed from the Go server play from power-on;
Remove returns to the built-in screen; the Page is unchanged.

### H. Picture screens — release v0.4.2

**Needs:** D, G. Seven moments the car described in words now show a picture. The
pictures are built into the firmware; the dev replaces one from the Go server over USB,
as with the startup screen. No Page change. How it works: DESIGN.md — Picture screens.

| Screen | Shown | Was |
|---|---|---|
| Hold: WiFi on | the pad held 3 s with WiFi off: the sign builds up, looping | `HOLD` / `let go: WiFi on` |
| Hold: WiFi off | the pad held 3 s with WiFi on: the sign empties, looping | `HOLD` / `let go: WiFi off` |
| WiFi on | joining: WiFi switched on, or a WiFi picked on the setup page | `WIFI ON` or `WIFI` / `joining` / the WiFi's name |
| WiFi off | WiFi switched off | `WIFI OFF` / the car's name |
| Setup | the setup hotspot opens | `SCAN QR` / the car's name |
| Receiving a GIF | a face arrives, USB or WiFi | `UPDATING` / `receiving anim` / the state |
| Updated | new firmware accepted | `UPDATED` / `restarting` |

1. [x] The seven pictures (`screens/*.png`, local only → `utils/tools/mkscreens.go` → `screen_data.h`) shown at those moments
2. [x] `SCREEN <n>` over USB and a card per screen on the Go server's page: Replace, reset
3. [ ] On the car: each of the seven shows at its moment; one replaced from the page shows
   instead; reset brings the built-in back
4. [ ] Flash room: four 150-frame faces, a 30-frame startup screen and seven 7-frame
   screens on the car, then one more 150-frame upload → it still arrives

**Done:** the seven pictures show on a car that was only updated, and one replaced from
the Go server survives a restart.

Decided 2026-12-26: the pictures are the default, not text until one is pushed; a hold set
on `/configs` to anything but WiFi on/off keeps the `HOLD` text; and this ships in `v0.4.2`
with F, G and D, so F's steps 4–6 wait for step 3 here.

Still text, because the words change or have to be read: the triple-tap info, the firmware
percentage, `UPDATE FAILED`, `GYRO ERROR`, and `SCAN QR` / `join failed` during setup from
the phone. Removed 2026-12-26: the `WIFI` + address screen once joined, in every case. The
WiFi on picture already says the radio came on, the setup page shows the address, and a
triple tap shows it on the car. Lost with the words: the car's
name on the WiFi off and setup screens (a triple tap shows it), the note `WiFi forgotten`,
and which face is being received.

Steps 1 and 2 build (1,296,833 B, 82% of the slot) and pass the server's tests, 2026-12-26.

On the car `emocar-5674`, 2026-12-26, desk build, through the server's routes over USB:

- All seven report no pushed file and the car sends its built-in for each; the setup one,
  rendered by the server, is the QR code, arrow and phone.
- A 22-frame GIF for a screen is refused by the car: `22 frames, at most 7`.
- A still pushed to screen 3 (WiFi off) reads back as 1 frame, 1037 B, is still there
  after a restart, and reset returns the screen to the built-in.
- The faces and the 8-frame startup screen are still on the car.
- Two more builds the same day start and answer: the joined text removed and the WiFi
  picture while joining from the setup page; then the hold cues as four-frame loops, which
  the car sends back as 4 frames each. Their screens were not looked at.

Not yet: anyone looking at the OLED (step 3: the seven at their moments, a replaced one
shown), the cards clicked in a browser, the full flash (step 4).

### D. Touch pad

**Needs:** A. Hardware: TTP223 module (pads A/B open = momentary, active-high) on GPIO3.
Gestures and why they work this way: DESIGN.md — Touch pad.

| Gesture | Does, by default |
|---|---|
| Triple tap | shows name, address, firmware for 5 s |
| Hold 3 s, let go at the WiFi sign (H) | WiFi on / off |
| Keep holding to 8 s | forgets the saved WiFi, opens the setup hotspot |
| Tap, double tap | nothing |

1. [x] Wire it (GPIO3) and read tap / hold in `loop()`
2. [ ] Hold 3 s = WiFi on/off, with `HOLD` on the OLED at 3 s; WiFi off at power-on;
   `WIFI_ENABLED` flag removed; `WIFI ON|OFF` over USB → on the car: on, off, on again;
   an update from the Page with WiFi on comes back on
3. [x] Long hold 8 s = forget the saved WiFi → the setup hotspot opens
4. [x] Triple tap = name, address and firmware on the OLED
5. [ ] What each gesture does and the gesture times are settings: the Touch pad card on
   `/configs` → change one, try it on the car
6. [ ] Battery draw with WiFi off, measured
7. [ ] INSTRUCTION.md: the WiFi switch, first setup starts with a hold, the other gestures —
   with the release that carries this

**Done:** WiFi is off by default; battery draw with WiFi off matches a build with no WiFi.

Dropped 2026-12-13: tap = face ↔ clock. The clock screen isn't decided, so a tap does
nothing for now.

Tested on the car `emocar-5674`, 2026-12-13, desk build of `feat-touch`:

- Over USB: WiFi off after power-on and silent on the network; `WIFI ON` joins and
  `/status` answers; a restart with WiFi on comes back on; `WIFI OFF` takes it off the
  network; the touch settings save and bad values are refused.
- On the pad: tap and double tap do nothing; triple tap registers with WiFi off, on and in
  setup; hold 3 s switched WiFi on (joined, answered) and off again; the long hold at 8 s
  forgot the WiFi and the hotspot `emocar-5674` was seen from the PC.

Same car, 2026-12-24, `feat-touch` rebased on feature G (startup screen):

- Over USB: WiFi off after power-on; the faces and the startup screen are still on the car.
- On the pad, read from the OLED by the owner: triple tap shows the info screen; hold 3 s
  shows `HOLD`; letting go switched WiFi on, a second hold switched it off.
- The request the `/configs` card sends: a hold time of 2000 ms saved and read back from
  the car, 50 ms refused.

Not yet: an update from the Page with WiFi on (step 2), the `/configs` card clicked in a
browser and the changed setting tried on the pad (step 5), first setup from the hotspot on
this build.

Cost of step 5: the settings file on a car is dropped when the firmware's defaults change
shape, so a car updated to this firmware gets its state settings back at their defaults.

## Open

- **Clock** — time from NTP while WiFi is on; an I²C RTC module with a coin cell was
  discussed for keeping time with WiFi off.
- **The car's starter page** (`GET /` + `app/<tag>/`) — keep it as the any-browser path, or
  point it at the Page.
- **One Page for every firmware** — the Page at the root talks to cars on different
  firmware; it reads `api` from `/status`. How old an API it still supports is open.
- **Firmware over USB from the Page** — needs a flasher in the browser (e.g. esptool-js);
  not agreed.
- **Pages after a release** — publishing `v0.4.0` started a Pages run that built
  `fw/v0.4.0/emocar.bin` and reported a successful deploy, but the site answered 404 for it
  for more than 4 minutes. A run of `pages.yml` by hand served it 30 s later. Seen again
  with `v0.4.2-rc1` (2026-12-13): 404 for 15 minutes, served after a run by hand. `v0.4.1`
  was fine. Both failures were a release's deploy of a commit that a push to `main` had
  deployed 3–4 minutes before; `v0.4.1`'s commit had no push deploy. The deploy's id is the
  commit, so the second one of the same commit seems to be dropped. Not confirmed; until
  it is, run `pages.yml` by hand after publishing.
- **Range** — C3 Super Mini antennas are often weak; measure on the car.
- **Home AP on channel 13** — after one flash the car fell back to the hotspot until RST;
  suspected channel 13 on the 2.4 GHz home AP.
