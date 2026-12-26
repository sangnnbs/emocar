// anim.cpp — plays one .qgif per CarState without blocking. File frames are streamed one
// at a time, so animation size is bounded by flash, not RAM.
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_random.h>
#include "config.h"
#include "display.h"
#include "anim.h"
#include "anim_data.h"
#include "screen_data.h"

#define DEFAULT_FRAME_MS 100

static uint8_t  frameBuf[DISP_FRAME_BYTES];
static bool     pmValid[ANIM_COUNT];
static QgifInfo pmInfo[ANIM_COUNT];
static bool     fsValid[ANIM_COUNT];
static QgifInfo fsInfo[ANIM_COUNT];
static uint32_t fsBytes[ANIM_COUNT];

#define CUR_BOOT ANIM_COUNT               // `cur` while the startup screen plays: no slot has it
#define CUR_SCREEN (ANIM_COUNT + 1)       // ...and while picture screen s plays: CUR_SCREEN + s
static int      cur = -1;                // slot being played, -1 = text screen
static bool     curFromFile;
static const uint8_t *curData;          // the PROGMEM .qgif playing when !curFromFile
static File     curFile;
static QgifInfo curInfo;
static uint16_t delays[QGIF_MAX_FRAMES]; // delay table of the current file animation
static uint16_t frame;                   // next frame to draw
static uint32_t nextAt;                  // millis() at which to draw it

static uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }

static bool validSlot(int i) { return i >= 0 && i < ANIM_COUNT; }

void animSlotPath(int slot, char *buf, size_t n) { snprintf(buf, n, ANIM_PATH_FMT, slot); }

const char *dispFormatName() {
  return DISP_FORMAT == 0 ? "mono1" : DISP_FORMAT == 1 ? "gray4" : "rgb565";
}

bool qgifParse(const uint8_t *hdr, uint32_t fileLen, QgifInfo &out) {
  uint16_t n, w, h;
  uint8_t fmt;
  if (!memcmp(hdr, "QGF2", 4)) {
    fmt = hdr[4];
    w = rd16(hdr + 5); h = rd16(hdr + 7); n = rd16(hdr + 9);
    out.headerLen = 11;
  } else {
    fmt = 0;
    n = hdr[0]; w = rd16(hdr + 1); h = rd16(hdr + 3);
    out.headerLen = 5;
  }
  out.frames = n;
  out.dataOff = out.headerLen + 2u * n;
  return n > 0 && n <= QGIF_MAX_FRAMES && w == DISP_W && h == DISP_H && fmt == DISP_FORMAT &&
         fileLen == out.dataOff + (uint32_t)DISP_FRAME_BYTES * n;
}

bool qgifCheckFile(const char *path, QgifInfo &out, uint32_t &size) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  size = f.size();
  uint8_t hdr[QGIF_HDR_MAX];
  bool ok = size >= QGIF_HDR_MAX && f.read(hdr, sizeof hdr) == sizeof hdr &&
            qgifParse(hdr, size, out);
  f.close();
  return ok;
}

static bool qgifParsePm(const AnimEntry &e, QgifInfo &out) {
  if (e.len < QGIF_HDR_MAX) return false;
  uint8_t hdr[QGIF_HDR_MAX];
  memcpy_P(hdr, e.data, sizeof hdr);
  return qgifParse(hdr, e.len, out);
}

static void closeCurFile() { if (curFile) curFile.close(); }

static void probeSlot(int i) {
  char path[24]; animSlotPath(i, path, sizeof path);
  fsValid[i] = qgifCheckFile(path, fsInfo[i], fsBytes[i]);
  if (!fsValid[i]) fsBytes[i] = 0;
}

static bool openFile(const char *path, const QgifInfo &info) {
  closeCurFile();
  curFile = LittleFS.open(path, "r");
  if (!curFile) return false;
  curInfo = info;
  curFile.seek(curInfo.headerLen);
  if (curFile.read((uint8_t *)delays, 2u * curInfo.frames) == 2u * curInfo.frames) {
    curFromFile = true;
    return true;
  }
  curFile.close();
  return false;
}

