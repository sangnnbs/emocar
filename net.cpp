#include "config.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <StreamString.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_app_format.h>
#include <esp_system.h>
#include <uri/UriBraces.h>
#include "net.h"
#include "anim.h"
#include "cmd.h"
#include "cfg.h"
#include "motion.h"
#include "setup_page.h"
#include "app_page.h"

enum Mode { OFF, JOINING, SETUP, ONLINE };
enum Join { J_IDLE, J_TRYING, J_OK, J_FAIL };

static WebServer server(80);
static DNSServer dns;

static char host[16];
static Mode mode = OFF;
static Join join = J_IDLE;
static String trySsid, tryPass;
static const char *failWhy = "";
static uint32_t joinStart, doneAt, forgetAt, rebootAt;
static bool online, stationSeen;
static uint32_t msgShownAt;

static void showMsg(const char *l1, const char *l2, const char *l3, uint32_t now) {
  animMessage(l1, l2, l3);
  msgShownAt = now | 1;
}

static String jsonEscape(const String &s) {
  String o;
  o.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) { char u[7]; snprintf(u, sizeof u, "\\u%04x", c); o += u; }
    else o += c;
  }
  return o;
}

static void sendJson(const String &body) { server.send(200, "application/json", body); }

static void handleScan() {
  int n = WiFi.scanComplete();
  if (server.hasArg("again") && n != WIFI_SCAN_RUNNING) { WiFi.scanDelete(); n = WIFI_SCAN_FAILED; }
  if (n == WIFI_SCAN_FAILED) WiFi.scanNetworks(true);
  if (n < 0) { sendJson("{\"busy\":true}"); return; }
  String out = "{\"nets\":[";
  for (int i = 0; i < n; i++) {
    if (i) out += ',';
    out += "{\"ssid\":\"" + jsonEscape(WiFi.SSID(i)) + "\",\"rssi\":" + WiFi.RSSI(i);
    out += ",\"open\":";
    out += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false";
    out += '}';
  }
  out += "]}";
  sendJson(out);
}

static void handleSave() {
  String ssid = server.arg("ssid"), pass = server.arg("pass");
  const char *bad = nullptr;
  if (ssid.length() == 0 || ssid.length() > 32) bad = "Wi-Fi name must be 1 to 32 characters";
  else if (pass.length() > 64 || (pass.length() > 0 && pass.length() < 8))
    bad = "Password must be 8 to 64 characters, or empty for an open Wi-Fi";
  else if (join == J_TRYING) bad = "Still trying the last one, wait a moment";
  if (bad) { server.send(400, "application/json", String("{\"error\":\"") + bad + "\"}"); return; }
  trySsid = ssid;
  tryPass = pass;
  failWhy = "";
  join = J_TRYING;
  joinStart = millis();
  sendJson("{\"ok\":true}");
  showMsg("WIFI", "joining", ssid.c_str(), joinStart);
  WiFi.begin(ssid.c_str(), pass.c_str());
}

static void handleJoin() {
  String out = "{\"state\":\"";
  out += join == J_IDLE ? "idle" : join == J_TRYING ? "trying" : join == J_OK ? "ok" : "fail";
  out += "\",\"ssid\":\"" + jsonEscape(trySsid) + "\",\"ip\":\"";
  if (join == J_OK) out += WiFi.localIP().toString();
  out += "\",\"why\":\"";
  out += failWhy;
  out += "\",\"host\":\"";
  out += host;
  out += "\"}";
  sendJson(out);
}

static void handleStatus() {
  char body[600];
  statusJson(body, sizeof body);
  server.sendHeader("Cache-Control", "no-store");
  sendJson(body);
  // The first answer after boot ends an updated firmware's trial (verifyRollbackLater in
  // emocar.ino): the car started and can be reached, so it can be updated again. It may
  // still be waiting for its gyro: setup() serves WiFi during that wait.
  static bool confirmed;
  if (!confirmed) { confirmed = true; esp_ota_mark_app_valid_cancel_rollback(); }
}

static void sendCfg() {
  StreamString body;
  body.reserve(1800);
  cfgPrintJson(body);
  server.sendHeader("Cache-Control", "no-store");
  sendJson(body);
}

