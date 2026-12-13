// The Page's WiFi link to the car. See DESIGN.md "The Page — WiFi link".
'use strict';
(() => {

const POLL_MS = 3000;
const TIMEOUT_MS = 4000;
const SAVED = 'emocar.car';
const $ = id => document.getElementById(id);

const MSG = {
  none:       'page.no_address',
  connecting: 'page.connecting',
  on:         'page.connected',
  off:        'page.not_answering',
  notcar:     'page.not_emocar',
  press:      'page.press_connect',
  blocked:    'page.lna_blocked',
  bad:        'page.bad_address',
  forgot:     'page.forgot',
  updating:   'page.updating',
};

let host = '';
let car = null;
let gen = 0;          // drops answers from before the last connect
let timer = null;
let wasOn = false;    // this address answered since the last connect
let busy = 0;         // the app's requests in flight: the poll waits for them

function carFetch(path, opts = {}) {
  return fetch(`http://${host}${path}`, {
    cache: 'no-store', targetAddressSpace: 'local',
    signal: AbortSignal.timeout(TIMEOUT_MS), ...opts,
  });
}
// The app's door to the car. A GIF upload can take longer than a /status poll is
// allowed, and the car answers one request at a time, so the poll waits for these.
window.carFetch = (path, opts) => {
  busy++;
  return carFetch(path, opts).finally(() => busy--);
};

// An IP, a host name, or a car's name alone: "emocar-5674" means emocar-5674.local.
function parseHost(text) {
  text = text.trim();
  if (!text) return '';
  try {
    const u = new URL(/^[a-z]+:\/\//i.test(text) ? text : 'http://' + text);
    if (u.protocol !== 'http:' || !/^[a-z0-9.-]+$/i.test(u.hostname)) return null;
    if (!u.hostname.includes('.') && u.hostname !== 'localhost') u.hostname += '.local';
    return u.host;
  } catch { return null; }
}

function saved() { try { return localStorage.getItem(SAVED) || ''; } catch { return ''; } }
function save(h) { try { localStorage.setItem(SAVED, h); } catch {} }

function fromHash() { return new URLSearchParams(location.hash.slice(1)).get('car') || ''; }

// The permission's name changed across Chrome versions.
async function lnaState() {
  for (const name of ['local-network', 'local-network-access']) {
    try { return (await navigator.permissions.query({ name })).state; } catch {}
  }
  return '';
}

function show(kind, vars) {
  $('dot').className = kind === 'on' ? 'on' : kind === 'connecting' || kind === 'updating' ? 'wait' : '';
  $('cartext').textContent = tr(MSG[kind], vars);
}

// The browser hides why a fetch failed, but not how fast: nothing there fails in ~3 s,
// something that isn't an emocar (refused, redirect, no CORS) at once.
const QUICK_MS = 1500;
async function whyNot(clicked, ms) {
  const p = await lnaState();
  if (p === 'denied') return 'blocked';
  if (p === 'prompt' && !clicked && !wasOn) return 'press';
  return ms < QUICK_MS && host !== saved() ? 'notcar' : 'off';
}

async function check(clicked) {
  const g = gen;
  let st = null, kind;
  const t0 = performance.now();
  try {
    const r = await carFetch('/status');
    if (r.ok) {
      const j = await r.json();
      if (j && j.fw !== undefined && j.api !== undefined) st = j;
    }
    kind = st ? 'on' : 'notcar';
  } catch {
    kind = await whyNot(clicked, performance.now() - t0);
  }
  if (g !== gen || updating) return;   // an update ends with its own check()

  car = st;
  $('forget').hidden = !(st && st.api >= 3);
  if (st) {
    wasOn = true;
    save(host);
    if (fromHash()) history.replaceState(null, '', location.pathname + location.search);
    show('on', { host, fw: st.fw, state: st.state });
  } else {
    show(kind, { host });
  }
  document.dispatchEvent(new CustomEvent('car', { detail: { host, status: car } }));
  if (kind === 'on' || kind === 'off') later();
}

function later() { timer = setTimeout(() => (busy ? later() : check(false)), POLL_MS); }

function connect(h, clicked) {
  gen++;
  clearTimeout(timer);
  host = h;
  car = null;
  wasOn = false;
  $('forget').hidden = true;
  $('addr').value = h;
  fwNote('');
  syncFw();
  if (!h) { show('none'); return; }
  show('connecting', { host: h });
  check(clicked);
}

$('addr').placeholder = tr('page.address_hint');
$('connect').onsubmit = e => {
  e.preventDefault();
  if (updating) return;           // the car in the middle of an update stays the Page's car
  const h = parseHost($('addr').value);
  if (h === null) {
    gen++; clearTimeout(timer);
    show('bad', { text: $('addr').value.trim() });
    return;
  }
  connect(h, true);
};
$('forget').onclick = async () => {
  if (updating || !confirm(tr('page.forget_ask'))) return;
  const g = gen;
  try {
    const r = await carFetch('/wifi/forget', { method: 'POST' });
    if (!r.ok) throw 0;
  } catch { return; }
  if (g !== gen) return;
  connect('', false);
  show('forgot');
  document.dispatchEvent(new CustomEvent('car', { detail: { host: '', status: null } }));
};

// ---------------- firmware ----------------
// PLANS.md "Firmware updates": pages.yml copies every release's firmware to this site as
// fw/<tag>/emocar.bin; the Page fetches the chosen one and posts it to the car.
const FW_API = 5;                 // the car's /update came with this API version
const FW_FLOOR = [0, 4, 0];       // the first WiFi release; the same floor as pages.yml's FW_FLOOR
const RELEASES = 'https://api.github.com/repos/sangnnbs/emocar/releases?per_page=100';
const FW_FILE = /_firmware_esp32c3_app\.bin$/;
const UPLOAD_MS = 120000;         // 10–15 s on a home WiFi
const BACK_MS = 60000;            // the car answers again 4–5 s after its reply
const LIST_RETRY_MS = 60000;      // the list is 1 of 60 requests an hour GitHub gives an address

let fwList = null;                // what a car can take, newest first; null = not loaded
let fwAsked = 0, fwFailed = false;
let fwShown = '';                 // what the dropdown was built for
let updating = false;
let fwNoteOn = false;             // a result is on show: keeps the section up while the car is away

const sleep = ms => new Promise(r => setTimeout(r, ms));

// 'v0.4.0-rc1' → {n: [0, 4, 0], pre: 'rc1'}; anything else ('dev') → null.
function ver(tag) {
  const m = /^v(\d+)\.(\d+)\.(\d+)(?:-(.+))?$/.exec(tag || '');
  return m && { n: [+m[1], +m[2], +m[3]], pre: m[4] || '' };
}
function cmpN(a, b) { for (let i = 0; i < 3; i++) if (a[i] !== b[i]) return a[i] - b[i]; return 0; }
// < 0: a is the older one. A pre-release is older than its release.
function cmpVer(a, b) {
  return cmpN(a.n, b.n) || (a.pre === b.pre ? 0 : !a.pre ? 1 : !b.pre ? -1
    : a.pre.localeCompare(b.pre, 'en', { numeric: true }));
}

function fwNote(key, vars, cls) {
  fwNoteOn = !!key;
  $('fwmsg').className = cls || '';
  $('fwmsg').textContent = key ? tr(key, vars) : '';
}

async function loadFw() {
  fwAsked = Date.now();
  try {
    const r = await fetch(RELEASES);
    if (!r.ok) throw new Error(r.status);
    fwList = (await r.json())
      .filter(x => !x.draft && x.assets.some(a => FW_FILE.test(a.name)))
      .map(x => ({ tag: x.tag_name, v: ver(x.tag_name), pre: x.prerelease }))
      .filter(x => x.v && cmpN(x.v.n, FW_FLOOR) >= 0)
      .sort((a, b) => cmpVer(b.v, a.v));
    if (fwFailed) fwNote('');
    fwFailed = false;
  } catch (e) {
    console.warn('firmware list:', e);
    fwFailed = true;
  }
  syncFw();
}

function syncFw() {
  const can = !!car && car.api >= FW_API;
  if (can && !fwList && Date.now() - fwAsked > LIST_RETRY_MS) loadFw();
  const some = !!fwList && fwList.length > 0;
  $('fw').hidden = !(some ? can || updating || fwNoteOn : can && fwFailed);
  if (!some) {
    $('fwsel').hidden = $('fwgo').hidden = true;
    if (fwFailed) fwNote('page.fw_no_list', null, 'bad');
    return;
  }
  $('fwsel').hidden = $('fwgo').hidden = false;
  if (car && car.fw + '|' + fwList.length !== fwShown) {
    fwShown = car.fw + '|' + fwList.length;
    const cur = ver(car.fw), latest = fwList.find(x => !x.pre), keep = $('fwsel').value;
    $('fwsel').textContent = '';
    for (const x of fwList) {
      const marks = [x.tag === car.fw && 'page.fw_installed', x === latest && 'page.fw_latest',
                     x.pre && 'page.fw_prerelease'].filter(Boolean).map(k => tr(k));
      $('fwsel').add(new Option([x.tag, ...marks].join(' · '), x.tag));
    }
    // Keep a choice already made; else offer the latest release when it is newer than the car's.
    const has = t => fwList.some(x => x.tag === t);
    $('fwsel').value = has(keep) ? keep
      : latest && (!cur || cmpVer(latest.v, cur) > 0) ? latest.tag
      : has(car.fw) ? car.fw : fwList[0].tag;
  }
  $('fwsel').disabled = updating || !can;
  $('fwgo').disabled = updating || !can || $('fwsel').value === car.fw;
}

// After its reply the car runs on for a second, then restarts. An answer from before the
// restart has been up longer than the time since the reply; one from after it has not.
async function carBack(replied) {
  await sleep(3000);
  while (performance.now() - replied < BACK_MS) {
    try {
      const r = await carFetch('/status');
      const j = r.ok && await r.json();
      if (j && j.fw !== undefined && j.uptime * 1000 <= performance.now() - replied) return j;
    } catch {}
    await sleep(1000);
  }
  return null;
}

async function update() {
  const tag = $('fwsel').value, from = car.fw;
  const to = ver(tag), cur = ver(from);
  if (to && cur && cmpVer(to, cur) < 0 && !confirm(tr('page.fw_older_ask', { to: tag, from }))) return;
  const g = gen;
  updating = true;
  busy++;                         // holds the /status poll
  show('updating', { host });
  // The app stops asking the car for meters: it answers one request at a time.
  document.dispatchEvent(new CustomEvent('car', { detail: { host, status: null } }));
  syncFw();
  let end = ['page.fw_done', { v: tag }, 'ok'];
  try {
    fwNote('page.fw_downloading', { v: tag });
    const f = await fetch(`fw/${encodeURIComponent(tag)}/emocar.bin`, { cache: 'no-store' });
    if (!f.ok) throw 'page.fw_not_here';
    const bin = await f.arrayBuffer();
    if (g !== gen) return;
    fwNote('page.fw_sending', { v: tag });
    let r;
    try {
      r = await carFetch('/update', {
        method: 'POST', headers: { 'Content-Type': 'application/octet-stream' }, body: bin,
        signal: AbortSignal.timeout(UPLOAD_MS),
      });
    } catch { throw 'page.fw_not_sent'; }
    // The car's own words name files and slots: they go to the console only.
    if (!r.ok) { console.warn('update refused:', r.status, await r.text()); throw 'page.fw_refused'; }
    fwNote('page.fw_restarting');
    const st = await carBack(performance.now());
    if (!st) throw 'page.fw_no_answer';
    if (st.fw !== tag) end = ['page.fw_back', { v: st.fw }, 'bad'];
  } catch (e) {
    end = [typeof e === 'string' ? e : 'page.fw_not_sent', { v: tag }, 'bad'];
    if (typeof e !== 'string') console.warn('update:', e);
  } finally {
    busy--;
    updating = false;
    if (g === gen) {
      fwNote(...end);
      clearTimeout(timer);
      check(false);
    }
    syncFw();
  }
}

$('fwgo').onclick = update;
$('fwsel').onchange = () => { fwNote(''); syncFw(); };
document.addEventListener('car', syncFw);

addEventListener('hashchange', () => { const h = parseHost(fromHash()); if (h && !updating) connect(h, false); });

connect(parseHost(fromHash()) || saved(), false);

})();
