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

function parseHost(text) {
  text = text.trim();
  if (!text) return '';
  try {
    const u = new URL(/^[a-z]+:\/\//i.test(text) ? text : 'http://' + text);
    return u.protocol === 'http:' && /^[a-z0-9.-]+$/i.test(u.hostname) ? u.host : null;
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
  $('dot').className = kind === 'on' ? 'on' : kind === 'connecting' ? 'wait' : '';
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
  if (g !== gen) return;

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
  if (!h) { show('none'); return; }
  show('connecting', { host: h });
  check(clicked);
}

$('addr').placeholder = tr('page.address_hint');
$('connect').onsubmit = e => {
  e.preventDefault();
  const h = parseHost($('addr').value);
  if (h === null) {
    gen++; clearTimeout(timer);
    show('bad', { text: $('addr').value.trim() });
    return;
  }
  connect(h, true);
};
// The car answers, then opens its setup hotspot: it is gone from this network.
$('forget').onclick = async () => {
  if (!confirm(tr('page.forget_ask'))) return;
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

addEventListener('hashchange', () => { const h = parseHost(fromHash()); if (h) connect(h, false); });

connect(parseHost(fromHash()) || saved(), false);

})();