static void handleCfgPost() {
  if (!server.hasArg("plain")) {
    server.send(415, "text/plain", "send NAME=value pairs as text/plain");
    return;
  }
  String args = server.arg("plain");
  char err[96];
  if (!cfgSet(args.begin(), err, sizeof err)) { server.send(400, "text/plain", err); return; }
  sendCfg();
}

static void handleTelem() {
  const Motion &m = motionGet();
  char body[160];
  snprintf(body, sizeof body,
           "{\"state\":\"%s\",\"hand\":%s,\"rms\":%.2f,\"roll\":%.1f,"
           "\"swings\":[%d,%d,%d],\"spin\":%lu}",
           carStateName(m.state), m.handCtx ? "true" : "false", m.rms, m.rollAcc,
           m.swings[0], m.swings[1], m.swings[2], (unsigned long)m.spinMs);
  server.sendHeader("Cache-Control", "no-store");
  sendJson(body);
}

static void handleForget() {
  if (mode != ONLINE) { server.send(404, "text/plain", "Not found"); return; }
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
  forgetAt = millis() | 1;
  sendJson("{\"ok\":true}");
}

static int animSlotArg() {
  String a = server.pathArg(0);
  int slot = a.length() == 1 ? a[0] - '0' : -1;
  return slot >= 0 && slot < CAR_STATE_COUNT ? slot : -1;
}

static void handleAnim() {
  int slot = animSlotArg();
  if (slot < 0) { server.send(400, "text/plain", "bad slot"); return; }
  server.sendHeader("Cache-Control", "no-store");
  uint16_t frames; uint32_t bytes;
  char path[24]; animSlotPath(slot, path, sizeof path);
  File f;
  if (animSlotInfo(slot, frames, bytes) && (f = LittleFS.open(path, "r"))) {
    server.streamFile(f, "application/octet-stream");
    f.close();
    return;
  }
  const uint8_t *data; uint32_t len;
  if (animBuiltin(slot, data, len)) server.send_P(200, "application/octet-stream", (PGM_P)data, len);
  else server.send(404, "text/plain", "no animation");
}

static File upFile;
static char upErr[96];

static bool isMultipart() { return server.header("Content-Type").startsWith("multipart/"); }

// The body arrives in HTTP_RAW_BUFLEN pieces, each written to ANIM_TMP_PATH at once.
static void animBody() {
  if (isMultipart()) return;
  HTTPRaw &r = server.raw();
  if (r.status == RAW_START) {
    upErr[0] = 0;
    int slot = animSlotArg();
    if (slot < 0) { snprintf(upErr, sizeof upErr, "bad slot"); return; }
    if (!animUploadLenOk(server.clientContentLength())) { snprintf(upErr, sizeof upErr, "bad length"); return; }
    animMessage("UPDATING", "receiving anim", carStateName((CarState)slot));
    LittleFS.remove(ANIM_TMP_PATH);
    upFile = LittleFS.open(ANIM_TMP_PATH, "w");
    if (!upFile) snprintf(upErr, sizeof upErr, "open tmp failed");
  } else if (r.status == RAW_WRITE) {
    if (upErr[0] || !upFile) return;
    if (upFile.write(r.buf, r.currentSize) != r.currentSize)
      snprintf(upErr, sizeof upErr, "flash write failed at %u bytes", (unsigned)r.totalSize);
  } else {
    if (upFile) upFile.close();
    if (r.status == RAW_ABORTED) {
      LittleFS.remove(ANIM_TMP_PATH);
      animShow(motionGet().state);
    }
  }
}

static void animPost() {
  if (isMultipart()) { server.send(415, "text/plain", "send the .qgif as the raw body"); return; }
  int slot = animSlotArg();
  QgifInfo info;
  uint32_t len = server.clientContentLength();
  bool ok = !upErr[0] && animCommitTmp(slot, len, info, upErr, sizeof upErr);
  if (!ok) LittleFS.remove(ANIM_TMP_PATH);
  animShow(motionGet().state);
  if (!ok) { server.send(400, "text/plain", upErr); return; }
  sendJson(String("{\"frames\":") + info.frames + ",\"bytes\":" + len + "}");
}

