// cmd.cpp — the animation upload link. Payloads are streamed straight to LittleFS,
// never buffered in RAM.
#include <Arduino.h>
#include <LittleFS.h>
#include "config.h"
#include "cmd.h"
#include "anim.h"
#include "motion.h"
#include "cfg.h"
#include "telem.h"
#include "net.h"

static void replyErr(const char *msg) { Serial.printf("ERR %s\n", msg); }

int statusJson(char *body, size_t n) {
  int len = snprintf(body, n,
                     "{\"fw\":\"%s\",\"api\":%d,\"state\":\"%s\",\"heap\":%lu,\"uptime\":%lu,"
                     "\"wifi\":\"%s\","
                     "\"profile\":\"%s\",\"w\":%d,\"h\":%d,\"format\":\"%s\",\"maxFrames\":%d,\"slots\":[",
                     FW_VERSION, API_VERSION, carStateName(motionGet().state),
                     (unsigned long)ESP.getFreeHeap(), (unsigned long)(millis() / 1000),
                     netModeName(), DISP_PROFILE, DISP_W, DISP_H, dispFormatName(), ANIM_MAX_FRAMES);
  for (int i = 0; i < CAR_STATE_COUNT; i++) {
    uint16_t frames; uint32_t bytes;
    bool file = animSlotInfo(i, frames, bytes);
    len += snprintf(body + len, n - len,
                    "%s{\"file\":%s,\"frames\":%u,\"bytes\":%lu,\"rev\":%lu}",
                    i ? "," : "", file ? "true" : "false",
                    file ? frames : 0, file ? (unsigned long)bytes : 0,
                    (unsigned long)animSlotRev(i));
  }
  len += snprintf(body + len, n - len, "]}");
  return len;
}

static void handleStatus() {
  char body[600];
  statusJson(body, sizeof body);
  // At TX timeout 0 a write larger than the 256-byte TX buffer is cut, newline and all.
  Serial.setTxTimeoutMs(SER_IO_TIMEOUT_MS);
  Serial.printf("OK %s\n", body);
  Serial.setTxTimeoutMs(0);
}

// What a GET or PUT is for: a state's slot (>= 0), the startup screen, or picture screen n.
#define TGT_BOOT      (-1)
#define TGT_SCREEN(n) (-2 - (n))
static int screenOf(int tgt) { return -2 - tgt; }

// A picture screen nobody replaced answers with its built-in: the server shows what the car shows.
static void handleGetAnim(int tgt) {
  uint16_t frames; uint32_t bytes;
  char path[24] = BOOT_ANIM_PATH;
  bool have;
  if (tgt >= 0) { animSlotPath(tgt, path, sizeof path); have = animSlotInfo(tgt, frames, bytes); }
  else if (tgt == TGT_BOOT) have = animBootInfo(frames, bytes);
  else { animScreenPath(screenOf(tgt), path, sizeof path); have = animScreenInfo(screenOf(tgt), frames, bytes); }
  File f;
  if (have) f = LittleFS.open(path, "r");
  const uint8_t *pm = nullptr; uint32_t pmLen = 0;
  if (!f && tgt <= TGT_SCREEN(0)) animScreenBuiltin(screenOf(tgt), pm, pmLen);
  if (!f && !pm) {
    replyErr(tgt == TGT_BOOT ? "no startup screen" : "placeholder in use");
    return;
  }
  // The TX timeout is 0 so telemetry never stalls the loop, but that drops bytes on a
  // payload this size.
  Serial.setTxTimeoutMs(SER_IO_TIMEOUT_MS);
  Serial.printf("OK %lu\n", (unsigned long)(f ? f.size() : pmLen));
  uint8_t buf[512];
  int n;
  if (!f) Serial.write(pm, pmLen);
  else while ((n = f.read(buf, sizeof buf)) > 0) Serial.write(buf, n);
  Serial.flush();
  Serial.setTxTimeoutMs(0);
  if (f) f.close();
}

