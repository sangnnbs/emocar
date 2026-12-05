// The WiFi web app: the states, their settings and the GIF editor. Two pages load it:
// - The car's starter page (app_page.h) sets window.EMOCAR_APP to the folder this file
//   came from, so the app runs on the car's own origin: /status and /anim/<n> are plain
//   same-origin fetches, and this file builds the whole page and polls /status itself.
// - The github.io Page (index.html) runs page.js first. page.js owns the connect box,
//   polls /status and sends a 'car' event; window.carFetch reaches the car cross-origin.
//   This file fills #app.
// The GIF → .qgif converter is server/qgif compiled to WebAssembly (qgif.wasm), the same
// code as the PC server.
'use strict';
(() => {

const BASE = window.EMOCAR_APP || new URL('.', document.currentScript.src).href;
const PAGE = typeof window.carFetch === 'function';
const carFetch = PAGE ? window.carFetch : (path, opts) => fetch(path, { cache: 'no-store', ...opts });
const slow = () => AbortSignal.timeout(60000);   // a slot is up to ~256 KB

// Index = enum CarState in the firmware = the car's slot number. Append only.
const STATES = [
  { name: 'NORMAL', tip: 'set.tip_normal' },
  { name: 'FAST',   tip: 'set.tip_fast' },
  { name: 'DIZZY',  tip: 'set.tip_dizzy' },
  { name: 'HAPPY',  tip: 'set.tip_happy' },
];
const $ = id => document.getElementById(id);

let car = null;            // last /status
let gen = 0;               // Page: bumped when the Page switches cars; drops old answers
let wasmReady = false;
const players = [];        // one per state card
const shownKey = [];       // per slot: size + rev of what the card shows, to spot changes
const slotAnims = [];      // per slot: the decoded animation the card plays
const slotRaw = [];        // per slot: its .qgif bytes, the editor's source until a file is picked

// ---------------- loading ----------------
function loadScript(src) {
  return new Promise((ok, bad) => {
    const s = document.createElement('script');
    s.src = src;
    s.onload = ok;
    s.onerror = () => bad(new Error(src));
    document.head.appendChild(s);
  });
}

async function startWasm() {
  await loadScript(BASE + 'wasm_exec.js');
  const go = new Go();
  const url = BASE + 'qgif.wasm';
  let inst;
  try {
    inst = (await WebAssembly.instantiateStreaming(fetch(url), go.importObject)).instance;
  } catch {   // wrong MIME type on some servers: fall back to bytes
    const buf = await (await fetch(url)).arrayBuffer();
    inst = (await WebAssembly.instantiate(buf, go.importObject)).instance;
  }
  go.run(inst);
  for (let i = 0; i < 50 && typeof window.qgifConvert !== 'function'; i++)
    await new Promise(r => setTimeout(r, 20));
  if (typeof window.qgifConvert !== 'function') throw new Error('qgif.wasm did not start');
}

// ---------------- drawing ----------------
// a = qgifDecode() result: {w, h, format, delays, frames}. Pixels as the display shows them.
function paint(canvas, a, fi) {
  const { w, h, format } = a, bm = a.frames[fi];
  if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
  const ctx = canvas.getContext('2d');
  const img = ctx.createImageData(w, h), d = img.data;
  for (let y = 0, p = 0; y < h; y++) {
    for (let x = 0; x < w; x++, p += 4) {
      let r, g, b;
      if (format === 'mono1') {                       // bit set = dark, MSB = leftmost
        r = g = b = bm[y * ((w + 7) >> 3) + (x >> 3)] & (0x80 >> (x & 7)) ? 0 : 255;
      } else if (format === 'gray4') {                // high nibble = leftmost
        const v = bm[y * ((w + 1) >> 1) + (x >> 1)];
        r = g = b = ((x & 1) ? v & 15 : v >> 4) * 17;
      } else {                                        // rgb565, big-endian
        const i = (y * w + x) * 2, v = bm[i] << 8 | bm[i + 1];
        r = (v >> 11) * 255 / 31; g = (v >> 5 & 63) * 255 / 63; b = (v & 31) * 255 / 31;
      }
      d[p] = r; d[p + 1] = g; d[p + 2] = b; d[p + 3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
}

function player(canvas) {
  let anim = null, i = 0, t = null;
  const step = () => {
    paint(canvas, anim, i);
    t = setTimeout(step, Math.max(20, anim.delays[i] || 100));
    i = (i + 1) % anim.frames.length;
  };
  return {
    set(a) {
      clearTimeout(t); anim = a; i = 0;
      if (a && a.frames.length) step();
    },
  };
}

// ---------------- page ----------------
const CARDS_HTML = `
  <div class="hint" id="wasmline" data-i18n="anim.loading_converter"></div>

  <h2 data-i18n="set.states"></h2>
  <div class="states" id="states"></div>`;

function buildPage() {
  if (PAGE) {
    $('app').innerHTML = CARDS_HTML;
  } else {
    document.body.innerHTML = `
<main>
  <header><h1>emocar</h1><span id="lang"></span></header>
  <div id="carline"><span id="dot"></span><span id="cartext" data-i18n="anim.looking"></span></div>
  ${CARDS_HTML}
</main>`;
  }
  document.body.insertAdjacentHTML('beforeend', `
<div id="tune">
  <div id="tunebox">
    <div class="row"><b id="tname"></b>
      <label id="pick"><span data-i18n="anim.choose_gif"></span><input type="file" id="file" hidden></label></div>
    <div id="tinfo"></div>
    <div class="oled"><canvas id="tcv"></canvas></div>
    <div id="knobs">
      <div class="row mono gifonly"><label data-i18n="anim.threshold"></label>
        <input type="range" id="kthr" min="1" max="254" value="128"><span id="kthrv">128</span></div>
      <div class="row"><span class="mono"><label data-i18n="anim.invert"></label><input type="checkbox" id="kinv"></span>
        <span class="mono gifonly"><label class="tight">dither</label>
        <select id="kdither">
          <option value="none" data-i18n="anim.none"></option><option value="bayer">bayer</option>
          <option value="floyd">floyd</option>
        </select></span>
        <label class="tight" data-i18n="anim.scale"></label>
        <select id="kscale">
          <option value="fit" data-i18n="anim.fit"></option><option value="fit_width" data-i18n="anim.fit_width"></option>
          <option value="fit_height" data-i18n="anim.fit_height"></option><option value="stretch" data-i18n="anim.stretch"></option>
        </select></div>
      <div class="row"><label data-i18n="anim.zoom"></label>
        <input type="range" id="kzoom" min="50" max="400" step="5" value="100"><span id="kzoomv">100%</span></div>
      <div class="row"><label data-i18n="anim.pan"></label>
        <span class="axis">x</span> <input type="number" id="kpanx" value="0" step="1">
        <span class="axis">y</span> <input type="number" id="kpany" value="0" step="1">
        <button id="kreset" type="button" data-i18n="anim.reset"></button></div>
      <div class="row hint" data-i18n="anim.pan_hint"></div>
    </div>
    <div class="row">
      <button class="primary" id="apply" disabled data-i18n="anim.send"></button>
      <button id="close" data-i18n="anim.close"></button>
      <span id="msg"></span>
    </div>
  </div>
</div>`);

  buildStates();
  wireStates();
  wireTune();
}

// ---------------- car ----------------
function onStatus(st) {
  if (!car || car.w !== st.w || car.h !== st.h) {
    document.documentElement.style.setProperty('--oled-ar', `${st.w} / ${st.h}`);
    $('kpanx').min = -2 * st.w; $('kpanx').max = 2 * st.w;
    $('kpany').min = -2 * st.h; $('kpany').max = 2 * st.h;
  }
  const first = !car;
  car = st;
  carUp = true;
  liveState = String(st.state).toUpperCase();
  if (!cfg) loadCfg();                 // before the faces: it is small, they are not
  car.slots.forEach((sl, i) => {
    if (i < STATES.length && wasmReady && shownKey[i] !== slotKey(sl)) loadSlot(i);   // changed elsewhere (USB, another tab)
  });
  if (first) renderSel(); else syncStates();
  telemRun();
}

function slotKey(sl) { return `${sl.file ? sl.bytes : 0}:${sl.rev}`; }

// Starter page: every 5 s. Page: only right after a Send; page.js polls the rest.
async function poll() {
  try {
    const r = await carFetch('/status');
    if (!r.ok) throw new Error(r.status);
    onStatus(await r.json());
    if (PAGE) return;
    $('dot').classList.add('on');
    $('cartext').textContent = tr('anim.car_line',
                                  { host: location.hostname, fw: car.fw, state: car.state });
  } catch {
    if (PAGE) return;
    $('dot').classList.remove('on');
    carUp = false;
    $('cartext').textContent = tr('anim.car_not_answering');
  }
}

// Page: the cards show one car. Another address empties them; a car that stops answering
// keeps them (page.js shows it as not connected).
let shownHost = null;
function forget() {
  gen++;
  shownHost = null; car = null;
  shownKey.length = slotAnims.length = slotRaw.length = slotLoads.length = slotErr.length = 0;
  cfg = null; cfgFailed = false; cfgLoading = null;
  draft = {}; sending = false; carUp = false; liveState = '';
  players.forEach(p => p.set(null));
  $('tune').classList.remove('open');
  $('app').hidden = true;
  renderSel();
}
if (PAGE) document.addEventListener('car', e => {
  const { host, status } = e.detail;
  if (host !== shownHost) forget();
  if (!status) { carUp = false; return; }
  shownHost = host;
  $('app').hidden = false;
  onStatus(status);
});

const slotLoads = [];
function loadSlot(i) {
  if (slotLoads[i]) return slotLoads[i];
  const g = gen;
  const sl = car && car.slots[i];
  shownKey[i] = sl ? slotKey(sl) : '';
  slotLoads[i] = (async () => {
    try {
      const r = await carFetch(`/anim/${i}`, { signal: slow() });
      if (!r.ok) throw new Error(await r.text());
      const raw = new Uint8Array(await r.arrayBuffer());
      const a = qgifDecode(raw);
      if (a.error) throw new Error(a.error);
      if (g !== gen) return;
      slotRaw[i] = raw;
      slotAnims[i] = a;
      slotErr[i] = false;
      players[i].set(a);
      if (i === openSlot && dplayer) dplayer.set(a);
    } catch (e) {
      if (g !== gen) return;
      shownKey[i] = undefined;
      slotErr[i] = true;
      console.warn(`slot ${i}:`, e.message);
    } finally { if (g === gen) { slotLoads[i] = null; telemRun(); } }
  })();
  return slotLoads[i];
}

// ---------------- states + settings ----------------
// The states as a user tunes them. The car's /cfg speaks config.h names; the page shows
// only words. Per control: get(c) reads its value from the {name: value} map, set(v, c)
// returns the names it changes. adv rows are plain numbers: lo/hi are the car's own limits
// in the shown unit, scale turns the shown unit into the car's (s → ms).
const ORDER = [0, 2, 3, 1];            // shown Normal, Dizzy, Happy, Fast; the number is the slot
const TELEM_MS = 250;
const nice = i => STATES[i].name[0] + STATES[i].name.slice(1).toLowerCase();
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const word = (v, a, b, keys) => tr(keys[v <= a ? 0 : v <= b ? 1 : 2]);
const adv = (key, label, unit, step, lo, hi, scale = 1) => ({ key, label, unit, step, lo, hi, scale });
const below = (c, lowKey, lowLabel, highKey, highLabel, unit) => c[lowKey] < c[highKey] ? ''
  : tr('set.err_below', { a: tr(lowLabel), b: tr(highLabel), v: `${c[highKey]}${unit}` });

const SETTINGS = {
  DIZZY: {
    on: 'STATE_DIZZY', hint: 'set.live_dizzy', meters: ['set.m_shakes', 'set.g_spinning'],
    live: (t, c) => [
      [`${Math.max(...t.swings)} / ${c.SHAKE_SWINGS}`, Math.max(...t.swings) / c.SHAKE_SWINGS],
      [`${(t.spin / 1000).toFixed(1)} / ${c.SPIN_HOLD_MS / 1000} s`, t.spin / c.SPIN_HOLD_MS],
    ],
    groups: [
      ['set.g_shaking', [
        { id: 'hard', label: 'set.how_hard', tip: 'set.how_hard_tip', min: 250, max: 700, step: 25,
          ends: ['set.gentle', 'set.hard'],
          get: c => c.SHAKE_DPS, set: v => ({ SHAKE_DPS: v, SHAKE_REARM_DPS: Math.round(v / 2) }),
          text: v => word(v, 325, 500, ['set.gentle', 'set.medium', 'set.hard']) },
        { id: 'many', stepper: true, label: 'set.how_many', tip: 'set.how_many_tip', min: 2, max: 16, step: 1,
          get: c => c.SHAKE_SWINGS, set: v => ({ SHAKE_SWINGS: v }) },
      ]],
      ['set.g_spinning', [
        { id: 'spin', label: 'set.spin_long', tip: 'set.spin_long_tip', min: 2, max: 10, step: 1,
          get: c => c.SPIN_HOLD_MS / 1000, set: v => ({ SPIN_HOLD_MS: v * 1000 }), text: v => `${v} s` },
      ]],
      ['set.g_afterwards', [
        { id: 'after', label: 'set.stay_dizzy', tip: 'set.stay_dizzy_tip', max: 10, step: 1,
          min: c => Math.max(1, Math.ceil(c.EXIT_HOLD_MS / 1000)),   // the car wants it ≥ the step-down time
          get: c => c.DIZZY_AFTER_MS / 1000, set: v => ({ DIZZY_AFTER_MS: v * 1000 }), text: v => `${v} s` },
      ]],
    ],
    adv: [
      adv('SHAKE_REARM_DPS', 'set.adv_rearm', '°/s', 1, 0, 2000),
      adv('SHAKE_WINDOW_MS', 'set.adv_window', 's', 0.5, 0.1, 10, 1000),
      adv('SPIN_GZ_DPS', 'set.adv_spin_rate', '°/s', 10, 10, 2000),
      adv('SPIN_DIP_MS', 'set.adv_dip', 'ms', 50, 0, 5000),
    ],
    check: c => below(c, 'SHAKE_REARM_DPS', 'set.adv_rearm', 'SHAKE_DPS', 'set.how_hard', ' °/s'),
  },
  HAPPY: {
    on: 'STATE_HAPPY', hint: 'set.live_happy', meters: ['set.m_tilt'],
    live: (t, c) => [t.hand ? [tr('set.in_hand'), 1]
                            : [`${Math.round(t.roll)}° / ${c.HAND_TILT_DEG}°`, t.roll / c.HAND_TILT_DEG]],
    groups: [
      ['set.g_pickup', [
        { id: 'tilt', label: 'set.tilt', tip: 'set.tilt_tip', min: 10, max: 45, step: 1,
          ends: ['set.easy', 'set.firm'],
          get: c => c.HAND_TILT_DEG, set: v => ({ HAND_TILT_DEG: v }),
          text: v => `${word(v, 18, 32, ['set.easy', 'set.normal', 'set.firm'])} · ${v}°` },
      ]],
      ['set.g_setdown', [
        // What a user sees is the settle time plus the step-down time that follows it.
        { id: 'settle', label: 'set.settle', tip: 'set.settle_tip', max: 7, step: 0.5,
          min: c => Math.max(1.5, Math.ceil((c.EXIT_HOLD_MS + 500) / 500) / 2),
          get: c => (c.HAND_SETTLE_MS + c.EXIT_HOLD_MS) / 1000,
          set: (v, c) => ({ HAND_SETTLE_MS: v * 1000 - c.EXIT_HOLD_MS }), text: v => `${v} s` },
      ]],
    ],
    adv: [
      adv('HAND_TILT_MS', 'set.adv_tilt_window', 's', 0.5, 0.1, 10, 1000),
      adv('HAND_ROLL_MS', 'set.adv_roll_gate', 'ms', 10, 0, 2000),
      adv('HAND_QUIET_DPS', 'set.adv_quiet_below', '°/s', 0.5, 0, 100),
      adv('HAND_QUIET_MS', 'set.adv_quiet_clears', 'ms', 50, 0, 5000),
      adv('STILL_RMS', 'set.adv_still', '°/s', 0.5, 0.1, 50),
    ],
  },
  FAST: {
    on: 'STATE_FAST', hint: 'set.live_fast', meters: ['set.m_vibration'],
    live: (t, c) => {
      const full = Math.max(8, 2 * c.FAST_ENTER_RMS);
      return [[`${t.rms.toFixed(1)} / ${c.FAST_ENTER_RMS}`, t.rms / c.FAST_ENTER_RMS, t.rms / full,
               c.FAST_ENTER_RMS / full]];
    },
    groups: [
      ['set.g_driving', [
        { id: 'floor', label: 'set.floor', tip: 'set.floor_tip', min: 2, max: 8, step: 0.5,
          ends: ['set.carpet', 'set.hard_floor'],
          get: c => c.FAST_ENTER_RMS,
          set: v => ({ FAST_ENTER_RMS: v, FAST_EXIT_RMS: Math.round(v * 6) / 10 }),
          text: v => word(v, 3, 5, ['set.carpet', 'set.normal', 'set.hard_floor']) },
      ]],
    ],
    adv: [
      adv('FAST_EXIT_RMS', 'set.adv_fast_exit', '°/s', 0.1, 0, 500),
      adv('FAST_HOLD_MS', 'set.adv_fast_hold', 'ms', 50, 0, 10000),
    ],
    check: c => below(c, 'FAST_EXIT_RMS', 'set.adv_fast_exit', 'FAST_ENTER_RMS', 'set.floor', ''),
  },
};
const WHOLE = /_MS$|_SWINGS$/;         // the car refuses a fraction in these

const wideMq = matchMedia('(min-width: 860px)');
let wide = wideMq.matches;             // list + detail; else one card per state
let openSlot = null;                        // the slot whose settings are open; wide always has one
let dplayer = null;                    // wide: the detail's big preview
let cfg = null;                        // GET /cfg: {cur, def}, config.h name → number
let cfgFailed = false, cfgLoading = null;
let draft = {};                        // changed, not applied: config.h name → number
let advBad = {};                       // Advanced boxes holding no number
const advOpen = {};
let note = null;                       // {text, cls} under the open settings, until the next change
let sending = false;
let carUp = false;                     // the last request to the car was answered
let liveState = '';                    // the state the car shows, from /status or /telem
const slotErr = [];

const setOf = i => (i === null ? null : SETTINGS[STATES[i].name] || null);
const canSet = () => !!car && car.api >= 2;
const view = () => ({ ...cfg.cur, ...draft });
const lim = (x, c) => (typeof x === 'function' ? x(c) : x);
const advLabel = (s, open) => `${open ? '▾' : '▸'} ${tr('set.advanced')} (${s.adv.length})`;
const ctlsOf = s => s.groups.flatMap(g => g[1]);
// Every name one state's controls can change: what Defaults resets and Apply sends.
function keysOf(s) {
  const out = new Set(s.adv.map(a => a.key));
  for (const ctl of ctlsOf(s)) for (const k in ctl.set(ctl.get(cfg.def), cfg.def)) out.add(k);
  return [...out];
}
function prune() { for (const k in draft) if (!cfg || draft[k] === cfg.cur[k]) delete draft[k]; }

const info = key => `<button class="info" type="button" data-tip="${esc(tr(key))}" aria-label="${esc(tr(key))}">i</button>`;
const swHTML = i => (setOf(i)
  ? `<button class="sw" type="button" data-act="sw" data-i="${i}" hidden
       aria-label="${esc(tr('set.on_off', { name: nice(i) }))}"><span class="knob"></span></button>` : '');

function ctlHTML(ctl) {
  const head = `<span class="t-label">${tr(ctl.label)}</span>${info(ctl.tip)}`;
  if (ctl.stepper) return `
    <div class="ctl"><div class="ctlhead">${head}
      <div class="step">
        <button class="btn" type="button" data-act="dec" data-ctl="${ctl.id}" aria-label="${esc(tr('set.fewer'))}">−</button>
        <output class="t-value" id="v-${ctl.id}"></output>
        <button class="btn" type="button" data-act="inc" data-ctl="${ctl.id}" aria-label="${esc(tr('set.more'))}">+</button>
      </div></div></div>`;
  return `
    <div class="ctl"><div class="ctlhead">${head}<span class="t-value" id="v-${ctl.id}"></span></div>
      <input type="range" id="c-${ctl.id}" data-ctl="${ctl.id}" aria-label="${esc(tr(ctl.label))}">
      ${ctl.ends ? `<div class="ends t-meta"><span>${tr(ctl.ends[0])}</span><span>${tr(ctl.ends[1])}</span></div>` : ''}
    </div>`;
}

function panelHTML(i) {
  const s = setOf(i);
  const plain = key => `<div class="t-meta">${tr(key)}</div>`;
  if (!s) return plain('set.no_settings');
  if (!car) return '';
  if (!canSet()) return plain('set.need_update');
  if (!cfg) return plain(cfgFailed ? 'set.load_failed' : 'set.loading');
  const name = STATES[i].name;
  return `
    <div class="pbody">
      <div class="col-live"><div class="live idle" id="livebox">
        <div class="livehead t-meta"><span class="ldot"></span>${tr(s.hint)}</div>
        ${s.meters.map((m, j) => `
          <div class="mrow"><span>${tr(m)}</span><b id="mv${j}">–</b></div>
          <div class="track"><div class="fill" id="mf${j}"></div><div class="mark" id="mk${j}" hidden></div></div>`).join('')}
      </div></div>
      <div class="col-set">${s.groups.map(([title, ctls]) => `
        <div class="group"><h4 class="t-group">${tr(title)}</h4>${ctls.map(ctlHTML).join('')}</div>`).join('')}
      </div>
    </div>
    <div class="group">
      <button class="btn link" type="button" data-act="adv" aria-expanded="${!!advOpen[name]}">${advLabel(s, advOpen[name])}</button>
      <div class="advgrid" ${advOpen[name] ? '' : 'hidden'}>${s.adv.map(a => `
        <div class="advrow"><label class="t-label" for="a-${a.key}">${tr(a.label)}</label>
          <input id="a-${a.key}" data-adv="${a.key}" type="number" step="${a.step}">
          <span class="unit t-meta">${a.unit}</span></div>`).join('')}
      </div>
    </div>
    <div class="foot">
      <span class="st" id="pst"></span>
      <button class="btn" type="button" data-act="def">${tr('set.defaults')}</button>
      <button class="btn primary" type="button" data-act="apply" id="papply" disabled>${tr('set.apply')}</button>
    </div>`;
}

// The frame: built again only when the layout flips between wide and narrow.
function buildStates() {
  players.forEach(p => p && p.set(null));
  if (wide && openSlot === null) openSlot = 2;
  const gifBtn = i => `<button class="btn" type="button" data-act="gif" data-i="${i}">${tr('set.change_gif')}</button>`;
  $('states').className = wide ? 'states wide' : 'states';
  $('states').innerHTML = wide ? `
    <div class="list">${ORDER.map(i => `
      <button class="pick" type="button" data-act="pick" data-i="${i}" id="pick${i}">
        <span class="oled"><canvas id="cv${i}"></canvas></span>
        <span class="meta"><span class="t-card">${nice(i)}</span><span class="tag" id="tag${i}"></span></span>
      </button>`).join('')}
    </div>
    <div class="detail" id="detail"></div>` : ORDER.map(i => `
    <div class="card">
      <div class="head">
        <div class="oled"><canvas id="cv${i}"></canvas></div>
        <div class="titlebox">
          <div class="name"><h3 class="t-card">${nice(i)}</h3>${info(STATES[i].tip)}</div>
          <span class="tag" id="tag${i}"></span>
        </div>
        ${swHTML(i)}
      </div>
      <div class="btns">${gifBtn(i)}${setOf(i)
        ? `<button class="btn setbtn" type="button" data-act="set" data-i="${i}" id="set${i}" hidden></button>` : ''}
      </div>
      <div class="panel" id="panel${i}" hidden></div>
    </div>`).join('');
  STATES.forEach((_, i) => { players[i] = player($('cv' + i)); players[i].set(slotAnims[i] || null); });
  renderSel();
}

// The open state's settings, drawn from scratch: another state picked, or /cfg just arrived.
function renderSel() {
  advBad = {}; note = null;
  if (dplayer) dplayer.set(null);
  dplayer = null;
  if (wide) {
    const i = openSlot;
    $('detail').innerHTML = `
      <div class="dhead">
        <div class="oled"><canvas id="dcv"></canvas></div>
        <div class="dname">
          <div class="name"><h3 class="t-detail">${nice(i)}</h3>${info(STATES[i].tip)}</div>
          <div><button class="btn" type="button" data-act="gif" data-i="${i}">${tr('set.change_gif')}</button></div>
        </div>
        ${setOf(i) ? `<div class="swwrap"><span class="t-meta" id="onword"></span>${swHTML(i)}</div>` : ''}
      </div>
      <div class="panel">${panelHTML(i)}</div>`;
    dplayer = player($('dcv'));
    dplayer.set(slotAnims[i] || null);
  } else {
    STATES.forEach((_, i) => {
      const open = i === openSlot, btn = $('set' + i);
      $('panel' + i).hidden = !open;
      $('panel' + i).innerHTML = open ? panelHTML(i) : '';
      if (!btn) return;
      btn.textContent = `${tr('set.settings')} ${open ? '▴' : '▾'}`;
      btn.setAttribute('aria-expanded', open);
    });
  }
  syncStates(); syncPanel(); telemRun();
}

// What the list shows per state: showing now / on / off, and the switches.
function syncStates() {
  const isOn = i => !!cfg && !!cfg.cur[setOf(i).on];
  STATES.forEach((s, i) => {
    const tag = $('tag' + i), pick = $('pick' + i), setBtn = $('set' + i);
    const showing = liveState === s.name;
    tag.textContent = slotErr[i] ? tr('anim.failed') : showing ? `● ${tr('set.showing')}`
                    : !setOf(i) ? tr('set.always_on') : cfg ? tr(isOn(i) ? 'set.on' : 'set.off') : '';
    tag.className = 'tag' + (slotErr[i] ? ' bad' : showing ? ' now' : '');
    if (pick) { pick.classList.toggle('sel', i === openSlot); pick.setAttribute('aria-pressed', i === openSlot); }
    if (setBtn) setBtn.hidden = !canSet();
  });
  for (const b of $('states').querySelectorAll('.sw')) {
    const on = isOn(+b.dataset.i);
    b.hidden = !cfg; b.disabled = sending;
    b.classList.toggle('on', on); b.setAttribute('aria-pressed', on);
  }
  if ($('onword')) $('onword').textContent = cfg ? tr(isOn(openSlot) ? 'set.on' : 'set.off') : '';
}

function problem(s, c) {
  for (const a of s.adv) {
    const label = tr(a.label), v = c[a.key] / a.scale;
    if (advBad[a.key]) return tr('set.err_number', { label });
    if (v < a.lo || v > a.hi) return tr('set.err_range', { label, lo: a.lo, hi: a.hi });
  }
  return s.check ? s.check(c) : '';
}

// Controls, Advanced boxes and the footer, from the car's values plus the draft.
function syncPanel() {
  const s = setOf(openSlot);
  if (!s || !cfg || !$('pst')) return;
  const c = view();
  for (const ctl of ctlsOf(s)) {
    const v = ctl.get(c), el = $('c-' + ctl.id);
    if (el) { el.min = lim(ctl.min, c); el.max = ctl.max; el.step = ctl.step; el.value = v; }
    $('v-' + ctl.id).textContent = ctl.text ? ctl.text(v) : v;
  }
  for (const a of s.adv) {
    const el = $('a-' + a.key);
    if (el !== document.activeElement) el.value = +(c[a.key] / a.scale).toFixed(3);
    el.classList.toggle('bad', !!advBad[a.key]);
  }
  const why = problem(s, c), dirty = keysOf(s).some(k => k in draft);
  $('pst').textContent = why || (dirty ? tr('set.not_applied') : note ? note.text : '');
  $('pst').className = 'st ' + (why || dirty ? 'warn' : note ? note.cls : '');
  $('papply').disabled = !!why || !dirty || sending;
}

function change(patch) {
  for (const [k, v] of Object.entries(patch)) draft[k] = +(+v).toFixed(3);
  prune();
  note = null;
  syncPanel();
}

// → '' on success, else the key of what to tell the user. The car's own words name
// config.h settings, so they go to the console only.
async function postCfg(vals) {
  const g = gen;
  try {
    const r = await carFetch('/cfg', {
      method: 'POST', headers: { 'Content-Type': 'text/plain' },
      body: Object.entries(vals).map(([k, v]) => `${k}=${v}`).join(' '),
    });
    if (!r.ok) { console.warn('cfg refused:', await r.text()); return 'set.refused'; }
    const j = await r.json();
    if (g === gen) { cfg = j; prune(); }
    return '';
  } catch { return 'set.failed'; }
}

async function send(vals, ok) {
  const g = gen;
  sending = true;
  syncStates(); syncPanel();
  const err = await postCfg(vals);
  if (g !== gen) return;
  sending = false;
  note = err ? { text: tr(err), cls: 'bad' } : ok ? { text: tr(ok), cls: 'ok' } : null;
  syncStates(); syncPanel();
}

function loadCfg() {
  if (!canSet() || cfgLoading) return;
  const g = gen;
  cfgLoading = (async () => {
    try {
      const r = await carFetch('/cfg');
      if (!r.ok) throw new Error(r.status);
      const j = await r.json();
      if (g !== gen) return;
      const first = !cfg;
      cfg = j; cfgFailed = false;
      prune();
      if (first) renderSel(); else { syncStates(); syncPanel(); }
    } catch {
      if (g !== gen || cfg) return;
      cfgFailed = true;
      renderSel();
    } finally { if (g === gen) cfgLoading = null; }
  })();
}

// The live meters: /telem a few times a second, only while someone can see them. A car
// that stops answering ends the loop; the next good /status starts it again. The car answers
// one request at a time, so the meters also wait while a face is being fetched.
let telemLoop = false;
const telemWanted = () => carUp && !!cfg && !!setOf(openSlot) && !document.hidden &&
                          !$('tune').classList.contains('open') && !!$('livebox') &&
                          !slotLoads.some(Boolean);
async function telemRun() {
  if (telemLoop) return;
  telemLoop = true;
  while (telemWanted()) {
    const g = gen;
    try {
      const r = await carFetch('/telem', { signal: AbortSignal.timeout(2000) });
      if (!r.ok) throw new Error(r.status);
      const t = await r.json();
      if (g === gen) showLive(t);
    } catch { if (g === gen) carUp = false; break; }
    await new Promise(ok => setTimeout(ok, TELEM_MS));
  }
  telemLoop = false;
  if ($('livebox') && !telemWanted()) $('livebox').classList.add('idle');
}

function showLive(t) {
  const s = setOf(openSlot);
  if (liveState !== t.state) { liveState = t.state; syncStates(); }
  if (!s || !cfg || !$('livebox')) return;
  $('livebox').classList.remove('idle');
  s.live(t, cfg.cur).forEach(([text, met, frac = met, mark], j) => {
    $('mv' + j).textContent = text;
    $('mf' + j).style.width = `${Math.min(1, Math.max(0, frac)) * 100}%`;
    $('mf' + j).classList.toggle('met', met >= 1);
    $('mk' + j).hidden = mark === undefined;
    if (mark !== undefined) $('mk' + j).style.left = `${mark * 100}%`;
  });
}

function wireStates() {
  const acts = {
    gif: i => openTune(i),
    pick: i => { if (i !== openSlot) { openSlot = i; renderSel(); loadCfg(); } },
    set: i => { openSlot = openSlot === i ? null : i; renderSel(); loadCfg(); },
    sw: i => { if (cfg && !sending) send({ [setOf(i).on]: cfg.cur[setOf(i).on] ? 0 : 1 }); },
    adv: (_, b) => {
      const n = STATES[openSlot].name, open = advOpen[n] = !advOpen[n];
      b.textContent = advLabel(setOf(openSlot), open);
      b.setAttribute('aria-expanded', open);
      b.nextElementSibling.hidden = !open;
    },
    def: () => { advBad = {}; change(Object.fromEntries(keysOf(setOf(openSlot)).map(k => [k, cfg.def[k]]))); },
    apply: () => {
      const keys = keysOf(setOf(openSlot)).filter(k => k in draft);
      if (keys.length && !sending) send(Object.fromEntries(keys.map(k => [k, draft[k]])), 'set.saved');
    },
    dec: (_, b) => stepCtl(b.dataset.ctl, -1),
    inc: (_, b) => stepCtl(b.dataset.ctl, 1),
  };
  const ctlOf = id => ctlsOf(setOf(openSlot)).find(c => c.id === id);
  const stepCtl = (id, dir) => {
    const ctl = ctlOf(id), c = view();
    const v = Math.min(ctl.max, Math.max(lim(ctl.min, c), ctl.get(c) + dir * ctl.step));
    change(ctl.set(v, c));
  };
  $('states').onclick = e => {
    const b = e.target.closest('[data-act]');
    if (b) acts[b.dataset.act](+b.dataset.i, b);
  };
  $('states').oninput = e => {
    const el = e.target;
    if (el.dataset.ctl) change(ctlOf(el.dataset.ctl).set(+el.value, view()));
    if (!el.dataset.adv) return;
    const a = setOf(openSlot).adv.find(x => x.key === el.dataset.adv);
    const v = el.value.trim() === '' ? NaN : +el.value;
    advBad[a.key] = !isFinite(v);
    if (advBad[a.key]) { note = null; syncPanel(); return; }
    change({ [a.key]: WHOLE.test(a.key) ? Math.round(v * a.scale) : v * a.scale });
  };
  wideMq.onchange = () => { wide = wideMq.matches; buildStates(); };
  document.addEventListener('visibilitychange', telemRun);

  // ⓘ: a tap or the pointer opens the explanation, anything else closes it.
  document.body.insertAdjacentHTML('beforeend', '<div id="tip" hidden></div>');
  let tipOn = null;
  const tip = el => {
    tipOn = el;
    $('tip').hidden = !el;
    if (!el) return;
    $('tip').textContent = el.dataset.tip;
    const r = el.getBoundingClientRect();
    const left = Math.max(8, Math.min(r.left, document.documentElement.clientWidth - $('tip').offsetWidth - 8));
    $('tip').style.left = `${left + scrollX}px`;
    $('tip').style.top = `${r.bottom + 6 + scrollY}px`;
  };
  document.addEventListener('click', e => {
    const el = e.target.closest('.info[data-tip]');
    tip(el);
  });
  document.addEventListener('pointerover', e => {
    if (e.pointerType !== 'mouse') return;
    const el = e.target.closest('.info[data-tip]');
    if (el) tip(el); else if (tipOn) tip(null);
  });
}

// ---------------- editor ----------------
let sel = 0;               // state being edited
// The editor's source: the state's face as the car has it (.qgif), or a picked GIF/.qgif.
// Never stored anywhere; gone with the page.
let src = null;
let srcName = '';
let srcIsFace = false;     // the source is the face the car had when the editor opened
let srcIsGif = false;      // threshold + dither only mean something for a GIF
let dirty = false;         // Send only once something changed
let out = null;            // the .qgif the preview shows = what Send sends
let panX = 0, panY = 0;
let tplayer = null;

function setMsg(text, cls) { $('msg').textContent = text; $('msg').className = cls || ''; }

function showKnobs() {
  $('knobs').style.display = src ? '' : 'none';
  for (const el of document.querySelectorAll('#knobs .mono'))
    el.style.display = car.format === 'mono1' ? '' : 'none';
  if (!srcIsGif) for (const el of document.querySelectorAll('#knobs .gifonly')) el.style.display = 'none';
}

function resetKnobs() {
  $('kthr').value = 128; $('kthrv').textContent = '128';
  $('kinv').checked = false; $('kdither').value = 'none'; $('kscale').value = 'fit';
  $('kzoom').value = 100; $('kzoomv').textContent = '100%';
  panX = panY = 0; $('kpanx').value = 0; $('kpany').value = 0;
}

function setSource(bytes, name, isGif) {
  src = bytes; srcName = name; srcIsGif = isGif; srcIsFace = false;
  resetKnobs();
  showKnobs();
}

// Every open starts from what this state plays now; a file picked for another state is dropped.
function openTune(i) {
  if (!car) return;
  sel = i;
  $('tname').textContent = nice(i);
  setMsg('');
  out = null; dirty = false; $('apply').disabled = true;
  setSource(slotRaw[i] || null, tr('anim.now_on_car'), false);
  srcIsFace = true;
  tplayer.set(slotAnims[i] || null);
  $('tinfo').textContent = slotAnims[i]
    ? tr('anim.name_frames_kb',
         { name: srcName, frames: slotAnims[i].frames.length, kb: (slotRaw[i].length / 1024).toFixed(1) })
    : '';
  $('tune').classList.add('open');
}

function convertNow() {
  if (!src || !wasmReady || !car) return;
  const t0 = performance.now();
  const r = qgifConvert(src, {
    w: car.w, h: car.h, format: car.format,
    threshold: +$('kthr').value, invert: $('kinv').checked,
    scale: $('kscale').value, dither: $('kdither').value,
    zoom: +$('kzoom').value, panX, panY,
  });
  if (r.error) { out = null; $('apply').disabled = true; setMsg(r.error, 'bad'); return; }
  out = r.qgif;
  const a = qgifDecode(out);
  tplayer.set(a);
  $('tinfo').textContent = tr('anim.name_frames_kb',
    { name: srcName, frames: r.frames, kb: (out.length / 1024).toFixed(1) });
  $('apply').disabled = !dirty;
  console.log(`qgif convert ${Math.round(performance.now() - t0)} ms`);
}

let debounce = null;
function knobChanged() {
  dirty = true;
  $('kthrv').textContent = $('kthr').value;
  $('kzoomv').textContent = $('kzoom').value + '%';
  clearTimeout(debounce);
  debounce = setTimeout(convertNow, 150);
}

// Pan has one setter shared by dragging, typing and reset. Panel pixels, + = right/down.
const clampPan = (v, d) => Math.min(2 * d, Math.max(-2 * d, Math.round(v) || 0));
function setPan(x, y, typed) {
  panX = clampPan(x, car.w);
  panY = clampPan(y, car.h);
  if (!typed) { $('kpanx').value = panX; $('kpany').value = panY; }
  knobChanged();
}
function resetView() { $('kzoom').value = 100; setPan(0, 0); }

function wireTune() {
  tplayer = player($('tcv'));
  $('kthr').oninput = knobChanged; $('kinv').onchange = knobChanged;
  $('kscale').onchange = knobChanged; $('kdither').onchange = knobChanged;
  $('kzoom').oninput = knobChanged;
  $('kpanx').oninput = $('kpany').oninput = () => setPan(+$('kpanx').value, +$('kpany').value, true);
  $('kpanx').onchange = $('kpany').onchange = () => { $('kpanx').value = panX; $('kpany').value = panY; };
  $('kreset').onclick = resetView;

  const cv = $('tcv');
  let drag = null;
  cv.ondblclick = resetView;
  cv.onwheel = e => {
    if (!src) return;
    e.preventDefault();
    $('kzoom').value = Math.min(400, Math.max(50, +$('kzoom').value + (e.deltaY < 0 ? 10 : -10)));
    knobChanged();
  };
  cv.onpointerdown = e => {
    if (!src) return;
    e.preventDefault();
    try { cv.setPointerCapture(e.pointerId); } catch {}
    drag = { x: e.clientX, y: e.clientY, px: panX, py: panY };
  };
  cv.onpointermove = e => {
    if (!drag) return;
    setPan(drag.px + (e.clientX - drag.x) * car.w / cv.clientWidth,
           drag.py + (e.clientY - drag.y) * car.h / cv.clientHeight);
  };
  cv.onpointerup = cv.onpointercancel = () => { drag = null; };

  $('file').onchange = async () => {
    const f = $('file').files[0];
    $('file').value = '';
    if (!f) return;
    if (!wasmReady) { setMsg(tr('anim.loading_converter'), 'bad'); return; }
    const bytes = new Uint8Array(await f.arrayBuffer());
    const isGif = String.fromCharCode(...bytes.subarray(0, 4)) === 'GIF8';
    setMsg('');
    // A .qgif (v2, or the legacy headerless v1) is laid out again like the car's face.
    if (!isGif && qgifDecode(bytes).error) {
      setMsg(tr('anim.not_gif', { name: f.name }), 'bad');
      return;
    }
    setSource(bytes, f.name, isGif);
    dirty = true;
    convertNow();
  };

  const close = () => { $('tune').classList.remove('open'); telemRun(); };
  $('close').onclick = close;
  $('tune').onclick = e => { if (e.target === $('tune')) close(); };

  $('apply').onclick = async () => {
    if (!out) return;
    $('apply').disabled = true;
    setMsg(tr('anim.sending'));
    try {
      const r = await carFetch(`/anim/${sel}`, {
        method: 'POST', headers: { 'Content-Type': 'application/octet-stream' }, body: out,
        signal: slow(),
      });
      if (!r.ok) throw new Error(await r.text());
      const j = await r.json();
      setMsg(tr('anim.sent',
                { frames: j.frames, kb: (j.bytes / 1024).toFixed(1) }), 'ok');
      dirty = false;
      if (srcIsFace) {
        srcName = tr('anim.face_before');
        $('tinfo').textContent = tr('anim.name_frames_kb',
          { name: srcName, frames: j.frames, kb: (j.bytes / 1024).toFixed(1) });
      }
      await poll();
      loadSlot(sel);       // firmware without rev
    } catch (e) {
      setMsg(e.message || tr('anim.failed'), 'bad');
      $('apply').disabled = false;
    }
  };
}

// ---------------- boot ----------------
(async () => {
  // The Page already has app.css + i18n.js, and i18n.js fills in the text on
  // DOMContentLoaded, which comes after this deferred script has built the cards.
  if (!PAGE) {
    const css = document.createElement('link');
    css.rel = 'stylesheet'; css.href = BASE + 'app.css';
    document.head.appendChild(css);
    try { await loadScript(BASE + 'i18n.js'); } catch { window.tr = (s, v) => s.replace(/\{(\w+)\}/g, (m, k) => (v && k in v ? v[k] : m)); window.i18nApply = () => {}; }
  }
  buildPage();
  if (!PAGE) {
    i18nApply();
    await poll();
    setInterval(poll, 5000);
  }
  try {
    await startWasm();
    wasmReady = true;
    $('wasmline').textContent = '';
    for (let i = 0; car && i < car.slots.length && i < STATES.length; i++) await loadSlot(i);
  } catch (e) {
    $('wasmline').textContent = tr('anim.converter_failed', { err: e.message });
  }
})();

})();