// ---------- firmware update ----------
// The raw body is a firmware .bin, written to the spare app slot as it arrives. The slot
// becomes the boot slot only after the whole image passes its hash check, so a refused or
// broken upload leaves the running firmware as it was.
static bool upStarted, upForbidden;
static int upPct;

static void updateFail(const char *why) {
  snprintf(upErr, sizeof upErr, "%s", why);
  if (Update.isRunning()) Update.abort();
}

static void updateBody() {
  if (isMultipart()) return;
  HTTPRaw &r = server.raw();
  if (r.status == RAW_START) {
    upErr[0] = 0; upStarted = true; upForbidden = false; upPct = 0;
    String origin = server.header("Origin");
    if (origin.length() && origin != UPDATE_ORIGIN) { upForbidden = true; updateFail("origin not allowed"); }
    else if (rebootAt) updateFail("the car is restarting");
    else if (!server.clientContentLength()) updateFail("no firmware in the request");
    else if (!Update.begin(server.clientContentLength())) updateFail(Update.errorString());
    else animMessage("UPDATING", "firmware", "0%");
  } else if (r.status == RAW_WRITE) {
    if (upErr[0]) return;
    if (r.totalSize == r.currentSize) {          // first piece: an app has its descriptor here,
      uint32_t magic = 0;                        // a full-flash image starts with the bootloader
      const size_t at = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
      if (r.currentSize >= at + sizeof magic) memcpy(&magic, r.buf + at, sizeof magic);
      if (magic != ESP_APP_DESC_MAGIC_WORD) { updateFail("not an app firmware file"); return; }
    }
    if (Update.write(r.buf, r.currentSize) != r.currentSize) { updateFail(Update.errorString()); return; }
    int pct = Update.progress() * 100 / Update.size();
    if (pct / 10 != upPct / 10) {
      char l3[8]; snprintf(l3, sizeof l3, "%d%%", pct);
      animMessage("UPDATING", "firmware", l3);
    }
    upPct = pct;
  } else if (r.status == RAW_ABORTED) {          // the client went away: no reply, old firmware stays
    if (Update.isRunning()) Update.abort();
    upStarted = false;
    animShow(motionGet().state);
  }
}

static void updatePost() {
  if (isMultipart()) { server.send(415, "text/plain", "send the .bin as the raw body"); return; }
  if (!upStarted) { server.send(400, "text/plain", "no firmware in the request"); return; }
  upStarted = false;
  if (!upErr[0] && !Update.end()) updateFail(Update.errorString());
  if (upErr[0]) {
    if (upForbidden) animShow(motionGet().state);
    else showMsg("UPDATE FAILED", upErr, "", millis());
    server.send(upForbidden ? 403 : 400, "text/plain", upErr);
    return;
  }
  animMessage("UPDATED", "restarting", "");
  rebootAt = millis() | 1;
  sendJson("{\"ok\":true}");
}

static void handleOther() {
  if (server.method() == HTTP_OPTIONS) { server.send(204); return; }
  if (mode != SETUP) { server.send(404, "text/plain", "Not found"); return; }
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

static WebServer::THandlerFunction setupOnly(void (*h)()) {
  return [h] { if (mode == SETUP) h(); else handleOther(); };
}

static bool loadSaved(String &ssid, String &pass) {
  Preferences p;
  p.begin("wifi", true);
  ssid = p.getString("ssid", "");
  pass = p.getString("pass", "");
  p.end();
  return ssid.length() > 0;
}

static void save(const String &ssid, const String &pass) {
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
}

static bool nameOk(const char *s) {
  size_t n = strlen(s);
  if (n < 1 || n >= sizeof host || s[0] == '-' || s[n - 1] == '-') return false;
  for (; *s; s++)
    if (!(*s >= 'a' && *s <= 'z') && !(*s >= '0' && *s <= '9') && *s != '-') return false;
  return true;
}

const char *netName() { return host; }

bool netSetName(const char *name, char *err, size_t n) {
  if (!nameOk(name)) {
    snprintf(err, n, "name: 1-%d of a-z 0-9 -, no - at either end", (int)sizeof host - 1);
    return false;
  }
  if (rebootAt) { snprintf(err, n, "the car is restarting"); return false; }
  Preferences p;
  p.begin("car", false);               // not "wifi": Forget WiFi clears that, the name stays
  bool ok = p.putString("name", name) > 0;
  p.end();
  if (!ok) { snprintf(err, n, "name not saved"); return false; }
  rebootAt = millis() | 1;
  return true;
}

static void startSetup(const char *note = "") {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(host, WIFI_AP_PASS);
  const IPAddress ap(192, 168, 4, 1);
  WiFi.softAPConfig(ap, ap, IPAddress(255, 255, 255, 0), IPAddress(0, 0, 0, 0), ap);
  WiFi.AP.enableDhcpCaptivePortal();
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());
  WiFi.scanNetworks(true);

  mode = SETUP;
  showMsg("SCAN QR", host, note, millis());
}