// Receive into ANIM_TMP_PATH. Returns false with `err` filled on failure.
//
// One chunk in flight, ACKed only once it is on flash: the USB CDC driver drops whatever
// doesn't fit its RX queue, and nothing retransmits it.
static bool receivePayload(long payloadLen, char *err, size_t errLen) {
  LittleFS.remove(ANIM_TMP_PATH);
  File f = LittleFS.open(ANIM_TMP_PATH, "w");
  if (!f) { snprintf(err, errLen, "open tmp failed"); return false; }

  Serial.printf("READY %d\n", CMD_CHUNK);
  Serial.setTimeout(SER_IO_TIMEOUT_MS);

  uint8_t buf[CMD_CHUNK];
  long got = 0;
  while (got < payloadLen) {
    size_t want = min((long)CMD_CHUNK, payloadLen - got);
    size_t n = Serial.readBytes(buf, want);
    if (n != want) {
      f.close();
      snprintf(err, errLen, "short transfer: %ld of %ld bytes (chunk gave %u of %u)",
               got, payloadLen, (unsigned)n, (unsigned)want);
      return false;
    }
    if (f.write(buf, n) != n) {
      f.close();
      snprintf(err, errLen, "flash write failed at %ld of %ld bytes", got, payloadLen);
      return false;
    }
    got += n;
    Serial.printf("ACK %ld\n", got);
  }
  f.close();
  return true;
}

static void handlePutAnim(int tgt, long payloadLen) {
  if (payloadLen < 0 || !animUploadLenOk(payloadLen)) {
    replyErr("bad length");
    return;
  }
  animScreen(SCR_RECEIVING);

  char err[96];
  QgifInfo info;
  if (!receivePayload(payloadLen, err, sizeof err)) {
    LittleFS.remove(ANIM_TMP_PATH);
    replyErr(err);
    return;
  }
  if (!(tgt >= 0 ? animCommitTmp(tgt, payloadLen, info, err, sizeof err)
        : tgt == TGT_BOOT ? animBootCommitTmp(payloadLen, info, err, sizeof err)
        : animScreenCommitTmp(screenOf(tgt), payloadLen, info, err, sizeof err))) {
    replyErr(err);
    return;
  }
  Serial.printf("OK %ld\n", payloadLen);
}

// BOOT -> OK <frames> <bytes> (0 0 = none) · BOOT DEL -> OK · BOOT <len> -> as PUT ·
// BOOT GET -> as GET. SCREEN <n> takes the same four for picture screen n, where none
// means the built-in: GET then sends that, and a PUT or DEL shows the screen as it now is.
// USB only: these are the dev's, the Page has no say in them.
static void handleExtra(const char *args, int tgt) {
  bool boot = tgt == TGT_BOOT;
  if (!*args) {
    uint16_t frames = 0; uint32_t bytes = 0;
    if (!(boot ? animBootInfo(frames, bytes) : animScreenInfo(screenOf(tgt), frames, bytes))) frames = bytes = 0;
    Serial.printf("OK %u %lu\n", frames, (unsigned long)bytes);
    return;
  }
  if (!strcmp(args, "GET")) { handleGetAnim(tgt); return; }
  char *end;
  long len = strtol(args, &end, 10);
  if (!strcmp(args, "DEL")) {
    if (boot) animBootRemove(); else animScreenRemove(screenOf(tgt));
    Serial.printf("OK\n");
  }
  else if (*end) { replyErr("takes nothing, GET, DEL or a length"); return; }
  else handlePutAnim(tgt, len);
  if (boot) animShow(motionGet().state);         // leave the receiving screen, or the removed one
  else netShowScreen((Screen)screenOf(tgt));
}

