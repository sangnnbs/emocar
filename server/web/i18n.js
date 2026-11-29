// UI language: English or Vietnamese.
//
// The text lives in i18n/eng.json and i18n/vie.json: one flat {"key": "text"} map per
// language, with the same keys in both. Whoever serves this file (the Go server, or
// `make web` for the WiFi app) puts `const I18N = {en: <eng.json>, vi: <vie.json>};` in
// front of it, so the strings are there before any page script runs.
//
// tr('anim.on_car') returns the chosen language's text, else the English, else the key
// itself, so a missing entry shows up on the page. {name} placeholders are filled from
// the 2nd argument. Static page text: an element with data-i18n="key" gets that text,
// data-i18n-title="key" its tooltip. State names (NORMAL, FAST…), config.h keys, units
// and messages coming from the server or the car stay as they are.
//
// Choice: localStorage 'emocar.lang', else the browser language. The EN | VI switch fills
// the page's #lang element and reloads the page.
'use strict';

const LANG = (() => {
  try { const s = localStorage.getItem('emocar.lang'); if (s === 'en' || s === 'vi') return s; } catch {}
  return /^vi\b/i.test(navigator.language || '') ? 'vi' : 'en';
})();
document.documentElement.lang = LANG;

function tr(key, vars) {
  let out = I18N[LANG][key] ?? I18N.en[key] ?? key;
  if (vars) out = out.replace(/\{(\w+)\}/g, (m, k) => (k in vars ? vars[k] : m));
  return out;
}

// The server pages load this in <head>, so it runs on DOMContentLoaded. The WiFi web app
// loads it after the page is up and calls i18nApply() itself once its DOM is built.
if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', () => i18nApply());

function i18nApply() {
  for (const el of document.querySelectorAll('[data-i18n]')) el.textContent = tr(el.dataset.i18n);
  for (const el of document.querySelectorAll('[data-i18n-title]')) el.title = tr(el.dataset.i18nTitle);

  const box = document.getElementById('lang');
  if (!box) return;
  const css = document.createElement('style');
  css.textContent = `
    #lang { display: inline-flex; border: 1px solid var(--edge); border-radius: 6px; overflow: hidden; }
    #lang button { background: none; border: 0; border-radius: 0; margin: 0; padding: 2px 9px;
                   font: 600 12px/1.6 system-ui, sans-serif; color: var(--dim); cursor: pointer; }
    #lang button.on { background: var(--accent); color: #06131f; cursor: default; }`;
  document.head.appendChild(css);
  box.innerHTML = '<button data-l="en" title="English">EN</button><button data-l="vi" title="Tiếng Việt">VI</button>';
  for (const b of box.querySelectorAll('button')) {
    b.classList.toggle('on', b.dataset.l === LANG);
    b.onclick = () => {
      if (b.dataset.l === LANG) return;
      try { localStorage.setItem('emocar.lang', b.dataset.l); } catch {}
      location.reload();
    };
  }
}