// ---- the radio, on and off --------------------------------------------------------------
//
// Off at power-on: the radio costs ~80-100 mA, half the battery. It comes on from the touch
// pad or the USB `WIFI ON`, and stays on until it is switched off or the car loses power.
// Two restarts must come back with it on, or the car would drop off the WiFi by itself:
//   - a restart the car did while the radio was on (an update, a rename, a state switched on
//     from the Page): `keepOn` sits in memory that a restart keeps and a power-on doesn't;
//   - firmware still on trial after an update: it is confirmed by answering /status, so it
//     has to be reachable. This also covers the update from a firmware that had no `keepOn`.
#define KEEP_ON 0x57694f6eu
RTC_NOINIT_ATTR static uint32_t keepOn;

static bool onAtBoot() {
  if (esp_reset_reason() == ESP_RST_SW && keepOn == KEEP_ON) return true;
  esp_ota_img_states_t st;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
         st == ESP_OTA_IMG_PENDING_VERIFY;
}

static void radioOn(const char *note = "") {
  WiFi.setHostname(host);
  String ssid, pass;
  if (loadSaved(ssid, pass)) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());
    joinStart = millis();
    mode = JOINING;
    showMsg("WIFI ON", "joining", ssid.c_str(), joinStart);
  } else {
    startSetup(note);
  }
  MDNS.begin(host);
  server.begin();
  keepOn = KEEP_ON;
}

static void radioOff() {
  server.stop();
  MDNS.end();
  dns.stop();
  WiFi.scanDelete();
  WiFi.setAutoReconnect(false);
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  mode = OFF;
  join = J_IDLE;
  online = stationSeen = false;
  forgetAt = 0;
  tryPass = "";
  keepOn = 0;
}

bool netIsOn() { return mode != OFF; }
const char *netModeName() {
  return mode == OFF ? "off" : mode == SETUP ? "setup" : mode == JOINING ? "joining" : "online";
}
// An update is arriving or the car is about to restart: the screen and the radio are taken.
bool netBusy() { return upStarted || rebootAt; }

bool netSetOn(bool on) {
  if (netBusy()) return false;
  if (on == (mode != OFF)) return true;
  if (on) radioOn();
  else { radioOff(); showMsg("WIFI OFF", host, "", millis()); }
  return true;
}

// Clear the saved WiFi and open the setup hotspot, whatever the radio was doing.
bool netForget() {
  if (netBusy()) return false;
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
  if (mode != OFF) radioOff();
  radioOn("WiFi forgotten");
  return true;
}

void netShowMsg(const char *l1, const char *l2, const char *l3) { showMsg(l1, l2, l3, millis()); }

// The car's name, where it is on the network, and its firmware, for WIFI_IP_SHOW_MS.
void netShowInfo() {
  if (netBusy()) return;
  char where[24];
  if (mode == ONLINE && WiFi.status() == WL_CONNECTED)
    snprintf(where, sizeof where, "%s", WiFi.localIP().toString().c_str());
  else
    snprintf(where, sizeof where, "%s", mode == OFF ? "WiFi off" : mode == SETUP ? "setup: 192.168.4.1"
                                        : mode == JOINING ? "joining WiFi" : "WiFi lost");
  showMsg(host, where, "fw " FW_VERSION, millis());
}