// Open the best source for slot i and load its delay table. False = nothing playable.
static bool openSlot(int i) {
  closeCurFile();
  if (fsValid[i]) {
    char path[24]; animSlotPath(i, path, sizeof path);
    if (openFile(path, fsInfo[i])) return true;
    fsValid[i] = false;                  // file went bad underneath us
  }
  if (pmValid[i]) { curFromFile = false; curInfo = pmInfo[i]; curData = ANIM[i].data; return true; }
  return false;
}

static void drawFrame(uint16_t i) {
  uint32_t off = curInfo.dataOff + (uint32_t)i * DISP_FRAME_BYTES;
  if (curFromFile) {
    curFile.seek(off);
    if (curFile.read(frameBuf, DISP_FRAME_BYTES) != DISP_FRAME_BYTES) return;
  } else {
    memcpy_P(frameBuf, curData + off, DISP_FRAME_BYTES);
  }
  displayFrame(frameBuf);
}

static uint16_t frameDelay(uint16_t i) {
  uint16_t ms;
  if (curFromFile) {
    ms = delays[i];
  } else {
    uint8_t d[2];
    memcpy_P(d, curData + curInfo.headerLen + 2u * i, 2);
    ms = rd16(d);
  }
  if (ms == 0) ms = DEFAULT_FRAME_MS;
  return ms < ANIM_MIN_FRAME_MS ? ANIM_MIN_FRAME_MS : ms;
}

// Random start: a reboot changes it too.
static uint32_t slotRev[ANIM_COUNT];

void animBegin() {
  displayBegin();
  uint32_t base = esp_random();
  for (int i = 0; i < ANIM_COUNT; i++) slotRev[i] = base;
  for (int i = 0; i < ANIM_COUNT; i++) {
    pmValid[i] = qgifParsePm(ANIM[i], pmInfo[i]);
    probeSlot(i);
  }
}

void animMessage(const char *l1, const char *l2, const char *l3) {
  cur = -1;                              // a later animShow() must redraw
  closeCurFile();
  displayMessage(l1, l2, l3);
}

void animShow(CarState s) {
  int i = (int)s;
  if (i == cur) return;
  if (!validSlot(i) || !openSlot(i)) { animMessage("bad anim", carStateName(s)); return; }
  cur = i; frame = 0; nextAt = millis();
  animTick();                            // draw frame 0 now
}

void animTick() {
  if (displayTick() && DEBUG_LOG) Serial.println("oled: lost power, set up again");
  if (cur < 0) return;
  uint32_t now = millis();
  if ((int32_t)(now - nextAt) < 0) return;
  drawFrame(frame);
  nextAt = now + frameDelay(frame);
  frame = (frame + 1) % curInfo.frames;
}

void animReload(int slot) {
  if (!validSlot(slot)) return;
  slotRev[slot]++;
  bool replaying = (slot == cur);
  if (replaying) { cur = -1; closeCurFile(); }   // release the old file before probing
  probeSlot(slot);
  if (replaying) animShow((CarState)slot);
}

bool animSlotInfo(int slot, uint16_t &frames, uint32_t &bytes) {
  if (!validSlot(slot) || !fsValid[slot]) return false;
  frames = fsInfo[slot].frames; bytes = fsBytes[slot];
  return true;
}

uint32_t animSlotRev(int slot) { return validSlot(slot) ? slotRev[slot] : 0; }

bool animUploadLenOk(uint32_t len) {
  return len >= QGIF_HDR_MAX + 2 + DISP_FRAME_BYTES && len <= ANIM_MAX_BYTES;
}

// Check that ANIM_TMP_PATH is a `len`-byte .qgif of at most maxFrames, then rename it to path.
static bool commitTmp(const char *path, uint16_t maxFrames, uint32_t len, QgifInfo &info,
                      char *err, size_t errLen) {
  uint32_t size;
  if (!qgifCheckFile(ANIM_TMP_PATH, info, size) || size != len) {
    snprintf(err, errLen, "not a %dx%d %s qgif", DISP_W, DISP_H, dispFormatName());
  } else if (info.frames > maxFrames) {
    snprintf(err, errLen, "%u frames, at most %u", info.frames, maxFrames);
  } else {
    LittleFS.remove(path);
    if (LittleFS.rename(ANIM_TMP_PATH, path)) return true;
    snprintf(err, errLen, "rename failed");
  }
  LittleFS.remove(ANIM_TMP_PATH);
  return false;
}

