# Plans

One track: **WiFi + the emocar Page on GitHub Pages**, so cars with no USB port can be set
up, given new GIFs, tuned and updated from a browser.

- Planned 2026-10-11. Feature A (WiFi setup) done 2026-11-01, B (GIFs from a browser) done
  2026-11-08.
- **Direction change 2026-11-08:** the full app — state cards, GIF editor, `/configs`,
  `/dashboard` — lives at `https://sangnnbs.github.io/emocar/`, connects to the car by
  **USB (Web Serial) or WiFi**, and is **Chrome only**. How the WiFi link works, and why it
  can work from github.io, is in [DESIGN.md — The Page — WiFi link](DESIGN.md#the-page--wifi-link-planned-2026-11-08-connect--cards-built-in-e2e3-2026-11-29).

Earlier plans (state machine v2, the GIF upload tool options) are done or dropped. They
live in git history (`26690b1:PLANS.md`).

## Why

- Production cars hide the USB port. Users are friends, not strangers.
- WiFi was removed on 2026-09-20 because the radio cost ~80–100 mA it never slept off — half
  the battery. It comes back **only while the touch pad turns it on** (feature D). Until D
  lands, WiFi is a build flag (`WIFI_ENABLED` in `config.h`, default 0) so `main` stays
  releasable.
- The Go server in `server/` stays for USB development and is the base of the WASM
  converter; nothing here replaces it.

## Devices

| | Android phone | PC (Windows / macOS / Linux) | iPhone / iPad |
|---|---|---|---|
| First setup (car's own setup page) | scan the sticker QR → `http://192.168.4.1` | join `emocar-XXXX` by hand → `192.168.4.1` | scan the QR → `192.168.4.1` |
| The Page over WiFi | Chrome | Chrome | no — Chrome on iOS is WebKit |
| The Page over USB | Chrome (Web Serial needs USB OTG; untested) | Chrome | no Web Serial |

First setup can't happen on the Page: a device on the car's hotspot has no internet. The
car's IP shows on the setup page's Done screen and on the OLED.

## Design

### WiFi on the car

Core libraries only: `WiFi`, `WebServer`, `DNSServer`, `ESPmDNS`, `Preferences`.

```mermaid
stateDiagram-v2
    [*] --> Off
    Off --> Joining: hold 2 s, WiFi saved
    Off --> Setup: hold 2 s, nothing saved
    Joining --> Online: joined
    Joining --> Setup: 15 s, join failed
    Setup --> Online: joined from the setup page
    Online --> Joining: WiFi lost
    Joining --> Off: hold 2 s
    Setup --> Off: hold 2 s
    Online --> Off: hold 2 s
```

| State | Radio | Serves |
|---|---|---|
| Off | off (battery) | nothing |
| Setup | hotspot `emocar-XXXX`, password `emocar-setup`, DNS answers everything with the car | setup page (`/`, `/scan`, `/save`, `/join`, `/status`) |
| Joining / Online | home WiFi, `emocar-xxxx.local` | car API (below) |

Built today: the A3 behaviour (boot joins the saved WiFi, falls back to Setup after 15 s).
The touch transitions come with feature D.

- Per-car names from the chip ID; one printed QR sticker per car (name, password,
  `http://192.168.4.1`). No captive popup on the Samsung A50, so the sticker carries the URL.
- **The face never stops:** joining is a step in `loop()`, and nothing reboots (a reboot
  recalibrates the gyro).
- No password on the car's API on the home WiFi — accepted for friends.
- No fixed IP in the firmware: a friend's router may use another subnet. A DHCP
  reservation in the router, or `emocar-xxxx.local` (mDNS), covers a changing IP.

### Car API — core `WebServer`

| Route | Status | Does |
|---|---|---|
| `GET /` | built | starter page: loads `app/<FW_VERSION>/` from Pages (any browser, same origin) |
| `GET /status` | built | fw version, API version, display w/h/format, state, slots `[{frames, bytes, rev}]` (`rev` changes on every upload) |
| `GET /anim/<n>` | built | raw `.qgif` of slot n (the built-in GIF if the slot has no file) |
| `POST /anim/<n>` | built | raw body streamed to `/anim.tmp` → check → rename → plays |
| CORS + `OPTIONS` | built | `Access-Control-Allow-Origin` on every API route, preflight for POST |
| `GET`/`POST /cfg` | built | WiFi twin of the USB `CFG` command: `GET` → `{cur, def}`; `POST` a `NAME=value …` text body = `CFG SET` (the Page's state settings) |
| `GET /telem` | built | one snapshot of what the states read — state, hand, rms, roll, swings, spin — polled for the settings' live meters. No stream: `/dashboard` keeps the USB `TELEM` |
| `POST /wifi/forget` | built | clears the saved WiFi, answers, then opens the setup hotspot — no reboot (the Page's Forget WiFi) |
| `POST /update` | to do | firmware into the spare app slot via `Update` → reboot |

### The Page

- **Site root** `sangnnbs.github.io/emocar/` — `web/index.html` + `page.js`: the connect box (E2);
  `app.js` under it draws the state cards + editor through `page.js`'s `carFetch` (E3).
- **Two links, one app:** WiFi calls the car API with `fetch(…, {targetAddressSpace:
  'local'})` (one Local Network Access prompt per browser); USB sends the same commands
  the Go server sends, over Web Serial. Cards, editor and state settings sit on top of
  either link.
- **Connect:** IP from `#car=<ip>` (the setup page's Done link), typed, or remembered.
  A status dot shows connected / not connected; `/status` every ~3 s.
- **Converter = `server/qgif` compiled to WASM** (B3), byte-identical to the Go server. No
  GIF storage anywhere — the car keeps only the converted `.qgif`.
- An https page is a secure context, so `crypto.subtle` and Web Serial are available.

### Flash layout — decided in C1

OTA needs two app slots, so each firmware must fit one. Measured 2026-11-07 (core 3.3.11,
linker map): the WiFi build is **1,226,835 B = 94% of the default 1.25 MB slot**; WiFi off
is 496,662 B. ~650 KB of it is the precompiled WiFi/lwIP/WPA stack — our own code is ~110 KB
(built-in GIFs 77 KB). E1 (mDNS + CORS) took it to **1,265,611 B = 96%** on 2026-11-29;
mDNS alone is ~38 KB. E4's `/cfg` + `/telem` routes: 1,267,207 B. With the rest of this
plan the build is estimated at 1.25–1.28 MB, so the default layout most likely won't fit and C1 will switch to:

| Partition | Offset | Size | Holds |
|---|---|---|---|
| nvs | 0x9000 | 20 KB | saved WiFi |
| otadata | 0xe000 | 8 KB | which app slot boots |
| app0 | 0x10000 | 1.5 MB | firmware |
| app1 | 0x190000 | 1.5 MB | firmware (update target) |
| spiffs | 0x310000 | 896 KB | LittleFS: GIFs, `cfg.bin` |
| coredump | 0x3F0000 | 64 KB | |

- Flashed **once over USB** before the port is hidden. It wipes LittleFS — GIFs get pushed again.
- **Never changed after the first car ships**: OTA can't rewrite the partition table.
- **896 KB is short for worst-case GIFs:** 4 full slots (255 frames, ~256 KB each) +
  `/anim.tmp` ≈ 1.3 MB, so this layout needs a frame cap (~150).
- Ways to shrink instead, if wanted: GIF compression (QGIF v3), fewer built-in GIFs, no mDNS,
  gzipped setup page. A custom IDF build was rejected as too heavy.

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
    alt display + gyro start
        C->>C: mark the new firmware valid
        D-->>U: updated to v0.5.0
    else crash before that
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
- **Rollback:** core 3.3.11 has `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`. The sketch defines
  `verifyRollbackLater()` → `true` and marks the new app valid only after the display and
  gyro start.

### CI

| Workflow | Today | To do |
|---|---|---|
| `pages.yml` | on push to `main` (app paths), release, dispatch: site root + `app/dev/` from `main` + `app/<tag>/` for every tag that has `web/app.js`; rebuilt whole each run | the Page at the root; `fw/<tag>/emocar.bin` for every release |
| `release.yml` | on tag `v*`: builds the Go server, creates the release | firmware job: arduino-cli 1.5.1 + core 3.3.11 pinned, `~/.arduino15` cached, tag stamped as `FW_VERSION`, `WIFI_ENABLED=1` |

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

### E. The Page at github.io

**Needs:** A, B. E6 (USB) needs nothing on the car.

1. [x] Car: CORS headers + `OPTIONS` + `MDNS.begin` → from a test page on github.io, Chrome
   reads `/status` after the LNA prompt; `emocar-xxxx.local` resolves from the PC
2. [x] The Page at the site root: connect box (`#car=`, typed, remembered), status dot,
   the error cases from DESIGN.md → connected to the car from the PC and the A50
3. [x] State cards + editor in the Page over WiFi (B4's app, cross-origin) → change a state's GIF
4. [ ] `/cfg` + `/telem` routes → state settings in the Page over WiFi (list + detail, live
   meters) → tune Dizzy and Happy from the PC and the A50
5. [ ] `#car=<ip>` link on the setup page's Done screen → setup → Page with no typing
6. [ ] USB link: Web Serial with the Go server's commands → cards, editor, state settings
   over USB

**Done:** everything a user does — states on/off, GIFs, state settings — done from the Page
over WiFi and over USB. `/dashboard` and Export stay in the Go server.

### C. Firmware from a browser

**Needs:** C1 after the WiFi code is near its final size (E1, E4) and before a car ships
with USB hidden. C4 needs E2.

1. [ ] Measure the real WiFi build → keep the default layout, or switch to `partitions.csv`
   (USB flash once, GIFs pushed again, frame cap)
2. [ ] `POST /update` + rollback check → curl a `.bin`; a broken `.bin` rolls back
3. [ ] CI firmware job + `fw/<tag>/emocar.bin` mirrored to Pages
4. [ ] Firmware dropdown in the Page (Releases API, older-version confirm, hard floor)

**Done:** update and go back a version from the Page.

### D. Touch pad

**Needs:** A. Hardware: TTP223 module (pads A/B open = momentary, active-high).

1. [ ] Wire it (GPIO3 proposed) and read tap / hold in `loop()`
2. [ ] Hold 2 s = WiFi on/off, with an LED signal; WiFi off at boot; `WIFI_ENABLED` flag removed
3. [ ] Hold 8 s = forget the saved WiFi
4. [ ] Gesture timings tunable in `/configs`
5. [ ] Tap = face ↔ clock (needs the clock feature)

**Done:** WiFi is off by default; battery draw with WiFi off matches today's firmware.

## Open

- **GPIO for the touch pad** — GPIO3 proposed, not confirmed. The C3's LED is GPIO8 = SDA
  and its BOOT button is GPIO9 = SCL, so neither is usable.
- **Clock** — time from NTP while WiFi is on; an I²C RTC module with a coin cell was
  discussed for keeping time with WiFi off.
- **The car's starter page** (`GET /` + `app/<tag>/`) — keep it as the any-browser path, or
  point it at the Page.
- **One Page for every firmware** — the Page at the root talks to cars on different
  firmware; it reads `api` from `/status`. How old an API it still supports is open.
- **Firmware over USB from the Page** — needs a flasher in the browser (e.g. esptool-js);
  not agreed.
- **State settings** — should users get Advanced at all? Hide Fast until it is
  real speed? Show "Spin this long" before spin is measured on the car?
- **Range** — C3 Super Mini antennas are often weak; measure on the car.
- **Home AP on channel 13** — after one flash the car fell back to the hotspot until RST;
  suspected channel 13 on the 2.4 GHz home AP.