void netBegin() {
  Preferences p;
  p.begin("car", true);
  String saved = p.getString("name", "");
  p.end();
  if (nameOk(saved.c_str())) {
    strcpy(host, saved.c_str());
  } else {
    uint64_t mac = ESP.getEfuseMac();
    snprintf(host, sizeof host, "emocar-%02x%02x",
             (unsigned)(mac >> 32) & 0xff, (unsigned)(mac >> 40) & 0xff);
  }
  WiFi.persistent(false);

  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", mode == SETUP ? SETUP_HTML : APP_HTML); });
  server.on("/scan", HTTP_GET, setupOnly(handleScan));
  server.on("/save", HTTP_POST, setupOnly(handleSave));
  server.on("/join", HTTP_GET, setupOnly(handleJoin));
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/cfg", HTTP_GET, sendCfg);
  server.on("/cfg", HTTP_POST, handleCfgPost);
  server.on("/telem", HTTP_GET, handleTelem);
  server.on("/wifi/forget", HTTP_POST, handleForget);
  server.on(UriBraces("/anim/{}"), HTTP_GET, handleAnim);
  server.on(UriBraces("/anim/{}"), HTTP_POST, animPost, animBody);
  server.on("/update", HTTP_POST, updatePost, updateBody);
  const char *headers[] = {"Content-Type", "Origin"};
  server.collectHeaders(headers, 2);
  server.onNotFound(handleOther);
  server.enableCORS();

  if (onAtBoot()) radioOn();
}

static void tickJoining(uint32_t now) {
  if (WiFi.status() == WL_CONNECTED) {
    WiFi.setAutoReconnect(true);
    mode = ONLINE;
  } else if (now - joinStart > WIFI_JOIN_MS) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    startSetup();
  }
}

static void tickSetup(uint32_t now) {
  dns.processNextRequest();
  if (!stationSeen && WiFi.softAPgetStationNum() > 0) {
    stationSeen = true;
    if (msgShownAt) msgShownAt = now - WIFI_IP_SHOW_MS;
  }

  if (join == J_TRYING) {
    wl_status_t s = WiFi.status();
    bool gaveUp = now - joinStart > 3000 && (s == WL_NO_SSID_AVAIL || s == WL_CONNECT_FAILED);
    if (s == WL_CONNECTED) {
      save(trySsid, tryPass);
      tryPass = "";
      join = J_OK;
      doneAt = now;
    } else if (gaveUp || now - joinStart > WIFI_JOIN_MS) {
      failWhy = s == WL_NO_SSID_AVAIL ? "notfound" : s == WL_CONNECT_FAILED ? "refused" : "timeout";
      WiFi.disconnect();
      join = J_FAIL;
      showMsg("SCAN QR", host, "join failed", now);
    }
  }

  if (join == J_OK && now - doneAt > WIFI_DONE_MS) {
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    mode = ONLINE;
  }
}

static void tickOnline(uint32_t now) {
  if (forgetAt && now - forgetAt > WIFI_FORGET_MS) {
    forgetAt = 0;
    online = stationSeen = false;
    join = J_IDLE;
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    startSetup();
    return;
  }
  bool up = WiFi.status() == WL_CONNECTED;
  if (up == online) return;
  online = up;
  if (up) showMsg("WIFI", WiFi.localIP().toString().c_str(), host, now);
}

void netTick(uint32_t now) {
  // An update was accepted: let the reply leave, tell the WiFi the car is going, then boot
  // the new firmware. millis() here, not `now`: an upload keeps handleClient() busy for
  // seconds, so the `now` of the tick that took it is long past.
  if (rebootAt && (int32_t)(millis() - rebootAt) >= UPDATE_REBOOT_MS) {
    WiFi.disconnect();
    delay(100);
    ESP.restart();
  }
  if (mode != OFF) {
    if (mode == JOINING) tickJoining(now);
    else if (mode == SETUP) tickSetup(now);
    else tickOnline(now);
    server.handleClient();
  }
  if (msgShownAt && (int32_t)(now - msgShownAt) >= WIFI_IP_SHOW_MS) {   // signed: `now` is stale after an upload
    msgShownAt = 0;
    animShow(motionGet().state);
  }
}