bool animCommitTmp(int slot, uint32_t len, QgifInfo &info, char *err, size_t errLen) {
  if (!validSlot(slot)) {
    snprintf(err, errLen, "bad slot");
    LittleFS.remove(ANIM_TMP_PATH);
    return false;
  }
  char path[24]; animSlotPath(slot, path, sizeof path);
  if (!commitTmp(path, QGIF_MAX_FRAMES, len, info, err, errLen)) return false;
  animReload(slot);
  return true;
}

bool animBootInfo(uint16_t &frames, uint32_t &bytes) {
  QgifInfo info;
  if (!qgifCheckFile(BOOT_ANIM_PATH, info, bytes)) return false;
  frames = info.frames;
  return true;
}

bool animShowBoot() {
  QgifInfo info; uint32_t size;
  if (!qgifCheckFile(BOOT_ANIM_PATH, info, size) || !openFile(BOOT_ANIM_PATH, info)) return false;
  cur = CUR_BOOT; frame = 0; nextAt = millis();
  animTick();
  return true;
}

void animBootRemove() {
  if (cur == CUR_BOOT) { cur = -1; closeCurFile(); }   // the caller shows something else
  LittleFS.remove(BOOT_ANIM_PATH);
}

bool animBootCommitTmp(uint32_t len, QgifInfo &info, char *err, size_t errLen) {
  return commitTmp(BOOT_ANIM_PATH, BOOT_MAX_FRAMES, len, info, err, errLen);
}

bool animBuiltin(int slot, const uint8_t *&data, uint32_t &len) {
  if (!validSlot(slot) || !pmValid[slot]) return false;
  data = ANIM[slot].data; len = ANIM[slot].len;
  return true;
}

// ---- picture screens --------------------------------------------------------------------

static_assert(sizeof SCREENS / sizeof SCREENS[0] == SCREEN_COUNT, "screen_data.h and enum Screen disagree");

static bool validScreen(int s) { return s >= 0 && s < SCREEN_COUNT; }

void animScreenPath(int s, char *buf, size_t n) { snprintf(buf, n, SCREEN_PATH_FMT, s); }

// Stop playing screen s, so its file can be replaced or removed. The caller shows something else.
static void releaseScreen(int s) {
  if (cur == CUR_SCREEN + s) { cur = -1; closeCurFile(); }
}

void animScreen(Screen s) {
  char path[24]; animScreenPath(s, path, sizeof path);
  QgifInfo info; uint32_t size;
  cur = -1;
  if (!qgifCheckFile(path, info, size) || !openFile(path, info)) {
    closeCurFile();
    if (!qgifParsePm(SCREENS[s], curInfo)) return;
    curFromFile = false; curData = SCREENS[s].data;
  }
  cur = CUR_SCREEN + s; frame = 0; nextAt = millis();
  animTick();
}

bool animScreenInfo(int s, uint16_t &frames, uint32_t &bytes) {
  if (!validScreen(s)) return false;
  char path[24]; animScreenPath(s, path, sizeof path);
  QgifInfo info;
  if (!qgifCheckFile(path, info, bytes)) return false;
  frames = info.frames;
  return true;
}

bool animScreenBuiltin(int s, const uint8_t *&data, uint32_t &len) {
  if (!validScreen(s)) return false;
  data = SCREENS[s].data; len = SCREENS[s].len;
  return true;
}

void animScreenRemove(int s) {
  if (!validScreen(s)) return;
  releaseScreen(s);
  char path[24]; animScreenPath(s, path, sizeof path);
  LittleFS.remove(path);
}

bool animScreenCommitTmp(int s, uint32_t len, QgifInfo &info, char *err, size_t errLen) {
  if (!validScreen(s)) {
    snprintf(err, errLen, "bad screen");
    LittleFS.remove(ANIM_TMP_PATH);
    return false;
  }
  releaseScreen(s);
  char path[24]; animScreenPath(s, path, sizeof path);
  return commitTmp(path, SCREEN_MAX_FRAMES, len, info, err, errLen);
}
