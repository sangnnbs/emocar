// The Page at https://sangnnbs.github.io/emocar/: finds the car on the WiFi and keeps the
// link to it. The car's address comes from #car=<ip> (the setup page's Done link), then
// the one remembered from the last visit, then what the user types: an IP or
// emocar-xxxx.local.
//
// The Page is https and the car is plain http on the local network. Chrome allows that
// only for a fetch marked targetAddressSpace: 'local', after a one-time Local Network
// Access prompt, and shows the prompt only for a request started by a click. So a first
// visit waits for Connect; later visits connect on load. The car answers with CORS
// headers (E1). See DESIGN.md "The Page — WiFi link".
//
// For the parts that use the car (cards, /configs, /dashboard): carFetch(path, opts), and
// a 'car' event on document after every /status, detail = the status or null.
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
};

let host = '';        // the car's address: IP or name, maybe with :port
let car = null;       // last /status
let gen = 0;          // bumped on every connect, so an older request's answer is dropped
let timer = null;

function carFetch(path, opts = {}) {
  return fetch(`http://${host}${path}`, {
    cache: 'no-store', targetAddressSpace: 'local',
    signal: AbortSignal.timeout(TIMEOUT_MS), ...opts,
  });
}
window.carFetch = carFetch;

// "192.168.1.22", "http://emocar-5674.local/", "10.0.0.5:8080" → the host part; null if not one.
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

// Chrome's Local Network Access permission: 'granted', 'prompt', 'denied', or '' when the
// browser can't say. Its name changed across Chrome versions, so ask under both.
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

// The fetch of /status failed after `ms`. Why, as far as a browser can tell: no permission
// yet, permission blocked, nothing at that address, or something that isn't an emocar.
// The browser hides the reason, but not the time: nothing there fails slowly (no ARP
// answer ≈ 3 s, or our timeout), while a refused connection, a redirect to https (routers)
// or a reply without CORS fails at once. An address that has been the car is never
// "not an emocar": the car is off or rebooting, so keep trying.
const QUICK_MS = 1500;
async function whyNot(clicked, ms) {
  const p = await lnaState();
  if (p === 'denied') return 'blocked';
  if (p === 'prompt' && !clicked) return 'press';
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
  if (st) {
    save(host);
    if (fromHash()) history.replaceState(null, '', location.pathname + location.search);
    show('on', { host, fw: st.fw, state: st.state });
  } else {
    show(kind, { host });
  }
  document.dispatchEvent(new CustomEvent('car', { detail: car }));
  // Keep trying while it may come back; a wrong address or a missing permission waits
  // for the user.
  if (kind === 'on' || kind === 'off') timer = setTimeout(() => check(false), POLL_MS);
}

function connect(h, clicked) {
  gen++;
  clearTimeout(timer);
  host = h;
  car = null;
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
addEventListener('hashchange', () => { const h = parseHost(fromHash()); if (h) connect(h, false); });

connect(parseHost(fromHash()) || saved(), false);

})();