static void handleScreen(const char *args) {
  char *rest;
  long n = strtol(args, &rest, 10);
  if (rest == args || n < 0 || n >= SCREEN_COUNT || (*rest && *rest != ' ')) { replyErr("bad screen"); return; }
  handleExtra(rest + (*rest ? 1 : 0), TGT_SCREEN(n));
}

static void handleCfg(char *args) {
  char err[96];
  if (!strcmp(args, "RESET")) cfgReset();
  else if (!strncmp(args, "SET ", 4)) {
    if (!cfgSet(args + 4, err, sizeof err)) { replyErr(err); return; }
  } else if (*args) { replyErr("CFG takes nothing, SET or RESET"); return; }
  Serial.print("OK ");
  cfgPrintJson(Serial);
  Serial.print('\n');
}

static void handleName(const char *name) {
  char err[64];
  if (*name && !netSetName(name, err, sizeof err)) { replyErr(err); return; }
  Serial.printf("OK %s\n", *name ? name : netName());
}

// WIFI -> OK <mode>; WIFI ON / WIFI OFF switch the radio, as the touch pad does.
static void handleWifi(const char *arg) {
  bool on = !strcmp(arg, "ON");
  if (*arg && !on && strcmp(arg, "OFF")) { replyErr("WIFI, WIFI ON or WIFI OFF"); return; }
  if (*arg && !netSetOn(on)) { replyErr("the car is busy"); return; }
  Serial.printf("OK %s\n", netModeName());
}

static void handleLine(char *line) {
  if (!strncmp(line, "NAME", 4) && (line[4] == 0 || line[4] == ' ')) {
    handleName(line + (line[4] ? 5 : 4));
    return;
  }
  if (!strncmp(line, "WIFI", 4) && (line[4] == 0 || line[4] == ' ')) {
    handleWifi(line + (line[4] ? 5 : 4));
    return;
  }
  if (!strncmp(line, "BOOT", 4) && (line[4] == 0 || line[4] == ' ')) {
    handleExtra(line + (line[4] ? 5 : 4), TGT_BOOT);
    return;
  }
  if (!strncmp(line, "SCREEN", 6) && (line[6] == 0 || line[6] == ' ')) {
    handleScreen(line + (line[6] ? 7 : 6));
    return;
  }
  if (!strncmp(line, "CFG", 3) && (line[3] == 0 || line[3] == ' ')) {
    handleCfg(line + (line[3] ? 4 : 3));
    return;
  }
  char verb[8] = "";
  int slot = -1;
  long len = 0;
  int fields = sscanf(line, "%7s %d %ld", verb, &slot, &len);

  if (fields >= 1 && !strcmp(verb, "STATUS")) {
    handleStatus();
  } else if (fields == 2 && !strcmp(verb, "TELEM")) {
    telemLease(slot);                  // no reply: the T lines are the answer
  } else if (fields >= 1 && !strcmp(verb, "ZERO")) {
    telemZero();
    Serial.printf("OK\n");
  } else if (slot < 0 || slot >= CAR_STATE_COUNT) {
    replyErr("bad slot");
  } else if (fields == 2 && !strcmp(verb, "GET")) {
    handleGetAnim(slot);
  } else if (fields == 3 && !strcmp(verb, "PUT")) {
    handlePutAnim(slot, len);
    animShow(motionGet().state);       // leave the receiving screen
  } else {
    replyErr("unknown command");
  }
}

void cmdPoll() {
  static char line[CMD_LINE_MAX];
  static size_t len = 0;
  static bool tooLong = false;

  while (Serial.available()) {
    int c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (len + 1 < sizeof line) line[len++] = (char)c;
      else tooLong = true;
      continue;
    }
    if (len == 0) continue;            // blank line, or the second half of a CRLF
    line[len] = 0;
    len = 0;
    // A cut-off "CFG SET SHAKE_DPS=35|0" would apply the wrong number: refuse it.
    if (tooLong) { tooLong = false; replyErr("line too long"); return; }
    handleLine(line);
    return;                            // one command per loop
  }
}
