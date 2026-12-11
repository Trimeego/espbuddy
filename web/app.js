// The ESP Buddy app (docs/app/design.md): Home, Characters, Play and Settings, served by the device at /.
// Faces are drawn with face.js, the same code the Character Lab and the device's tests use.
// device.js, loaded before this, gives listNetworks, joined, upload, updated and btoaUtf8.
import {loadVocabulary, NEUTRAL, ST, clone, drawFace, drawCaption, targetsFor, applyMotion, applyGesture, TAU, clamp} from './face.js';

const APP = 'ESP Buddy app';  // sent as `caller`, so the app's own faces can be told from a program's
const $ = (s, el = document) => el.querySelector(s), $$ = (s, el = document) => [...el.querySelectorAll(s)];
const esc = s => String(s ?? '').replace(/[&<>"']/g, c => `&#${c.charCodeAt()};`);
const cap = s => s ? s[0].toUpperCase() + s.slice(1).replaceAll('_', ' ') : '';
const store = {get: k => { try { return localStorage[k]; } catch (e) { return undefined; } }, set: (k, v) => { try { localStorage[k] = v; } catch (e) { /* private browsing */ } }};

/* ---------------- talking to the device ---------------- */
const S = {catalog: null, chars: {}, settings: null, info: null, wifi: null, state: null, weather: null, sky: null, skyAt: 0, games: null, gamesAt: 0, last: null, lost: false};
// Calls the device and throws an Error with a message for people. `extra` adds headers.
// `secret` keeps the request out of the "as curl" box, as for passwords.
async function api(path, body, method = body ? 'POST' : 'GET', extra = {}, secret = false) {
  const shown = !secret && method !== 'GET';
  if (shown) S.last = {path, body, method};
  let r;
  try {
    r = await fetch('/api/' + path, {method, signal: AbortSignal.timeout(8000), body: body && JSON.stringify(body),
      headers: {...(body && {'Content-Type': 'application/json'}), ...extra}});
  } catch (e) { throw new Error("Can't reach the device."); }
  const reply = r.status === 204 ? null : await r.json().catch(() => null);
  if (!r.ok) throw Object.assign(new Error(reply?.error?.message ?? 'The device said no.'), {status: r.status, field: reply?.error?.field});
  if (shown) paintRequests();
  return reply;
}
const guarded = (path, body, method) => { const pw = $('#pw')?.value ?? ''; return api(path, body, method, pw ? {Authorization: 'Bearer ' + btoaUtf8(pw)} : {}, true); };
const curl = ({path, body, method}) => `curl ${method === 'POST' && body ? '' : `-X ${method} `}${body ? `--json '${JSON.stringify(body).replaceAll("'", "'\\''")}' ` : ''}http://${S.settings?.name ?? 'espbuddy'}.local/api/${path}`;
const paintRequests = () => { for (const p of $$('details.req pre')) if (S.last) p.textContent = curl(S.last); };

async function loadCharacters() {
  const all = await api('characters?full=1');
  S.chars = Object.fromEntries(all.characters.map(c => [c.id, c]));
  loadVocabulary(S.catalog, S.chars);
}
async function connect() {
  const [info, settings, wifi, catalog] = await Promise.all([api('info'), api('settings'), api('wifi'), api('catalog')]);
  Object.assign(S, {info, settings, wifi, catalog});
  S.update = await api('update').catch(() => null);
  await loadCharacters();
  await refresh(true);
}
// The sky (firmware with the sky setting): passes and the moon. Its times count from when it was asked.
async function loadSky() {
  if (!('sky' in (S.settings ?? {}))) return;
  try { S.sky = await api('sky'); S.skyAt = Date.now(); } catch (e) { /* kept as it was */ }
}
// Game day (firmware with games_teams): the teams followed, their next games, and the games on now.
async function loadGames() {
  if (!('games_teams' in (S.settings ?? {}))) return;
  try { S.games = await api('games'); S.gamesAt = Date.now(); } catch (e) { /* kept as it was */ }
}
async function refresh(weatherToo) {
  try {
    const [state, weather] = await Promise.all([api('state'), weatherToo || !S.weather ? api('weather') : S.weather]);
    if (weatherToo) await Promise.all([loadSky(), loadGames()]);
    const before = S.state && who();
    Object.assign(S, {state, weather, lost: false});
    if (!S.chars[state.character]) try { S.chars[state.character] = await api('characters/' + state.character); } catch (e) { /* deleted while showing */ }
    const after = who();
    // Follow keeps its hold on the display, and shows the page again if the hold lapsed while the page was hidden.
    if (following && designing() && followSent) {
      if (state.held_by == null) { followText = ''; followNow(); }
      else if (Date.now() - followSent > 5000) { followSent = Date.now(); api('express', {caller: APP, hold_ms: HOLD}).catch(() => {}); }
    }
    if (before?.kind === 'you' && after.kind === 'program') toast(`${after.name} took the display.`);
    if (before && (before.character !== after.character || before.kind !== after.kind) && !document.activeElement?.matches('input,textarea,select')) render();
  } catch (e) { S.lost = true; }
  paintStatus();
}

/* ---------------- who is using the display ---------------- */
const ago = ms => ms < 5000 ? 'just now' : ms < 90e3 ? `${Math.round(ms / 1000)} seconds ago` : ms < 5400e3 ? `${Math.round(ms / 60e3)} minutes ago` : `${Math.round(ms / 3600e3)} hours ago`;
const WEATHER_WORD = {storm: 'the storm', snow: 'the snow', rain: 'the rain', fog: 'the fog', wind: 'the wind', sunny: 'the sunshine', cloudy: 'the clouds', night: 'the night', hot: 'the heat', cold: 'the cold'};
// `source` and `eyes_closed` come from newer firmware. Without them it is worked out as lib/director does it:
// the display is free while the face is neutral with no words under it. `caller` stays after a timed face ends.
function who() {
  const s = S.state, c = S.chars[s.character], name = c?.name ?? s.character, base = {character: s.character, face: name};
  const source = s.source ?? (s.demo ? 'show' : s.weather?.reacting ? 'weather' : s.state === 'neutral' && !s.caption ? 'idle' : 'message');
  if (S.lost) return {...base, kind: 'lost', title: "Can't reach " + S.settings.name, detail: 'Is it plugged in, and are you on the same Wi-Fi?'};
  if (s.focus) {
    const f = s.focus, left = Math.max(1, Math.ceil((f.seconds_left ?? 0) / 60));
    if (f.phase === 'picking') return {...base, kind: 'focus', title: 'Someone is choosing a focus time', detail: 'On the display. Programs wait until they choose or close it.'};
    if (f.phase === 'focusing') return {...base, kind: 'focus', title: `Focus time · ${left} min left`, detail: 'Programs can\'t change the face until it ends. Tap the X on the display, or Stop here, to end it early.', act: ['rest', 'Stop focus time']};
    return {...base, kind: 'focus', title: `${name} is celebrating`, detail: f.blocks_s > 0 ? `Focus time is over. Programs wait ${f.blocks_s} more seconds.` : 'Focus time is over. A tap on the display puts the celebration away.'};
  }
  if (s.eyes_closed) return {...base, kind: 'asleep', title: `${name} has its eyes closed`, detail: 'Put to sleep from here or with a two-finger swipe down. Tap the screen, or Wake up, to open them.'};
  if (s.asleep) return {...base, kind: 'asleep', title: `${name} is asleep`, detail: s.buddy === 'night' ? `It's night in buddy mode. It wakes at ${clock(S.settings.wake_time)}, or for a minute when touched or sent a feeling.` : 'Pick a feeling to wake it.'};
  if (source === 'happening' && s.happening?.id?.startsWith('game:')) {
    const h = s.happening, pretend = h.id === 'game:rehearsal' ? ' A rehearsal: a recorded game, fast.' : '';
    const hidden = S.games?.games?.some(g => 'game:' + g.id === h.id && g.hidden);
    const title = {before: 'A game is about to start', during: 'A game is on', after: 'The game is over'}[h.phase] ?? 'Game day';
    return {...base, kind: 'happening', pill: 'Game day', title, detail: `${s.caption}.${pretend} Programs' faces come back when it ends.${pretend ? ' A tap on the display stops it.' : ''}`,
      ...(pretend ? {act: ['stoprehearsal', 'Stop the rehearsal']} : hidden && {act: ['reveal', 'Show me the score']})};
  }
  if (source === 'happening') {
    const h = s.happening, pass = h?.id?.startsWith('sky:'), station = h?.id === 'sky:iss' || h?.id === 'sky:rehearsal';
    const pretend = h?.id?.startsWith('sky:rehearsal') ? ` A rehearsal: a pretend ${station ? 'pass' : 'sky event'}.` : '';
    const title = station ? {before: 'The space station is coming', during: 'The space station is passing over', after: 'The space station has passed'}[h.phase] : null;
    return {...base, kind: 'happening', pill: h?.caller || s.caller || 'Happening', title: title ?? s.caption ?? `${s.caller} is on the display`,
      detail: (station ? `${s.caption}.${pretend}` : pass ? `Something in the sky worth seeing.${pretend}` : `${s.caller ?? 'Something'} is on the display for a moment.`) + ' Programs\' faces come back when it ends.' + (pretend ? ' A tap on the display stops it.' : ''),
      ...(pretend && {act: ['stoprehearsal', 'Stop the rehearsal']})};
  }
  if (source === 'show') return {...base, kind: 'show', title: 'A show is playing', detail: 'The demo reel is on the display.', act: ['stopshow', 'Stop the show']};
  if (source === 'weather') return {...base, kind: 'weather', title: `${name} is watching ${WEATHER_WORD[s.weather.conditions[0]] ?? 'the weather'}`, detail: `Nobody is using the display, so it reacts to the weather${s.weather.conditions[1] ? ` and ${WEATHER_WORD[s.weather.conditions[1]]}` : ''}.`};
  const day = {morning: 'Buddy mode: fresh from waking up.', afternoon: 'Buddy mode: a lazy afternoon.', evening: 'Buddy mode: getting sleepy before bed.', day: 'Buddy mode: keeping itself busy.'}[s.buddy];
  if (source === 'idle') return {...base, kind: 'rest', title: s.playing ? `${name} is playing` : `${name} is resting`, detail: (s.caller && s.caller !== APP ? `Nobody is using the display. ${s.caller} was last, ${ago(s.last_message_ms)}.` : 'Nobody is using the display.') + (day ? ' ' + day : '')};
  const showing = `${s.state === 'neutral' ? 'words' : s.requested_state}${s.caption ? `, “${s.caption}”` : ''}`;
  if (s.caller === APP) return {...base, kind: 'you', title: s.state === 'neutral' ? `${name} is showing your words` : `${name} feels ${s.state}`, detail: `Chosen in this app · ${ago(s.last_message_ms)}${s.held_by === APP && s.waiting != null ? ` · ${s.waiting || 'A program'} is waiting for follow to end` : ''}`, act: ['rest', 'Let it rest']};
  if (s.caller) return {...base, kind: 'program', name: s.caller, title: `${s.caller} is using the display`, detail: `Showing ${showing} · ${ago(s.last_message_ms)}`};
  return {...base, kind: 'program', name: 'A program', title: 'A program is using the display', detail: `Showing ${showing} · ${ago(s.last_message_ms)}. It did not give its name.`};
}
function paintStatus() {
  if (!S.state) return;
  const w = who();
  $('#buddyname').textContent = S.settings.name;
  document.title = S.settings.name;
  $('#dot').classList.toggle('off', !!S.lost);
  const box = $('#status');
  if (box) {
    const html = `<span class="pill ${w.kind === 'program' ? 'warn' : ''}">${(w.pill ? esc(w.pill) : {program: 'In use by a program', you: 'Your choice', focus: 'Focus time', weather: 'Weather', show: 'Show', asleep: 'Asleep', rest: 'Free', lost: 'Not connected'}[w.kind])}</span>
      <h1>${esc(w.title)}</h1><p class="mute">${esc(w.detail)}</p>${w.kind === 'lost' ? '' : `<div class="row">${w.act ? `<button data-do="${w.act[0]}">${w.act[1]}</button>` : ''}${w.kind === 'asleep' ? '<button data-do="wake">Wake up</button>' : '<button data-do="sleepnow">Put to sleep</button>'}</div>`}`;
    if (box.dataset.was !== html) { box.innerHTML = html; box.dataset.was = html; }  // keeps focus, and screen readers quiet
    $('#bz')?.classList.toggle('dim', w.kind === 'asleep');
    const hint = $('#busy');
    if (hint) { hint.hidden = w.kind !== 'program'; hint.textContent = `${w.name} is using the display. Your choice shows straight away, and ${w.name} takes over again with its next message.`; }
  }
  const strip = $('#now');
  const line = `<b>${esc(w.title)}</b><small>${esc(w.kind === 'program' ? w.detail : S.settings.name + '.local')}</small>`;
  if (!strip.hidden && $('span', strip) && $('span', strip).innerHTML !== line) $('span', strip).innerHTML = line;
}

/* ---------------- faces ---------------- */
const WX = ['sun', 'moon', 'cloud', 'fog', 'wind', 'rain', 'snow', 'lightning', 'readout'];
const hasSky = R => !!R && WX.some(p => R.parts[p] && R.parts[p] !== 'none');
const SKIES = {sunny: {}, cloudy: {clouds: .6}, wind: {clouds: .3, wind: .8}, rain: {clouds: .9, rain: .7, wind: .2}, storm: {clouds: 1, rain: 1, wind: .7, storm: true},
  snow: {clouds: .8, snow: .8}, fog: {clouds: .2, fog: .8}, night: {day: false}};
const skyOf = (condition, temperature) => ({day: true, sun: .42, clouds: 0, wind: 0, fog: 0, rain: 0, snow: 0, storm: false, temperature, unit: S.settings?.weather_units === 'c' ? 'C' : 'F', ...SKIES[condition]});
const preview = () => skyOf('sunny', S.settings?.weather_units === 'c' ? 22 : 72);
const dpr = Math.min(2, window.devicePixelRatio || 1);
function fit(cv) { const size = Math.round((cv.clientWidth || 120) * dpr); if (cv.width !== size) { cv.width = size; cv.height = size; } return size; }
function still(cv, R, state = 'neutral', intensity = .7, sky = null) {
  const size = fit(cv);
  if (R) drawFace(cv.getContext('2d'), size, R, targetsFor(ST[state] ? state : 'neutral', intensity, R), 1.3, {sky: hasSky(R) ? sky ?? preview() : null});
}
// Draws every <canvas data-face> once. data-part and data-value try one part on the character.
function paint() {
  for (const cv of $$('canvas[data-face]')) {
    let R = cv.dataset.face === '@draft' ? draft?.recipe : S.chars[cv.dataset.face];
    if (R && cv.dataset.part) { R = clone(R); R.parts[cv.dataset.part] = cv.dataset.value; }
    still(cv, R, cv.dataset.state, +(cv.dataset.intensity ?? .7));
  }
}
// A moving face. `get` returns {R, state, intensity, caption, sky} each frame. Stops when the canvas leaves the page.
function animate(cv, get) {
  const c = cv.getContext('2d'), gestures = [], a = {blinkNext: 2, blinkAt: -1, sacAt: 1, sx: 0, sy: 0, cx: 0, cy: 0};
  let cur = null, last = performance.now() / 1000;
  function frame(ms) {
    if (!cv.isConnected) return;
    const t = ms / 1000, dt = Math.min(.05, Math.max(0, t - last)), v = get(), R = v.R, size = fit(cv);
    last = t;
    if (R && !document.hidden) {
      const state = ST[v.state] ? v.state : 'neutral', T = targetsFor(state, v.intensity ?? .7, R), p = R.personality, ease = 1 - Math.exp(-dt * (3 + p.snappiness * 16));
      cur ??= {...NEUTRAL};
      for (const k in NEUTRAL) cur[k] += (T[k] - cur[k]) * ease;
      const P = {...cur, _glyph: T._glyph, _fx: T._fx, blink: 0, winkL: 0};
      applyMotion(P, ST[state].m, T._eff, p.energy, t);
      P.headY += Math.sin(t * .35 * TAU) * 2.5;
      if (!ST[state].noBlink && p.blinkRate > 0) {
        if (t > a.blinkNext) { a.blinkAt = t; a.blinkNext = t + (3 + Math.random() * 2.5) / p.blinkRate; }
        const b = (t - a.blinkAt) / .13;
        if (b >= 0 && b <= 1) P.blink = Math.sin(b * Math.PI);
      }
      if (p.restless > 0) {
        if (t > a.sacAt) { a.sx = (Math.random() - .5) * .3; a.sy = (Math.random() - .5) * .2; a.sacAt = t + (1.2 + Math.random() * 2.3) / (.3 + p.restless); }
        a.cx += (a.sx - a.cx) * Math.min(1, dt * 18); a.cy += (a.sy - a.cy) * Math.min(1, dt * 18);
        P.gazeX += a.cx * p.restless; P.gazeY += a.cy * p.restless;
      }
      for (let i = gestures.length - 1; i >= 0; i--) { const g = gestures[i], at = (t - g.start) / g.seconds; if (at >= 1) gestures.splice(i, 1); else if (at >= 0) applyGesture(P, g.name, at); }
      for (const [k, lo, hi] of [['gazeX', -1, 1], ['gazeY', -1, 1], ['lidTop', 0, 1], ['mouthOpen', 0, 1]]) P[k] = clamp(P[k], lo, hi);
      drawFace(c, size, R, P, t, {sky: hasSky(R) ? v.sky : null});
      drawCaption(c, size, R, v.caption);
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
  return {gesture: name => gestures.push({name, start: performance.now() / 1000, seconds: (S.catalog.gestures[name] ?? 800) / 1000})};
}
// What the display shows now, as closely as /api/state lets a page copy it.
const mirror = () => { const s = S.state; return {R: S.chars[s.character], state: s.asleep || s.eyes_closed ? 'sleeping' : s.state, intensity: s.intensity, caption: s.asleep ? '' : s.caption, sky: S.weather?.sky}; };

/* ---------------- small helpers for pages ---------------- */
const ICON = {
  home: '<path d="M4 11l8-7 8 7v8a1 1 0 0 1-1 1h-4v-6h-6v6H5a1 1 0 0 1-1-1z"/>',
  faces: '<rect x="3" y="3" width="18" height="18" rx="5"/><path d="M8.5 9v3M15.5 9v3M8.5 16c2 1.6 5 1.6 7 0"/>',
  play: '<path d="M12 3l2.4 5.6L20 9.3l-4.2 3.9 1.2 5.8-5-3-5 3 1.2-5.8L4 9.3l5.6-.7z"/>',
  settings: '<path d="M4 7h10M18 7h2M4 17h2M10 17h10"/><circle cx="16" cy="7" r="2"/><circle cx="8" cy="17" r="2"/>',
  go: '<path d="M9 6l6 6-6 6"/>', back: '<path d="M15 6l-6 6 6 6"/>', plus: '<path d="M12 5v14M5 12h14"/>',
  sun: '<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.5 1.5M17.5 17.5L19 19M5 19l1.5-1.5M17.5 6.5L19 5"/>',
  screen: '<rect x="4" y="4" width="16" height="16" rx="3"/><path d="M9 20v1M15 20v1"/>', tag: '<path d="M4 4h8l8 8-8 8-8-8z"/><circle cx="8.5" cy="8.5" r="1"/>',
  orbit: '<circle cx="12" cy="12" r="3"/><ellipse cx="12" cy="12" rx="10" ry="4.5" transform="rotate(-25 12 12)"/><circle cx="20" cy="7.5" r="1" fill="currentColor"/>',
  sound: '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="M16 9a4 4 0 0 1 0 6M18.5 6.5a8 8 0 0 1 0 11"/>',
  ball: '<circle cx="12" cy="12" r="9"/><path d="M12 3c-3 3-3 15 0 18M12 3c3 3 3 15 0 18M3.5 9h17M3.5 15h17"/>',
  lock: '<rect x="5" y="11" width="14" height="9" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/>',
  idea: '<path d="M9 18h6M10 21h4M12 3a6 6 0 0 0-3.6 10.8c.8.6 1.1 1.4 1.1 2.2h5c0-.8.3-1.6 1.1-2.2A6 6 0 0 0 12 3z"/>',
  book: '<path d="M5 4h11a3 3 0 0 1 3 3v13H8a3 3 0 0 1-3-3zM9 4v16"/>', code: '<path d="M8 7l-5 5 5 5M16 7l5 5-5 5"/>', info: '<circle cx="12" cy="12" r="9"/><path d="M12 11v6M12 7.5v.5"/>',
};
const icon = n => `<svg viewBox="0 0 24 24" aria-hidden="true">${ICON[n]}</svg>`;
const back = (to, label) => `<a class="back" href="#/${to}">${icon('back')}${label}</a>`;
const request = id => `<details class="req" id="${id}"><summary>${icon('code')} Show the request</summary><pre>Do something first. The request this app sent appears here, ready to paste into a program.</pre></details>`;
const face = (id, more = '') => `<canvas data-face="${esc(id)}" ${more}></canvas>`;
const option = (value, label, selected) => `<option value="${esc(value)}"${String(value) === String(selected) ? ' selected' : ''}>${esc(label)}</option>`;
let toastTimer;
function toast(text) { const t = $('#toast'); t.textContent = text; t.classList.add('show'); clearTimeout(toastTimer); toastTimer = setTimeout(() => t.classList.remove('show'), 3600); }
function sheet(html) { const d = $('#sheet'); d.innerHTML = `<div class="in">${html}</div>`; if (!d.open) d.showModal(); paint(); }
$('#sheet').addEventListener('click', e => { if (e.target.id === 'sheet') e.target.close(); });
// Runs a request, says what happened, and refreshes what is on the display. `run` may return words to say instead of
// `done`; anything else it returns, such as the device's reply, isn't for people.
async function act(run, done) {
  try { const said = await run(); const words = typeof said === 'string' ? said : done; if (words) toast(words); await refresh(true); }
  catch (e) { toast(e.field ? `${cap(e.field)}: ${e.message}` : e.message); }
}
const express = (message, done) => act(() => api('express', {...message, ...(message.state && {caller: APP})}), done);

// A place's name as typed, and with Saint and St. swapped (Sainte and Ste. too), for the place search.
const spellings = name => {
  const swaps = [[/^saint(e?)\s+/i, (m, e) => `St${e}. `], [/^st(e?)\.?\s+/i, (m, e) => `Saint${e} `]];
  return [name, ...swaps.filter(([re]) => re.test(name)).map(([re, to]) => name.replace(re, to))];
};

/* ---------------- updates (src/self_update.cpp) ---------------- */
const sentence = t => t && !/[.!?]$/.test(t) ? t + '.' : t;
const minutesAgo = s => s < 0 ? 'not yet' : s < 90 ? 'just now' : s < 5400 ? `${Math.round(s / 60)} minutes ago` : s < 172800 ? `${Math.round(s / 3600)} hours ago` : `${Math.round(s / 86400)} days ago`;
function updateLine(u) {
  if (u.state === 'downloading' || u.state === 'installing') return `<b>Installing version ${esc(u.latest?.version ?? '')}… ${u.progress}%</b>`;
  if (u.available) return `<b>Version ${esc(u.latest.version)} is ready.</b> ${esc(sentence(u.latest.notes))} ${u.automatic ? 'It installs tonight, while nobody is using the display.' : ''}`;
  if (u.state === 'error' && u.error) return `Checked ${minutesAgo(u.checked_s)}: ${esc(u.error)}.`;
  return u.checked_s < 0 ? 'Checks for updates about once a day.' : `Up to date. Checked ${minutesAgo(u.checked_s)}.`;
}
// Follows an install: progress, the restart, and back. Then reloads, as after a manual update.
async function followInstall() {
  const before = S.update?.running;
  for (let gone = false, tries = 0; tries < 120; tries++) {
    await new Promise(done => setTimeout(done, 2000));
    try {
      const u = await api('update');
      if (gone || u.running !== before) return location.reload();  // it can restart between two looks
      S.update = u;
      if (u.state === 'error') { toast(u.error); return render(); }
      toast(`Installing… ${u.progress}%`);
    } catch (e) { if (!gone) toast('Restarting into the new version…'); gone = true; }
  }
}

/* ---------------- Home ---------------- */
const FEELINGS = ['happy', 'excited', 'love', 'curious', 'thinking', 'surprised', 'smug', 'sleepy', 'sad', 'angry'];
const TRICKS = ['wink', 'nod', 'shake', 'bounce', 'eyeroll', 'sigh'];
const ui = {intensity: .7, hold: 60000, all: false, tab: 'face', try: 'neutral', sky: 'sunny', focus: 25};
const charName = id => S.chars[id]?.name ?? id;
const sorted = builtIn => Object.values(S.chars).filter(c => !!c.built_in === builtIn);
const pages = {};
// After an update, a line about it once; with automatic updates off, an offer to install, until dismissed.
function homeUpdate() {
  const u = S.update;
  if (!u) return '';
  const done = u.last_update?.version;
  if (done && done === u.running && store.get('updated_seen') !== done)
    return `<section class="card" style="border-color:var(--acc)"><div class="head"><h2>Updated to ${esc(done)}</h2><button class="quiet" data-do="updseen" data-v="${esc(done)}">Hide</button></div>${u.last_update.notes ? `<p>${esc(u.last_update.notes)}</p>` : ''}</section>`;
  if (u.available && !u.automatic && store.get('update_dismissed') !== u.latest.version)
    return `<section class="card"><div class="head"><h2>Version ${esc(u.latest.version)} is ready</h2><button class="quiet" data-do="upddismiss" data-v="${esc(u.latest.version)}">Not now</button></div>${u.latest.notes ? `<p>${esc(u.latest.notes)}</p>` : ''}
    <div class="row"><button class="primary" data-do="updinstall">Install</button></div><p class="mute small">${esc(S.settings.name)} restarts, in about a minute. Automatic updates are off, under Settings, For developers.</p></section>`;
  return '';
}
pages.home = () => {
  const s = S.state, w = S.weather, R = S.chars[s.character], set = S.settings;
  const steps = [['See what it can do', '#/ideas', !!store.get('ideas')], ['Meet the cast', '#/characters', !!store.get('met')], ['Tell it where you live, for the weather', '#/settings/weather', !!set.weather_place], ['Make a character of your own', '#/characters/new', sorted(false).length > 0]];
  const welcome = store.get('welcome') !== 'hidden' && !steps.every(x => x[2]);
  return `<div class="home">
  <section class="hero" aria-label="On the display now">
   <div class="bezel" id="bz"><canvas id="live" aria-label="A copy of the face on the display"></canvas></div>
   <div class="status" id="status" aria-live="polite"></div>
   <p class="mute small" style="text-align:center">A copy drawn here. The display itself is the real thing.</p>
  </section>
  <div class="stack">
   ${welcome ? `<section class="card" style="border-color:var(--acc)"><div class="head"><h2>Hello! This is ${esc(set.name)}.</h2><button class="quiet" data-do="welcome">Hide</button></div>
    <p>It shows a face, and anything on your Wi-Fi can change how it feels. Things to try:</p>
    <ul class="checks">${steps.map(([label, to, done]) => `<li class="${done ? 'done' : ''}"><i>${done ? '✓' : ''}</i><a href="${to}">${label}</a></li>`).join('')}</ul></section>` : ''}
   ${homeUpdate()}
   <section class="card"><h2>Show a feeling</h2>
    <p class="note warn" id="busy" hidden></p>
    <div class="row">${(ui.all ? Object.keys(S.catalog.states) : FEELINGS).map(k => `<button class="chip ${s.caller === APP && s.state === k ? 'on' : ''}" data-do="feel" data-v="${k}">${cap(k)}</button>`).join('')}
     <button class="chip quiet" data-do="all">${ui.all ? 'Fewer' : `All ${Object.keys(S.catalog.states).length}`}</button></div>
    <label>How much<input type="range" min="0.2" max="1" step="0.05" value="${ui.intensity}" data-ui="intensity"></label><div class="ends"><span>A little</span><span>A lot</span></div>
    <label>For how long<select data-ui="hold">${option(10000, '10 seconds', ui.hold)}${option(60000, 'A minute', ui.hold)}${option(0, 'Until something else happens', ui.hold)}</select></label>
    <h3>Do a trick</h3>
    <div class="row">${TRICKS.map(g => `<button class="chip" data-do="trick" data-v="${g}">${cap(g)}</button>`).join('')}</div>
    <h3>Say something</h3>
    <form class="row" data-form="say"><input type="text" name="caption" maxlength="64" placeholder="A few words under the face" aria-label="Words to show under the face" style="flex:1 1 180px" autocomplete="off"><button>Show</button></form>
    ${request('homereq')}
   </section>
   <section class="card"><div class="head"><h2>Who is on the display</h2><a href="#/characters">All characters</a></div>
    <div class="scroll">${[...sorted(false), ...sorted(true)].map(c => `<button class="tile ${c.id === s.character ? 'on' : ''}" data-do="wear" data-v="${esc(c.id)}" aria-pressed="${c.id === s.character}">${face(c.id)}<b>${esc(c.name)}</b></button>`).join('')}</div>
    <p class="mute small">Tap one to put it on the display. It keeps the feeling that is showing.</p>
   </section>
   <section class="card"><div class="head"><h2>Weather</h2><a href="#/settings/weather">${set.weather_place ? 'Change' : 'Set up'}</a></div>
    ${w.known ? `<p><b>${esc(w.summary || cap(w.conditions[0]))}</b> <span class="mute">· ${esc(w.manual_ms > 0 ? 'trying it out' : w.place)}</span></p>
      <p class="mute small">${hasSky(R) ? (w.reacting ? `${esc(R.name)} shows this sky and reacts to it.` : `${esc(R.name)} shows this sky.`) : `${esc(R?.name ?? s.character)} has no sky. Try ${sorted(true).filter(hasSky).map(c => `<a href="#/characters/${esc(c.id)}">${esc(c.name)}</a>`).join(' or ')}.`}</p>`
     : `<p class="mute">${set.weather_place ? esc(w.error || 'Waiting for the first reading.') : 'Some characters can show the sky outside and react to it. Tell it where you live to turn it on.'}</p>`}
   </section>
   ${set.games_teams?.length ? `<section class="card"><div class="head"><h2>Game day</h2><a href="#/settings/games">Teams</a></div>
    ${(S.games?.games ?? []).map(g => `<p><b>${esc(liveLine(g))}</b>${g.hidden ? ' <button class="quiet" data-do="reveal">Show me</button>' : ''}</p>`).join('')}
    ${(S.games?.teams ?? []).filter(t => !(S.games?.games ?? []).some(g => g.team === t.team)).map(t => `<p class="mute">${esc(teamName(t))} · ${esc(nextLine(t))}</p>`).join('')}</section>` : ''}
   ${set.sky ? `<section class="card"><div class="head"><h2>Space station</h2><a href="#/settings/sky">Sky</a></div>
    ${S.sky?.passes?.length ? `<p><b>${esc(skyLine(S.sky.passes[0]))}</b></p><p class="mute small">${esc(set.name)} counts down from 5 minutes before and looks where it is.</p>`
      : `<p class="mute">${esc(S.sky?.problem || 'No passes worth going out for in the next two days.')}</p>`}</section>` : ''}
  </div></div>`;
};

/* ---------------- Characters ---------------- */
pages.characters = () => {
  store.set('met', 1);
  const s = S.state, tile = c => `<a class="tile ${c.id === s.character ? 'on' : ''}" href="#/characters/${esc(c.id)}">${face(c.id)}<b>${esc(c.name)}</b>
    <small>${[c.id === s.character && 'On the display', c.id === S.settings.default_character && 'Shown at startup', hasSky(c) && 'Shows the sky'].filter(Boolean).join(' · ') || esc(c.blurb)}</small></a>`;
  return `<div class="stack"><div class="tight"><h1>Characters</h1><p class="mute">Pick who is on the display, or make your own. Every character can show every feeling.</p></div>
   <h2>Yours</h2>
   <div class="grid"><a class="tile new" href="#/characters/new">${icon('plus')}<b>Make a new one</b><small>Start from any character</small></a>${sorted(false).map(tile).join('')}</div>
   <h2>Built in</h2><div class="grid">${sorted(true).map(tile).join('')}</div>
   <p class="mute small">Want every dial? The <a href="/lab">Character Lab</a> has placement, sky styles, weather reactions, import and export.</p></div>`;
};
pages.character = id => {
  const c = S.chars[id];
  if (!c) return `<div class="stack">${back('characters', 'Characters')}<h1>That character is gone</h1><p class="mute">Someone may have deleted it.</p></div>`;
  const on = S.state.character === id, starts = S.settings.default_character === id;
  return `<div class="stack">${back('characters', 'Characters')}
   <div class="split"><div class="pin"><div class="bezel"><canvas id="try" aria-label="${esc(c.name)}, feeling ${ui.try}"></canvas></div></div>
   <div class="stack"><div class="tight"><h1>${esc(c.name)}</h1><p class="mute">${esc(c.blurb)}</p>
     <div class="row">${on ? '<span class="pill">On the display</span>' : ''}${starts ? '<span class="pill">Shown at startup</span>' : ''}${c.built_in ? '<span class="pill">Built in</span>' : ''}${hasSky(c) ? '<span class="pill">Shows the sky</span>' : ''}</div></div>
    <div class="row"><button class="primary" data-do="wear" data-v="${esc(id)}" ${on ? 'disabled' : ''}>${on ? 'On the display' : 'Put on the display'}</button>
     <a class="btn" href="#/characters/${esc(id)}/edit">${c.built_in ? 'Make my own from this' : 'Edit'}</a></div>
    <section class="card"><h2>Try a feeling</h2>
     <div class="row">${['neutral', ...FEELINGS].map(k => `<button class="chip ${ui.try === k ? 'on' : ''}" data-do="try" data-v="${k}">${cap(k)}</button>`).join('')}</div>
     ${followSwitch('What you look at and try here shows on the display too. Other programs wait until you turn this off or leave.')}</section>
    ${S.info.features?.sound ? soundsCard(id) : ''}
    <section class="card"><label class="switch"><span>Show at startup<small>The face ${esc(S.settings.name)} wakes up with.</small></span><input type="checkbox" data-do="startup" data-v="${esc(id)}" ${starts ? 'checked disabled' : ''}></label>
     <div class="row"><a class="btn" href="/lab#${esc(id)}">Open in the Character Lab</a>${c.built_in ? '' : `<button class="danger" data-do="askdelete" data-v="${esc(id)}">Delete</button>`}</div></section>
   </div></div></div>`;
};

/* a character's own recordings, on boards with a speaker */
const SOUNDS = ['chirp', 'boop', 'sigh', 'yawn', 'purr', 'cheer', 'groan', 'gasp', 'giggle', 'alarm'];
const SOUND_FOR = {chirp: 'Happy', boop: 'Curious', sigh: 'Sad', yawn: 'Sleepy', purr: 'Love', cheer: 'Excited', groan: 'Angry', gasp: 'Surprised', giggle: 'Smug', alarm: 'Error'};
ui.sounds = {};
function soundsCard(id) {
  const have = ui.sounds[id];
  const built = ui.builtIn?.[id] ?? [];
  if (!have) api(`characters/${id}/sounds`).then(r => { ui.sounds[id] = r.sounds; (ui.builtIn ??= {})[id] = r.built_in ?? []; render(); }).catch(() => {});
  return `<section class="card"><h2>Sounds</h2><p class="mute">Swap any sound for a recording of your own: a voice memo, a sound effect, up to 2 seconds. Silence at the ends is trimmed. Sounds you don't record keep ${esc(S.chars[id].name)}'s own voice.</p>
   ${have ? SOUNDS.map(n => `<div class="row" style="align-items:center"><span style="min-width:7.5em"><b>${cap(n)}</b><br><small class="mute">${SOUND_FOR[n]}${have.includes(n) ? ' · your recording' : built.includes(n) ? ' · built-in recording' : ''}</small></span>
    <button data-do="hearsound" data-v="${n}" data-c="${esc(id)}">Play</button>
    <label class="btn">${have.includes(n) ? 'Replace' : 'Choose a recording'}<input type="file" accept="audio/*" hidden data-change="recording" data-v="${n}" data-c="${esc(id)}"></label>
    ${have.includes(n) ? `<button class="quiet" data-do="unrecord" data-v="${n}" data-c="${esc(id)}">${built.includes(n) ? 'Back to the built-in one' : 'Use the voice'}</button>` : ''}</div>`).join('') : '<p class="mute">Loading…</p>'}</section>`;
}
// A recording, made ready for the board: mono at 16 kHz, quiet ends trimmed, at most 2 seconds, loud but not clipped.
async function toClip(file) {
  const ctx = new AudioContext(), decoded = await ctx.decodeAudioData(await file.arrayBuffer()).finally(() => ctx.close());
  const off = new OfflineAudioContext(1, Math.max(1, Math.ceil(decoded.duration * 16000)), 16000), src = off.createBufferSource();
  src.buffer = decoded; src.connect(off.destination); src.start();
  const data = (await off.startRendering()).getChannelData(0);
  let peak = 0;
  for (const v of data) peak = Math.max(peak, Math.abs(v));
  if (peak < .01) throw new Error('That recording is silent.');
  let a = 0, b = data.length;
  while (a < b && Math.abs(data[a]) < peak * .05) a++;
  while (b > a && Math.abs(data[b - 1]) < peak * .05) b--;
  a = Math.max(0, a - 160); b = Math.min(data.length, b + 1600);  // a breath before, the tail after
  const n = Math.min(b - a, 32000), fade = 320, out = new Int16Array(n), gain = 26000 / peak;
  for (let i = 0; i < n; i++) out[i] = Math.round(data[a + i] * gain * Math.min(1, (n - i) / fade, (i + 1) / 32));
  return out;
}
const SOUND_DO = {
  hearsound: (n, el) => act(() => api('sound', {sound: n, character: el.dataset.c})),
  recording: (v, el) => { const file = el.files?.[0], id = el.dataset.c, n = el.dataset.v; if (!file) return;
    act(async () => {
      const clip = await toClip(file).catch(e => { throw new Error(e.message.includes('silent') ? e.message : "That file isn't audio this browser can read."); });
      const r = await fetch(`/api/characters/${id}/sounds/${n}`, {method: 'PUT', body: clip.buffer, headers: {'Content-Type': 'application/octet-stream'}, signal: AbortSignal.timeout(20000)});
      if (!r.ok) throw new Error((await r.json().catch(() => null))?.error?.message ?? 'The device said no.');
      ui.sounds[id] = [...new Set([...(ui.sounds[id] ?? []), n])]; render();
      await api('sound', {sound: n, character: id});
      return `${cap(n)} recorded, ${(clip.length / 16000).toFixed(1)} s. Playing it now.`;
    }); },
  unrecord: (n, el) => act(async () => { const id = el.dataset.c; await api(`characters/${id}/sounds/${n}`, undefined, 'DELETE'); ui.sounds[id] = ui.sounds[id].filter(x => x !== n); render(); }, 'Removed your recording.'),
};

/* the simple editor */
let draft = null;
const LOOKS = {eye: 'Eyes', pupil: 'Pupils', brow: 'Eyebrows', mouth: 'Mouth', cheeks: 'Cheeks'};
const COLOURS = {bg: 'Background', eye: 'Eyes', pupil: 'Pupils', iris: 'Iris', feature: 'Brows and mouth', beak: 'Beak', blush: 'Blush', plate: 'Plate'};
const THEMES = {Night: ['#0b0d10', '#3ee6c4', '#3ee6c4'], Paper: ['#fff3e3', '#2b2622', '#2b2622'], Candy: ['#ffd8e2', '#ffffff', '#b0305c'], Mint: ['#d9f2b4', '#ffffff', '#17320f'], Sunset: ['#2a1633', '#ffb347', '#ff7a59'], Sky: ['#bfe3f7', '#16302b', '#16302b']};
const FEEL = {energy: ['How much it moves', 'Calm', 'Bouncy'], snappiness: ['How fast it changes', 'Slow', 'Snappy'], expressiveness: ['How big its feelings are', 'Subtle', 'Dramatic'], blinkRate: ['Blinking', 'Never', 'A lot'], restless: ['Looking around', 'Steady', 'Curious']};
const SKY_PARTS = {sun: 'rays', moon: 'crescent', cloud: 'puffy', fog: 'bands', wind: 'streams', rain: 'drops', snow: 'flakes', lightning: 'bolt', readout: 'in_icon'};
const pick = list => list[Math.floor(Math.random() * list.length)];
const idFor = name => (name.toLowerCase().normalize('NFD').replace(/[^a-z0-9]+/g, '_').replace(/^_+|_+$/g, '').slice(0, 32) || 'my_character');
function startDraft(id) {
  if (draft?.from === id) return;
  const from = S.chars[id] ?? S.chars[S.state.character], mine = S.chars[id] && !from.built_in;
  draft = {from: id, id: mine ? id : null, etag: mine ? from.etag : null, recipe: {...clone(from), name: mine ? from.name : id === 'new' ? 'My character' : 'My ' + from.name, blurb: mine ? from.blurb : ''}};
}
pages.edit = id => {
  startDraft(id);
  const R = draft.recipe, parts = S.catalog.parts, sky = hasSky(R);
  const tab = {
    face: () => Object.entries(LOOKS).map(([p, label]) => `<h3>${label}</h3><div class="opts">${parts[p].values.map(v => `<button class="tile ${R.parts[p] === v ? 'on' : ''}" data-do="part" data-p="${p}" data-v="${v}" aria-pressed="${R.parts[p] === v}">${face('@draft', `data-part="${p}" data-value="${v}"`)}<b>${cap(v)}</b></button>`).join('')}</div>`).join('')
      + `<h3>Size</h3><div class="two"><label>Eye size<input type="range" min="0.5" max="1.8" step="0.01" value="${R.layout.eyeScale}" data-draft="layout.eyeScale"></label><label>Eyes apart<input type="range" min="40" max="170" step="1" value="${R.layout.spacing}" data-draft="layout.spacing"></label></div>`,
    colors: () => `<h3>Quick colors</h3><div class="row">${Object.entries(THEMES).map(([n, [bg, eye]]) => `<button class="chip" data-do="theme" data-v="${n}"><i class="dot" style="background:${bg};outline:3px solid ${eye};outline-offset:-5px;width:22px;height:22px"></i>${n}</button>`).join('')}</div>
      <h3>Each color</h3><div class="two">${Object.entries(COLOURS).filter(([k]) => (k !== 'beak' || R.parts.mouth === 'beak') && (k !== 'plate' || R.parts.plate !== 'none') && (k !== 'iris' || R.parts.pupil === 'iris')).map(([k, label]) => `<label>${label}<input type="color" value="${R.palette[k]}" data-draft="palette.${k}"></label>`).join('')}</div>
      ${'team_colors' in R ? `<label class="switch"><span>Team colors on game day<small>While a team you follow plays, and for an hour after, its colors replace the eyes, brows and mouth.</small></span><input type="checkbox" data-do="teamcolors" ${R.team_colors !== false ? 'checked' : ''}></label>` : ''}`,
    feel: () => Object.entries(FEEL).map(([k, [label, lo, hi]]) => { const r = S.catalog.personality[k]; return `<label>${label}<input type="range" min="${r.min}" max="${r.max}" step="0.05" value="${R.personality[k]}" data-draft="personality.${k}"></label><div class="ends"><span>${lo}</span><span>${hi}</span></div>`; }).join(''),
    sky: () => `<label class="switch"><span>Show the sky behind the face<small>Sun, moon, clouds, rain, snow and the temperature.</small></span><input type="checkbox" data-do="sky" ${sky ? 'checked' : ''}></label>
      ${sky ? `<h3>Try it under</h3><div class="row">${['sunny', 'cloudy', 'rain', 'snow', 'storm', 'fog', 'night'].map(k => `<button class="chip ${ui.sky === k ? 'on' : ''}" data-do="trysky" data-v="${k}">${cap(k)}</button>`).join('')}</div>
      <p class="mute small">The style of each sky part, and how this character reacts to each kind of weather, are in the Character Lab.</p>` : ''}`,
  };
  return `<div class="stack">${back('characters' + (S.chars[id] ? '/' + esc(id) : ''), S.chars[id] ? esc(S.chars[id].name) : 'Characters')}
   <div class="split"><div class="pin stick"><div class="bezel"><canvas id="draftface" aria-label="Your character"></canvas></div></div>
   <div class="stack">
    <label>Name<input type="text" maxlength="40" value="${esc(R.name)}" data-draft="name" autocomplete="off"></label>
    <div class="row"><button data-do="surprise">Surprise me</button><button class="primary" data-do="save">${draft.id ? 'Save' : 'Save as mine'}</button></div>
    <div class="seg" role="tablist">${[['face', 'Face'], ['colors', 'Colors'], ['feel', 'Personality'], ['sky', 'Sky']].map(([k, l]) => `<button role="tab" aria-selected="${ui.tab === k}" class="${ui.tab === k ? 'on' : ''}" data-do="tab" data-v="${k}">${l}</button>`).join('')}</div>
    <section class="card">${tab[ui.tab]()}</section>
    <section class="card"><h3>Try a feeling</h3><div class="row">${['neutral', 'happy', 'surprised', 'sad', 'angry', 'sleepy'].map(k => `<button class="chip ${ui.try === k ? 'on' : ''}" data-do="try" data-v="${k}">${cap(k)}</button>`).join('')}</div>
     ${followSwitch('Your changes, the feeling and the sky you try show as you go, and other programs wait. Nothing is saved until you press Save.')}</section>
    <p class="mute small">Want every dial? The <a href="/lab">Character Lab</a> has placement, sky styles, weather reactions, import and export, and the request for each change.</p>
   </div></div></div>`;
};
function draftChanged(repaint) {
  if (repaint) paint();
  followNow();
}

/* follow on the display: while designing, what the page shows, the display shows. One setting, kept in the browser and
   shared with the Character Lab, off until someone turns it on, so browsing never takes the display from a program. */
// While it is on, the page holds the display (hold_ms, renewed every few seconds): other programs' messages wait on the
// device, and the newest shows when follow lets go, by being turned off, leaving the page, or the page closing.
const FOLLOW = 'espbuddy-follow', HOLD = 15000;
let following = store.get(FOLLOW) === '1', followTimer, followText = '', followSent = 0;
const followSwitch = note => `<label class="switch"><span>Follow on the display<small>${note}</small></span><input type="checkbox" data-do="follow" ${following ? 'checked' : ''}></label>`;
const designing = () => !!draft || (/^#\/characters\/[^/]+$/.test(location.hash) && !!S.chars[route.id()]);
function setFollow(on, said) {
  if (!on && following && followSent) letGo();
  following = on; followText = ''; followSent = 0;
  store.set(FOLLOW, on ? '1' : '0');
  for (const box of $$('[data-do=follow]')) box.checked = on;
  if (said) toast(said);
  followNow();
}
// Sends what the page in view shows, a quarter of a second after the last change, and only when it changed.
function followNow() {
  if (!following || !designing()) return;
  let message = {character: route.id(), state: ui.try, intensity: .8};
  if (draft) {
    const {parts, layout, palette, personality} = draft.recipe;
    message = {character: S.chars[draft.from] ? draft.from : S.state.character, state: ui.try, intensity: .8, overrides: {parts, layout, palette, personality}};
  }
  const text = JSON.stringify(message);
  if (text === followText) return;
  followText = text;
  clearTimeout(followTimer);
  followTimer = setTimeout(() => { followSent = Date.now(); api('express', {...message, caller: APP, hold_ms: HOLD}).catch(e => toast(e.message)); }, 250);
}
function letGo() { clearTimeout(followTimer); api('express', {caller: APP, hold_ms: 0}).catch(() => {}); }

/* ---------------- Play ---------------- */
const CHEERFUL = ['happy', 'excited', 'curious', 'smug', 'love', 'surprised', 'listening'];
const PRESETS = {Highlights: {}, 'Meet the cast': {title: 'Meet the cast', step_ms: 2000, captions: 'character', speak: true, states: CHEERFUL},
  'Every feeling': {captions: 'expression', one: true}, 'Full show': {style: 'every', step_ms: 600, title: 'Every face, every feeling'},
  'Rapid fire': {step_ms: 300, shuffle: true, intensity: 1, captions: 'off'},
  Party: {step_ms: 800, shuffle: true, loop: true, gestures: true, intensity: 1, captions: 'off', states: ['happy', 'excited', 'love', 'smug', 'surprised', 'dizzy']}, 'Surprise me': {random: true}};
const BASE = {step_ms: 1000, intensity: .9, style: 'mix', captions: 'both', title: '', shuffle: false, loop: false, speak: false, gestures: false, characters: null, states: null};
const demo = {...BASE};
const card = (to, title, text) => `<a class="card" href="#/${to}"><div class="head"><h3>${title}</h3>${icon('go')}</div><p class="mute small">${text}</p></a>`;
pages.play = () => `<div class="stack"><div class="tight"><h1>Play</h1><p class="mute">Things ${esc(S.settings.name)} can do. A program's message still wins over the shows.</p></div>
  <h2>Shows</h2><div class="do">
   ${card('play/demo', 'Demo reel', 'Every character and every feeling, one after another.')}
   ${card('play/focus', 'Focus timer', 'A focused face for as long as you like, then a celebration.')}
   ${card('play/talk', 'Conversations', 'Two to four buddies act out a scene together, for filming.')}
   ${card('ideas', 'Ideas', 'Things to try now, and how to make them real.')}</div>${pretend()}</div>`;
const reelBody = () => {
  const all = Object.keys(S.chars), states = Object.keys(S.catalog.states), body = {style: demo.style, step_ms: demo.step_ms, intensity: demo.intensity, captions: demo.captions};
  if (demo.title.trim()) body.title = demo.title.trim();
  for (const k of ['shuffle', 'loop', 'speak', 'gestures']) if (demo[k]) body[k] = true;
  if (demo.characters && demo.characters.length < all.length) body.characters = demo.characters;
  if (demo.states && demo.states.length < states.length) body.states = demo.states;
  return body;
};
const chosen = (k, v) => !demo[k] || demo[k].includes(v);
pages.demo = () => `<div class="stack">${back('play', 'Play')}<div class="tight"><h1>Demo reel</h1><p class="mute">Pick a reel and it plays on the display. Any message from a program stops it.</p></div>
  <section class="card"><h2>Ready-made</h2><div class="row">${Object.keys(PRESETS).map(n => `<button class="chip" data-do="reel" data-v="${n}">${n}</button>`).join('')}</div>
   <div class="row"><button data-do="stopshow">Stop</button></div></section>
  <section class="card"><h2>Your own</h2>
   <label>Each face stays for<select data-demo="step_ms">${[[300, 'A blink (0.3 s)'], [600, 'Quick (0.6 s)'], [1000, '1 second'], [2000, '2 seconds'], [5000, '5 seconds']].map(([v, l]) => option(v, l, demo.step_ms)).join('')}</select></label>
   <label>How much<input type="range" min="0.1" max="1" step="0.05" value="${demo.intensity}" data-demo="intensity"></label>
   <label>Order<select data-demo="style">${option('mix', 'Each feeling on the next character', demo.style)}${option('every', 'Every character in every feeling', demo.style)}</select></label>
   <label>Words under the face<select data-demo="captions">${option('both', 'Character and feeling', demo.captions)}${option('character', 'Character', demo.captions)}${option('expression', 'Feeling', demo.captions)}${option('off', 'None', demo.captions)}</select></label>
   <label>Title, at the start and end<input type="text" maxlength="64" placeholder="Meet ${esc(S.settings.name)}" data-demo="title" value="${esc(demo.title)}" autocomplete="off"></label>
   ${[['shuffle', 'Shuffle'], ['loop', 'Repeat until stopped'], ['speak', 'Talking'], ['gestures', 'Tricks']].map(([k, l]) => `<label class="switch">${l}<input type="checkbox" data-demo="${k}" ${demo[k] ? 'checked' : ''}></label>`).join('')}
   <details><summary><b>Who and which feelings</b></summary>
    <h3 style="margin-top:12px">Characters <button class="quiet" data-do="every" data-v="characters">All or none</button></h3>
    <div class="row">${Object.values(S.chars).map(c => `<button class="chip ${chosen('characters', c.id) ? 'on' : ''}" data-do="choose" data-k="characters" data-v="${esc(c.id)}" aria-pressed="${chosen('characters', c.id)}">${esc(c.name)}</button>`).join('')}</div>
    <h3>Feelings <button class="quiet" data-do="every" data-v="states">All or none</button></h3>
    <div class="row">${Object.keys(S.catalog.states).map(k => `<button class="chip ${chosen('states', k) ? 'on' : ''}" data-do="choose" data-k="states" data-v="${k}" aria-pressed="${chosen('states', k)}">${cap(k)}</button>`).join('')}</div></details>
   <div class="row"><button class="primary" data-do="playreel">Play</button><button data-do="stopshow">Stop</button></div>
   ${request('demoreq')}</section></div>`;
pages.focus = () => `<div class="stack solo">${back('play', 'Play')}<div class="tight"><h1>Focus timer</h1><p class="mute">${esc(charName(S.state.character))} concentrates with you, then celebrates. No sound.</p></div>
  <section class="card"><h3>How long</h3><div class="row">${[10, 25, 45, 60].map(m => `<button class="chip ${ui.focus === m ? 'on' : ''}" data-do="minutes" data-v="${m}">${m} minutes</button>`).join('')}</div>
   <label>Words under the face<input type="text" maxlength="40" value="Focus time" id="focuswords" autocomplete="off"></label>
   <div class="row"><button class="primary" data-do="focus">Start</button><button data-do="rest">Stop</button></div>
   <p class="mute small">Programs can't change the face until it ends, and for the first 10 seconds of the celebration. It can also be started on the display: hold a finger still on it for a second and a half. Tap the X there to end it early.</p>
   ${request('focusreq')}</section></div>`;

/* ---------------- Settings ---------------- */
const row = (to, ic, title, text) => `<a href="${to.startsWith('/') ? to : '#/' + to}">${icon(ic)}<span><b>${title}</b><small>${text}</small></span>${icon('go')}</a>`;
const zoneName = z => z ? z.replaceAll('_', ' ') : 'UTC';
pages.settings = () => { const s = S.settings, w = S.weather; return `<div class="stack" style="max-width:720px"><h1>Settings</h1>
  <div class="menu">
   ${row('settings/buddy', 'tag', 'Name and startup', `${esc(s.name)}.local · starts with ${esc(charName(s.default_character))}`)}
   ${row('settings/screen', 'screen', 'Screen', `Brightness ${s.brightness}% · sleeps after ${s.idle_minutes ? s.idle_minutes + ' minutes' : 'never'}`)}
   ${'buddy_mode' in s ? row('settings/life', 'faces', 'Buddy mode', s.buddy_mode ? `On · awake ${clock(s.wake_time)} to ${clock(s.bedtime)}${s.time_zone ? '' : ' · choose a place for its day'}` : 'Off · a life of its own when no program is using it') : ''}
   ${S.info.features?.sound && 'sound' in s ? row('settings/sound', 'sound', 'Sound', s.sound ? `On · volume ${s.volume}%${s.sound_quiet ? ' · quiet at night and in focus' : ''}` : 'Off') : ''}
   ${row('settings/weather', 'sun', 'Weather and place', s.weather_place ? esc(s.weather_place) + ('time_zone' in s ? ' · ' + esc(zoneName(s.time_zone)) : '') + (s.weather ? (w.summary ? ' · ' + esc(w.summary) : '') : ' · live weather off') : 'No place chosen')}
   ${'sky' in s ? row('settings/sky', 'orbit', 'Sky', !s.sky ? 'Off · tells you when the space station passes over' : !s.weather_place ? 'On · choose a place first' : skyLine(S.sky?.passes?.[0]) ?? 'On · no passes worth going out for soon') : ''}
   ${'games_teams' in s ? row('settings/games', 'ball', 'Game day', gamesSummary()) : ''}
   ${row('settings/safety', 'lock', 'Wi-Fi and safety', `${esc(S.wifi.network)} · password, update, start over`)}
  </div>
  <div class="menu">
   ${row('/guide', 'book', 'Guide', 'Characters, feelings and weather')}
   ${row('settings/developers', 'code', 'For developers', 'MCP for Claude and other agents, and the HTTP API')}
   ${row('settings/about', 'info', 'About', `Version ${esc(S.info.firmware)} · build ${esc(S.info.build)}`)}
  </div></div>`; };
const sub = (title, body, lead = '') => `<div class="stack" style="max-width:720px">${back('settings', 'Settings')}<div class="tight"><h1>${title}</h1>${lead ? `<p class="mute">${lead}</p>` : ''}</div>${body}</div>`;
pages.buddy = () => { const s = S.settings; return sub('Name and startup', `
  <form class="card" data-form="name"><label>Name<input type="text" name="name" value="${esc(s.name)}" required maxlength="32" pattern="[a-z0-9]([a-z0-9\\-]*[a-z0-9])?" autocapitalize="off" autocomplete="off"></label>
   <p class="mute small">Lowercase letters, digits and hyphens. You open this app at <b>http://${esc(s.name)}.local</b>. After a new name, the app moves to the new address.</p><div class="row"><button>Change name</button></div></form>
  <section class="card"><h2>Shown at startup</h2><div class="scroll">${[...sorted(false), ...sorted(true)].map(c => `<button class="tile ${c.id === s.default_character ? 'on' : ''}" data-do="startup" data-v="${esc(c.id)}" aria-pressed="${c.id === s.default_character}">${face(c.id)}<b>${esc(c.name)}</b></button>`).join('')}</div></section>`); };
pages.screen = () => { const s = S.settings, idle = [[1, '1 minute'], [5, '5 minutes'], [15, '15 minutes'], [30, '30 minutes'], [60, '1 hour'], [0, 'Never']];
  if (!idle.some(([v]) => v === s.idle_minutes)) idle.push([s.idle_minutes, s.idle_minutes + ' minutes']);
  return sub('Screen', `<section class="card">
  <label>Brightness<input type="range" min="5" max="100" value="${s.brightness}" data-set="brightness"></label><div class="ends"><span>Dim</span><span>Bright</span></div>
  <label>Falls asleep after<select data-set="idle_minutes">${idle.map(([v, l]) => option(v, l, s.idle_minutes)).join('')}</select></label>
  <label class="switch"><span>Repeated messages wake it<small>Off: a program sending the same face again changes nothing, so ${esc(s.name)} still falls asleep. On: every message wakes it and keeps it awake.</small></span><input type="checkbox" data-set="repeats_wake" ${s.repeats_wake ? 'checked' : ''}></label>
  <label>Which way up<select data-set="orientation">${[[0, 'Not turned'], [90, 'Turned 90°'], [180, 'Turned 180° (the printed case)'], [270, 'Turned 270°']].map(([v, l]) => option(v, l, s.orientation)).join('')}</select></label>
  <p class="mute small">To close its eyes at any time, swipe down on the screen with two fingers. Tap to open them.</p></section>`); };
pages.sound = () => { const s = S.settings; return sub('Sound', `<section class="card">
  <label class="switch"><span>Sounds<small>Chirps, sighs and cheers as its face changes. Thinking and focused faces stay silent.</small></span><input type="checkbox" data-set="sound" ${s.sound ? 'checked' : ''}></label>
  <label>Volume<input type="range" min="0" max="100" value="${s.volume}" data-set="volume"></label><div class="ends"><span>Soft</span><span>Loud</span></div>
  <div class="row"><button data-do="soundtest">Play a sample</button></div>
  <label class="switch"><span>Quiet when it should be<small>Silent through buddy mode's night, in focus time, asleep and with its eyes closed.</small></span><input type="checkbox" data-set="sound_quiet" ${s.sound_quiet ? 'checked' : ''}></label>
  <p class="mute small">Celebrations, game moments and errors play louder, at full volume.</p></section>`,
  'Its own sounds, made on the board, from the speaker behind the left edge.'); };
// Minutes after midnight, as people read them and as a time field holds them.
const hhmm = m => `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`;
const clock = m => new Date(2000, 0, 1, Math.floor(m / 60), m % 60).toLocaleTimeString([], {hour: 'numeric', minute: '2-digit'});
pages.life = () => { const s = S.settings; return sub('Buddy mode', `<section class="card">
  <label class="switch"><span>Buddy mode<small>When no program is using the display, Buddy keeps its own day and plays when touched.</small></span><input type="checkbox" data-set="buddy_mode" ${s.buddy_mode ? 'checked' : ''}></label>
  <div class="two"><label>Wakes up<input type="time" value="${hhmm(s.wake_time)}" data-set="wake_time"></label><label>Goes to bed<input type="time" value="${hhmm(s.bedtime)}" data-set="bedtime"></label></div>
  ${s.time_zone ? '' : `<p class="mute small">Its day needs the local time: <a href="#/settings/weather">choose a place</a>. Until then it sleeps after ${s.idle_minutes ? s.idle_minutes + ' minutes' : 'never'}, as usual.</p>`}</section>
  <section class="card"><h2>Its day</h2><ul class="mute small">
   <li>Wakes with a yawn, fresh and happy for half an hour.</li><li>Stays awake all day, and yawns now and then in the afternoon.</li>
   <li>Gets sleepy half an hour before bed, and sleeps through the night. A touch or a message wakes it for a minute.</li>
   <li>${s.idle_minutes ? `An agent's face with nothing new for ${s.idle_minutes} minutes gives way to Buddy's own day.` : `An agent's face stays until the program changes it, because <a href="#/settings/screen">sleep</a> is set to Never.`} A program's message always shows first.</li></ul></section>
  <section class="card"><h2>Touch</h2><ul class="mute small">
   <li><b>Stroke</b> the screen for hearts. Keep stroking and it melts into sleepiness.</li>
   <li><b>Tap quickly</b> to tickle it. Too many and it gets dizzy.</li><li><b>Flick</b> across the screen to spin it.</li></ul></section>`,
  'A life of its own while no program is using the display.'); };
let places = [];
const zones = (() => { try { return Intl.supportedValuesOf('timeZone'); } catch (e) { return []; } })();
pages.weather = () => { const s = S.settings, w = S.weather, f = s.weather_units === 'f', tz = 'time_zone' in s;
  const zoneList = tz ? [...new Set(['', s.time_zone, ...zones])] : [];
  return sub('Weather and place', `
  <section class="card"><h2>Where</h2><p>${s.weather_place ? `<b>${esc(s.weather_place)}</b>` : '<span class="mute">No place yet.</span>'}${w.known && w.summary && !(w.manual_ms > 0) ? ` <span class="mute">· ${esc(w.summary)}, ${Math.max(0, Math.round(w.age_s / 60))} min ago</span>` : w.error && s.weather_place ? ` <span class="mute">· ${esc(w.error)}</span>` : ''}</p>
   <form class="row" data-form="place"><input type="search" name="place" placeholder="A town, city or zip code" maxlength="80" aria-label="Town, city or zip code" style="flex:1 1 180px" autocomplete="off"><button>Find</button></form>
   ${places.length ? `<div class="tight">${places.map((p, i) => `<button data-do="place" data-v="${i}" style="justify-content:start;text-align:left">${esc(p.label)}${p.zone && tz ? ` <span class="mute">· ${esc(zoneName(p.zone))}</span>` : ''}</button>`).join('')}</div>` : ''}
   ${tz ? `<label>Time zone<select data-set="time_zone">${zoneList.map(z => option(z, zoneName(z), s.time_zone)).join('')}</select></label>
   <p class="mute small">Set with the place. Change it if the place is right but the time is not.</p>` : ''}
   <p class="mute small">The search asks Open-Meteo from this ${matchMedia('(pointer:coarse)').matches ? 'phone' : 'computer'}, so it needs the internet. Only the place you pick is saved on the device.</p></section>
  <section class="card">
   <label class="switch"><span>Live weather<small>Checked every 15 minutes. No account needed.</small></span><input type="checkbox" data-set="weather" ${s.weather ? 'checked' : ''}></label>
   <label class="switch"><span>Characters react to it<small>Off: they show the sky but keep a straight face.</small></span><input type="checkbox" data-set="weather_reactions" ${s.weather_reactions ? 'checked' : ''}></label>
   <label>Units<select data-set="weather_units">${option('f', '°F and mph', s.weather_units)}${option('c', '°C and km/h', s.weather_units)}</select></label></section>
  <section class="card"><h2>Try it</h2><p class="mute small">For one minute, on the display. Only characters with a sky show it.</p>
   <div class="row">${[['sunny', 'Sunny'], ['cloudy', 'Cloudy'], ['wind', 'Windy'], ['rain', 'Rain'], ['storm', 'Storm'], ['snow', 'Snow'], ['fog', 'Fog'], ['night', 'Night'], ['hot', 'Hot'], ['cold', 'Cold']].map(([k, l]) => `<button class="chip" data-do="tryweather" data-v="${k}">${l}</button>`).join('')}<button class="chip quiet" data-do="tryweather" data-v="live">Back to live</button></div>
   ${request('weatherreq')}</section>
  <details class="card"><summary><b>Fine-tune</b> <span class="mute small">when it counts as hot, cold or windy</span></summary><div class="two" style="margin-top:12px">
   <label>Hot at, ${f ? '°F' : '°C'}<input type="number" step="0.1" value="${Math.round(s.weather_hot * 10) / 10}" data-set="weather_hot"></label>
   <label>Cold at, ${f ? '°F' : '°C'}<input type="number" step="0.1" value="${Math.round(s.weather_cold * 10) / 10}" data-set="weather_cold"></label>
   <label>Windy at, ${f ? 'mph' : 'km/h'}<input type="number" step="0.1" value="${Math.round(s.weather_windy * 10) / 10}" data-set="weather_windy"></label></div></details>`,
  'Characters with a sky show the weather outside and react to it.'); };
// Passes as people read them: when, in their own time, and where to look.
const POINTS = {N: 'north', NNE: 'north-northeast', NE: 'northeast', ENE: 'east-northeast', E: 'east', ESE: 'east-southeast', SE: 'southeast', SSE: 'south-southeast',
  S: 'south', SSW: 'south-southwest', SW: 'southwest', WSW: 'west-southwest', W: 'west', WNW: 'west-northwest', NW: 'northwest', NNW: 'north-northwest'};
const passAt = p => new Date(S.skyAt + p.starts_s * 1000);
// In Buddy's own time zone when it has one, since the passes happen where it is; else the browser's.
const zoneOpt = () => { const z = S.settings?.time_zone; try { if (z) { new Intl.DateTimeFormat([], {timeZone: z}); return {timeZone: z}; } } catch (e) { /* unknown here */ } return {}; };
const passWhen = p => whenAt(passAt(p));
function whenAt(at) {
  const mins = Math.round((at - Date.now()) / 60e3), z = zoneOpt(), key = d => d.toLocaleDateString('en-CA', z);
  const day = Math.round((Date.parse(key(at)) - Date.parse(key(new Date()))) / 864e5);
  const time = at.toLocaleTimeString([], {hour: 'numeric', minute: '2-digit', ...z});
  if (mins <= 0) return 'Now';
  if (mins < 60) return `In ${mins} min, at ${time}`;
  return `${day === 0 ? 'Today' : day === 1 ? 'Tomorrow' : at.toLocaleDateString([], {weekday: 'long', ...z})} at ${time}`;
}
const skyLine = p => p && `${passWhen(p)} · from the ${POINTS[p.from] ?? p.from}, up to ${p.highest}°`;
// Meteor showers and eclipses, further off than passes: the day, and the time for an eclipse.
function eventWhen(e) {
  if (e.starts_s <= 0 && e.ends_s > 0) return 'Now';
  const at = new Date(S.skyAt + e.starts_s * 1000), z = zoneOpt(), key = d => d.toLocaleDateString('en-CA', z);
  const days = Math.round((Date.parse(key(at)) - Date.parse(key(new Date()))) / 864e5);
  const day = days === 0 ? 'today' : days === 1 ? 'tomorrow' : days < 6 ? at.toLocaleDateString([], {weekday: 'long', ...z}) : at.toLocaleDateString([], {weekday: 'long', month: 'long', day: 'numeric', ...z});
  if (e.kind === 'meteors') return days === 0 ? 'Tonight' : days === 1 ? 'Tomorrow night' : `The night of ${day}`;
  return `${day[0].toUpperCase()}${day.slice(1)} at ${at.toLocaleTimeString([], {hour: 'numeric', minute: '2-digit', ...z})}`;
}
function eventTitle(e) {
  if (e.kind === 'meteors') return `The ${e.name.replace(/s$/, '')} meteor shower`;
  const how = {total: 'Total eclipse', annular: 'Ring eclipse', partial: 'Partial eclipse'}[e.seen] ?? 'Eclipse';
  return `${how} of the ${e.kind}`;
}
function eventDetail(e) {
  const toward = e.where === 'overhead' ? 'high overhead' : `toward the ${e.where.split(',')[0]}`;
  if (e.kind === 'meteors') return `Best before dawn, ${toward} · up to ${e.per_hour} an hour under a dark sky${e.moon_lit > .5 ? ' · the moon is bright' : ''}`;
  if (e.kind === 'sun') return `The moon covers ${Math.round(Math.min(1, e.magnitude) * 100)}% of the sun's width · look only through eclipse glasses, never straight at the sun`;
  return `Lasts ${Math.round((e.ends_s - e.starts_s) / 60)} min while the moon is up · ${e.where}`;
}
const HEIGHTS = [[10, 'Low ones too: 10° up'], [25, 'Most: 25° up'], [40, 'High ones: 40° up'], [60, 'Nearly overhead: 60° up']];
pages.sky = () => { const s = S.settings, k = S.sky, place = !!s.weather_place;
  const heights = HEIGHTS.some(([v]) => v === s.sky_min_height) ? HEIGHTS : [...HEIGHTS, [s.sky_min_height, `From ${s.sky_min_height}°`]];
  const compass = ['NW', 'N', 'NE', 'W', '', 'E', 'SW', 'S', 'SE'];
  return sub('Sky', `
  <section class="card">
   <label class="switch"><span>Space-station passes<small>From the orbit CelesTrak publishes each day. Your place never leaves ${esc(s.name)}: it works the passes out itself.</small></span><input type="checkbox" data-set="sky" ${s.sky ? 'checked' : ''}></label>
   ${place ? `<p class="mute small">Over <b>${esc(s.weather_place)}</b>. <a href="#/settings/weather">Change the place</a></p>` : `<p class="note warn">It needs to know where you are: <a href="#/settings/weather">choose a place</a>. Live weather can stay off.</p>`}</section>
  ${s.sky && place ? `<section class="card" id="tonight"><h2>Coming up</h2>
   ${k?.passes?.length ? `<ul class="passes">${k.passes.map(p => `<li><b>${esc(passWhen(p))}</b><span class="mute small">From the ${esc(POINTS[p.from] ?? p.from)} to the ${esc(POINTS[p.to] ?? p.to)}, up to ${p.highest}° · ${Math.max(1, Math.round(p.seconds / 60))} min${p.cloudy ? ' · <span class="pill warn">Cloudy</span>' : ''}</span></li>`).join('')}</ul>`
     : `<p class="mute">${esc(k?.problem || 'No passes worth going out for in the next two days.')}</p>`}
   ${k?.moon ? `<p class="mute small">The moon is ${esc(k.moon.name)}, ${Math.round(k.moon.lit * 100)}% lit.</p>` : ''}
   <p class="mute small">Only passes you can see: the station in sunlight, the sky dark, and high enough. Each shows on ${esc(s.name)} for its few minutes, even over an agent's face, but never in focus time.</p>
   ${k?.events?.length ? `<h3>Meteor showers and eclipses</h3><ul class="passes">${k.events.map(e => `<li><b>${esc(eventTitle(e))}</b><span class="mute small">${esc(eventWhen(e))} · ${esc(eventDetail(e))}</span></li>`).join('')}</ul>
   <p class="mute small">Only ones you can see from here. ${esc(s.name)} mentions each the day before, and marks it when it comes.</p>` : ''}</section>` : ''}
  <section class="card"><h2>Which way the screen faces</h2><p class="mute small">So its eyes look toward the station. The words under the face always say where, whichever way it faces.</p>
   <div class="compass" role="group" aria-label="Which way the screen faces">${compass.map(d => d ? `<button class="chip ${s.sky_facing === d ? 'on' : ''}" data-do="facing" data-v="${d}" aria-pressed="${s.sky_facing === d}">${d}</button>` : `<button class="chip quiet ${s.sky_facing ? '' : 'on'}" data-do="facing" data-v="" aria-pressed="${!s.sky_facing}">Not sure</button>`).join('')}</div></section>
  <section class="card">
   <label>Which passes, by how high they climb<select data-set="sky_min_height">${heights.map(([v, l]) => option(v, l, s.sky_min_height)).join('')}</select></label>
   <label class="switch"><span>Wake up for them<small>Even at night or asleep, for passes, meteor showers and eclipses. Off: they go by quietly while ${esc(s.name)} sleeps.</small></span><input type="checkbox" data-set="sky_wake" ${s.sky_wake ? 'checked' : ''}></label></section>
  <section class="card"><h2>Rehearse</h2><p class="mute small">A pretend pass on the display: 10 seconds of countdown, then a minute crossing the sky. Or a pretend sky event, for a minute.</p>
   <div class="row"><button data-do="rehearse">Play a pretend pass</button></div>
   <div class="row">${[['meteors', 'Meteor shower'], ['moon', 'Eclipse of the moon'], ['sun', 'Eclipse of the sun']].map(([v, l]) => `<button class="quiet" data-do="rehearse" data-v="${v}">${l}</button>`).join('')}</div>${request('skyreq')}</section>`,
  `${esc(s.name)} tells you when the space station passes over, and looks up at it. Meteor showers and eclipses too.`); };
// Game day: the teams followed and their games, in words.
const leagueName = path => S.games?.leagues?.find(l => l.path === path)?.name ?? path;
const teamName = t => t.name ?? `${leagueName(t.league)} team ${t.team}`;
function nextLine(t) {
  const n = t.next;
  if (!n) return S.games?.problem && !S.games.problem.startsWith('No team') ? S.games.problem : 'No game coming up';
  const vs = `${n.home ? 'vs' : 'at'} ${n.vs}`;
  if (!n.start_known) return `${vs} · time to be decided`;
  return `${vs} · ${whenAt(new Date(S.gamesAt + n.starts_s * 1000))}`;
}
function liveLine(g) {
  const phase = {pre: 'Starting soon', halftime: 'Halftime', delay: 'Delayed', final: 'Final'}[g.phase] ?? g.when ?? '';
  if (g.hidden) return `${g.ours} vs ${g.theirs} · ${g.phase === 'final' ? 'Over' : phase} · score hidden`;
  return `${g.ours} ${g.score?.[0] ?? 0}–${g.score?.[1] ?? 0} ${g.theirs}${phase ? ' · ' + phase : ''}`;
}
function gamesSummary() {
  const teams = S.settings.games_teams;
  if (!teams.length) return 'Off · cheers with you when your team plays';
  const live = S.games?.games?.[0];
  if (live) return liveLine(live);
  const t = S.games?.teams?.find(x => x.next) ?? S.games?.teams?.[0];
  return t ? `${teamName(t)} · ${nextLine(t)}` : `${teams.length} team${teams.length > 1 ? 's' : ''}`;
}
const DELAYS = [[0, 'Not behind: live, or at the game'], [15, '15 seconds'], [30, '30 seconds'], [45, '45 seconds'], [60, 'A minute'], [90, 'A minute and a half'], [120, 'Two minutes'], [180, 'Three minutes']];
pages.games = () => { const s = S.settings, k = S.games, teams = s.games_teams;
  const delays = DELAYS.some(([v]) => v === s.games_delay) ? DELAYS : [...DELAYS, [s.games_delay, `${s.games_delay} seconds`]];
  const info = t => k?.teams?.find(x => x.league === t.league && x.team === t.team) ?? t;
  return sub('Game day', `
  <section class="card"><h2>Your teams</h2>
   ${(k?.games ?? []).map(g => `<p><b>${esc(liveLine(g))}</b>${g.hidden ? ' <button data-do="reveal">Show me</button>' : ''}</p>`).join('')}
   ${teams.length ? `<ul class="passes">${teams.map((t, i) => { const x = info(t); return `<li><span class="row" style="justify-content:space-between;align-items:center">
     <b>${x.color ? `<i class="swatch" style="background:#${esc(x.color)}"></i> ` : ''}${esc(teamName(x))} <span class="mute small">· ${esc(leagueName(t.league))}</span></b>
     <button class="quiet" data-do="dropteam" data-v="${i}">Remove</button></span><span class="mute small">${esc(nextLine(x))}</span></li>`; }).join('')}</ul>`
     : '<p class="mute">No team yet: pick one below. Nothing is fetched until you do.</p>'}
   ${teams.length < 3 ? `<h3>Add a team</h3>
   <label>League<select id="league" data-change="league">${option('', 'Choose a league', ui.league ?? '')}${(k?.leagues ?? []).map(l => option(l.path, l.name, ui.league ?? '')).join('')}</select></label>
   ${ui.league ? (ui.teams ? `<label>Team<select id="team">${ui.teams.filter(t => !teams.some(x => x.league === ui.league && x.team === t.id)).map(t => option(t.id, t.name, '')).join('')}</select></label>
     <div class="row"><button class="primary" data-do="addteam">Follow</button></div>`
     : `<p class="mute small">${esc(ui.teamsError || 'Asking ESPN for the teams…')}</p>`) : ''}` : '<p class="mute small">Three teams at most. Remove one to add another.</p>'}
   <p class="mute small">${esc(s.name)} looks at each team's schedule once a day, and follows a game's scoreboard from 10 minutes before it starts until it ends.</p></section>
  <section class="card"><h2>While the game is on</h2>
   <label>The TV is behind by<select data-set="games_delay">${delays.map(([v, l]) => option(v, l, s.games_delay)).join('')}</select></label>
   <p class="mute small">Streams and satellite TV run 30 seconds to two minutes behind the stadium. ${esc(s.name)} waits this long before it reacts, so it doesn't cheer before you see the goal.</p>
   <label class="switch"><span>Spoiler-free<small>For a game you're recording: no scores and no cheering until you press Show me. The countdown and the start still show.</small></span><input type="checkbox" data-set="games_spoilers" ${s.games_spoilers ? 'checked' : ''}></label>
   <label class="switch"><span>Wake up for games<small>Lights the screen from sleep for the countdown, goals and the result${s.buddy_mode ? ', and at night only for a game that starts before bedtime' : ''}. Closed eyes stay closed.</small></span><input type="checkbox" data-set="games_wake" ${s.games_wake ? 'checked' : ''}></label></section>
  <section class="card"><h2>Rehearse</h2><p class="mute small">A real game replayed in three minutes: Houston's overtime comeback against Baltimore. Ten seconds of countdown, then the game.</p>
   <div class="row"><button data-do="rehearsegame" data-v="home">Cheer for Houston</button><button class="quiet" data-do="rehearsegame" data-v="away">Cheer for Baltimore, who lose</button></div>${request('gamesreq')}</section>
  <p class="mute small">Scores come from ESPN's public scoreboard, which is unofficial: it can change or stop without notice. Only colors and abbreviations are shown, no logos.</p>`,
  `${esc(s.name)} watches your teams' games with you: eager before the start, nervous when it's close, cheering when you score.`); };
pages.safety = () => sub('Wi-Fi and safety', `
  <section class="card"><label>Device password<input type="password" id="pw" autocomplete="current-password" placeholder="Needed for everything on this page"></label>
   <p class="mute small">${S.wifi.password_set ? 'You chose it during setup.' : 'This device has no password yet. Type "setup" over USB, then join its Wi-Fi to set one.'}</p></section>
  <form class="card" data-form="wifi"><div class="head"><h2>Wi-Fi</h2><span class="pill">${esc(S.wifi.network)}</span></div>
   <p class="mute small">If a new network does not work, ${esc(S.settings.name)} goes back to this one.</p>
   <div id="choose" hidden><label>Network<select id="networks"></select></label><label id="otherlabel" hidden>Network name<input type="text" id="other" autocomplete="off"></label>
    <label>Wi-Fi password<input type="password" id="wifipassword" autocomplete="off"></label><div class="row"><button class="primary">Join</button></div></div>
   <div class="row"><button type="button" id="look" data-do="look">Choose another network</button></div></form>
  <form class="card" data-form="password"><h2>Password</h2><label>New password<input type="password" id="newpassword" minlength="8" maxlength="64" autocomplete="new-password" required></label><div class="row"><button>Change password</button></div></form>
  <form class="card" data-form="update"><div class="head"><h2>Update</h2><span class="pill">Build ${esc(S.info.build)}</span></div><label>Firmware file<input type="file" id="file" accept=".bin" required></label>
   <p class="mute small">If the new version does not start, it goes back to this one by itself.</p><div class="row"><button>Install</button></div></form>
  <form class="card" data-form="reset" style="border-color:var(--warn)"><h2>Start over</h2><p class="mute small">Deletes every saved character and all settings. To confirm, type the name of this device.</p>
   <label>Name<input type="text" id="confirm" autocapitalize="off" autocomplete="off" placeholder="${esc(S.settings.name)}"></label><div class="row"><button class="danger">Erase everything</button></div></form>`,
  'These can lock you out or erase things, so they ask for the device password.');
// For developers: the MCP server for agents, the prompt that has them show their feelings, and the HTTP API.
pages.developers = () => { const s = S.state, i = S.info, a = `http://${esc(S.settings.name)}.local`, m = i.mcp;
  const url = `${a}${m?.path ?? '/mcp'}`, desktop = JSON.stringify({mcpServers: {buddy: {command: 'npx', args: ['-y', 'mcp-remote', url, '--allow-http']}}}, null, 2);
  const copy = id => `<button type="button" data-do="copy" data-v="${id}">Copy</button>`;
  return sub('For developers', `
  ${m ? `<section class="card"><div class="head"><h2>MCP server</h2><span class="pill">No key</span></div>
   <pre id="mcpurl">${url}</pre>
   <p class="mute small">Streamable HTTP. Agents get tools to show a feeling (<code>express</code>), see the face (<code>get_state</code>), list the characters (<code>list_characters</code>), and check for and install updates.${i.address ? ` If <code>.local</code> names don't work on a computer, use <code>http://${esc(i.address)}${m.path}</code>, though that address can change.` : ''}</p>
   <div class="row">${copy('mcpurl')}</div></section>
  <section class="card"><h2>Connect Claude Code</h2><pre id="mcpcode">claude mcp add --transport http --scope user buddy ${url}</pre>
   <p class="mute small">Run it once in a terminal. <code>--scope user</code> connects ${esc(S.settings.name)} in every project; leave it out for this project only. Check with <code>/mcp</code> in Claude Code.</p>
   <div class="row">${copy('mcpcode')}</div></section>
  <section class="card"><h2>Connect Claude Desktop</h2><pre id="mcpdesktop">${esc(desktop)}</pre>
   <p class="mute small">In Claude Desktop, Settings, Developer, Edit Config, add this to <code>claude_desktop_config.json</code> and restart it. It needs Node.js: <code>mcp-remote</code> passes Claude's messages on to ${esc(S.settings.name)}. On a Mac, allow Claude under System Settings, Privacy &amp; Security, Local Network.</p>
   <div class="row">${copy('mcpdesktop')}</div></section>
  <section class="card"><h2>Other agents</h2><p class="mute small">Any MCP client that connects to a server by URL, such as Cursor, VS Code or Codex: give it <code>${url}</code> as a Streamable HTTP server. Clients that only start local programs can use <code>mcp-remote</code> as Claude Desktop does.</p></section>
  <section class="card"><h2>Tell Claude to show its feelings</h2><pre id="mcpprompt">${esc(m.instructions)}</pre>
   <p class="mute small">${esc(S.settings.name)} sends this to every agent as it connects. Agents follow it more reliably when it is in their own instructions too: for Claude Code, paste it into <code>CLAUDE.md</code>, or <code>~/.claude/CLAUDE.md</code> for every project.</p>
   <div class="row">${copy('mcpprompt')}</div></section>`
  : `<section class="card"><h2>MCP server</h2><p class="mute small">This firmware has no MCP server yet. Update it under Wi-Fi and safety.</p></section>`}
  ${S.update ? `<section class="card" id="updates"><div class="head"><h2>Updates</h2><span class="pill">Version ${esc(S.update.running)}</span></div>
   <label class="switch"><span>Automatic updates<small>Installs new versions from GitHub at night, while nobody is using ${esc(S.settings.name)}. Only versions signed by its maker install.</small></span><input type="checkbox" data-set="auto_update" ${S.settings.auto_update ? 'checked' : ''}></label>
   <p>${updateLine(S.update)}</p>
   ${S.update.manifest_url ? `<p class="note warn">Checking a test address, not the latest release: <code>${esc(S.update.manifest_url)}</code>. Change it on the maker page.</p>` : ''}
   <div class="row"><button data-do="updcheck">Check now</button>${S.update.available ? `<button class="primary" data-do="updinstall">Install ${esc(S.update.latest.version)}</button>` : ''}</div>
   <p class="mute small">Each check asks GitHub for the latest release, sending only the version. Agents can check too, with the <code>check_for_updates</code> and <code>install_update</code> tools.</p></section>` : ''}
  <section class="card"><h2>On the display now</h2><p>${s.caller ? `<b>${esc(s.caller)}</b> sent <code>${esc(s.requested_state)}</code> ${ago(s.last_message_ms)}.` : `No program has given its name. Last message ${ago(s.last_message_ms)}.`}</p>
   <p class="mute small">The latest message wins. This app is a caller too, named “${APP}”, and agents on MCP are “MCP”.</p><pre>curl ${a}/api/state</pre></section>
  <section class="card"><h2>Send a face over HTTP</h2><pre>curl --json '{"state":"happy","caption":"Build passed","caller":"CI","duration_ms":8000}' ${a}/api/express</pre>
   <p class="mute small">For scripts and hooks that don't speak MCP. Every button in this app has a “Show the request” line under it. Paste it into a script. Programs can also find the device as the mDNS service <code>_espbuddy._tcp</code>.</p>
   <div class="row"><a class="btn" href="/api">API reference</a><a class="btn" href="/lab">Character Lab</a></div></section>
  <section class="card"><h2>The last thing this app sent</h2><pre>${S.last ? esc(curl(S.last)) : 'Nothing yet.'}</pre></section>`, 'Anything on your Wi-Fi can change the face with one request. No account, no key.'); };
pages.about = () => { const i = S.info; return sub('About', `<section class="card"><p data-do="maker"><b>ESP Buddy ${esc(i.firmware)}</b> · build ${esc(i.build)}</p>
  <p class="mute small">Address http://${esc(i.name)}.local · ${i.saved_characters} of ${i.limits.saved_characters} saved characters · touch ${i.features.touch ? 'works' : 'not found'} · ${Math.round(i.free_memory / 1024)} KB free memory · up ${i.uptime_s < 7200 ? Math.round(i.uptime_s / 60) + ' minutes' : Math.round(i.uptime_s / 3600) + ' hours'}</p></section>`); };

// For whoever prepares devices for new owners: tap the version on About 7 times, or open #/settings/maker.
pages.maker = () => sub('For makers', `
  <section class="card"><label>Device password<input type="password" id="pw" autocomplete="current-password" placeholder="Needed for everything on this page"></label>
   <p class="mute small">Each of these restarts ${esc(S.settings.name)} or turns its Wi-Fi off, so this app loses it. ${S.info.first_run ? '<b>The first run is in progress now.</b>' : ''}</p></section>
  <section class="card"><h2>Replay first run</h2><p class="mute small">Forgets the Wi-Fi, the password, the place and every setting, but keeps saved characters. It restarts, and the duck walks you through setup again.</p>
   <div class="row"><button data-do="firstrun" data-v="replay">Replay first run</button></div></section>
  <section class="card"><h2>Pack for shipping</h2><p class="mute small">The same, then it dozes with the screen and Wi-Fi off. The first touch, or plugging in USB after the battery runs out, starts the first run.</p>
   <div class="row"><button data-do="firstrun" data-v="ship">Pack for shipping</button></div></section>
  <section class="card"><h2>Doze</h2><p class="mute small">Screen and Wi-Fi off until a touch, as when two fingers close the eyes. To test without touching it, it can wake by itself.</p>
   <div class="row"><button data-do="doze" data-v="0">Doze until a touch</button><button data-do="doze" data-v="30">Doze for 30 seconds</button></div></section>
  <section class="card"><h2>Test releases</h2><p class="mute small">Check another release manifest instead of the latest, to try a pre-release on this Buddy first. Whatever it points to must still be signed with the maker's key. Leave it empty for the latest release.</p>
   <label>Manifest address<input type="url" id="manifest" value="${esc(S.settings.update_manifest ?? '')}" placeholder="https://github.com/Trimeego/espbuddy/releases/download/v1.1.0-beta.1/manifest.json" autocomplete="off"></label>
   <div class="row"><button data-do="manifest">Save</button></div></section>
  <section class="card" style="border-color:var(--warn)"><h2>Full factory reset</h2><p class="mute small">Deletes every saved character too, as on a new device.</p>
   <div class="row"><button class="danger" data-do="wipe">Erase everything</button></div></section>`,
  'Tools for preparing a Buddy for someone else. They ask for the device password.');

/* ---------------- routing ---------------- */
const TABS = [['home', 'Home', 'home'], ['characters', 'Characters', 'faces'], ['play', 'Play', 'play'], ['ideas', 'Ideas', 'idea'], ['settings', 'Settings', 'settings']];
function route() {
  const [a = 'home', b, c] = location.hash.replace(/^#\/?/, '').split('/').map(decodeURIComponent);
  if (a === 'characters') return ['characters', b ? (c === 'edit' || b === 'new' ? () => pages.edit(b) : () => pages.character(b)) : pages.characters];
  if (a === 'play') return ['play', {demo: pages.demo, focus: pages.focus, talk: pages.talk}[b] ?? pages.play];
  if (a === 'ideas') return ['ideas', pages.ideas];
  if (a === 'settings') return ['settings', {buddy: pages.buddy, screen: pages.screen, weather: pages.weather, sky: pages.sky, sound: pages.sound, games: pages.games, safety: pages.safety, life: pages.life, developers: pages.developers, programs: pages.developers, about: pages.about, maker: pages.maker}[b] ?? pages.settings];
  return ['home', pages.home];
}
let tryStage;
function render() {
  const [tab, page] = route(), view = $('#view');
  if (!/\/(edit|new)$/.test(location.hash)) draft = null;
  $('#tabs').innerHTML = TABS.map(([k, label, ic]) => `<a href="#/${k}" ${k === tab ? 'aria-current="page"' : ''}>${icon(ic)}${label}</a>`).join('');
  const wasOpen = !!$('details.req[open]');
  view.innerHTML = page();
  for (const d of $$('details.req')) d.open = wasOpen;
  paintRequests();
  const strip = $('#now'), home = tab === 'home';
  strip.hidden = home; $('#app').classList.toggle('hasnow', !home);
  if (!home) { strip.innerHTML = '<canvas aria-hidden="true"></canvas><span></span>'; animate($('canvas', strip), mirror); }
  if ($('#live')) animate($('#live'), mirror);
  if ($('#try')) tryStage = animate($('#try'), () => ({R: S.chars[route.id()], state: ui.try, intensity: .8, sky: preview()}));
  if ($('#draftface')) tryStage = animate($('#draftface'), () => ({R: draft?.recipe, state: ui.try, intensity: .8, sky: skyOf(ui.sky, ui.sky === 'snow' ? (S.settings.weather_units === 'c' ? -2 : 28) : (S.settings.weather_units === 'c' ? 22 : 72))}));
  paint(); paintStatus();
  followNow();
}
route.id = () => decodeURIComponent(location.hash.split('/')[2] ?? '');
addEventListener('hashchange', () => { const held = following && followSent; ui.try = 'neutral'; places = []; followText = ''; followSent = 0; render(); if (held && !designing()) letGo(); scrollTo(0, 0); $('#view').focus({preventScroll: true}); });

/* ---------------- what the buttons do ---------------- */
const patch = (body, done) => act(async () => { S.settings = await api('settings', body, 'PATCH'); if (Object.keys(body).some(k => k.startsWith('sky') || k.startsWith('weather_l'))) { await sleep(400); await loadSky(); }
  if (Object.keys(body).some(k => k.startsWith('games'))) { await sleep(body.games_teams ? 2500 : 300); await loadGames(); } if (S.update) S.update = await api('update').catch(() => S.update); render(); }, done);
let makerTaps = [];
const DO = {
  maker: () => {
    makerTaps = [...makerTaps.filter(t => Date.now() - t < 3000), Date.now()];
    if (makerTaps.length >= 7) { makerTaps = []; location.hash = '#/settings/maker'; }
  },
  firstrun: v => act(async () => { await guarded('first-run', {ship: v === 'ship'}, 'POST'); return v === 'ship' ? 'Packed. It restarts and dozes until a touch.' : 'Restarting into the first run…'; }),
  doze: v => act(async () => { await guarded('doze', {wake_after_s: +v}, 'POST'); return +v ? `Dozing. It wakes in ${v} seconds.` : 'Dozing until a touch.'; }),
  copy: v => {
    const t = Object.assign(document.createElement('textarea'), {value: $('#' + v).textContent, readOnly: true});
    t.style.cssText = 'position:fixed;opacity:0'; document.body.append(t); t.select();
    const done = document.execCommand('copy'); t.remove();
    toast(done ? 'Copied.' : 'Select the text and copy it.');
  },
  updcheck: () => act(async () => { S.update = await api('update/check', {}, 'POST'); render(); return S.update.state === 'error' ? S.update.error : S.update.available ? `Version ${S.update.latest.version} is ready.` : 'Up to date.'; }),
  updinstall: () => act(async () => { S.update = await api('update/install', {}, 'POST'); render(); followInstall(); return 'Installing…'; }),
  updseen: v => { store.set('updated_seen', v); render(); },
  upddismiss: v => { store.set('update_dismissed', v); render(); },
  facing: v => patch({sky_facing: v}, v ? `Facing ${POINTS[v]}.` : 'Saved.'),
  rehearse: v => act(async () => { await api('sky/rehearse', {...(S.settings.sky_facing ? {facing: S.settings.sky_facing} : {}), ...(v ? {what: v} : {})}); }, 'Watch the display.'),
  league: v => {
    ui.league = v; ui.teams = null; ui.teamsError = ''; render();
    if (!v) return;
    // A long list, such as college football's, takes ESPN and the device several seconds.
    fetch('/api/games/teams?league=' + encodeURIComponent(v), {signal: AbortSignal.timeout(50000)})
      .then(async r => { const j = await r.json().catch(() => null); if (!r.ok) throw new Error(j?.error?.message ?? 'The device said no.'); return j.teams; })
      .then(teams => { if (ui.league === v) { ui.teams = teams; render(); } })
      .catch(e => { if (ui.league === v) { ui.teamsError = e.name === 'TimeoutError' ? 'ESPN took too long to answer. Try again.' : e.message; render(); } });
  },
  addteam: () => { const id = $('#team')?.value, t = ui.teams?.find(x => x.id === id); if (!t) return;
    patch({games_teams: [...S.settings.games_teams, {league: ui.league, team: id}]}, `Following the ${t.short || t.name}.`); ui.league = null; ui.teams = null; },
  dropteam: v => { const teams = S.settings.games_teams.filter((_, i) => i !== +v); patch({games_teams: teams}, 'Removed.'); },
  stoprehearsal: () => act(async () => { await api('games/rehearse', undefined, 'DELETE'); }, 'Stopped.'),
  reveal: () => act(async () => { const r = await api('games/reveal', {}); await loadGames(); render(); return r.revealed ? 'Showing the score.' : 'Nothing is hidden now.'; }),
  teamcolors: (v, el) => { draft.recipe.team_colors = el.checked; },
  rehearsegame: v => act(async () => { await api('games/rehearse', v === 'away' ? {side: 'away'} : {}); }, 'Watch the display: about three minutes.'),
  manifest: () => patch({update_manifest: $('#manifest').value.trim()}, 'Saved. It checks there now.'),
  wipe: () => act(async () => { await guarded('factory-reset', {}, 'POST'); return 'Erased. It restarts as a new device.'; }),
  feel: v => express({state: v, intensity: +ui.intensity, ...(+ui.hold && {duration_ms: +ui.hold})}).then(render),
  trick: v => express({gesture: v}),
  rest: () => (S.state.focus ? act(() => api('focus', undefined, 'DELETE'), 'Focus time ended.') : express({state: 'neutral'}, 'Resting.')).then(render),
  all: () => { ui.all = !ui.all; render(); },
  wear: v => express({character: v}, `${charName(v)} is on the display.`).then(render),
  welcome: () => { store.set('welcome', 'hidden'); render(); },
  // The lids take 0.7 seconds to slide shut, and the eyes count as closed after that.
  sleepnow: () => act(async () => { await api('sleep', undefined, 'POST'); await sleep(800); }, 'Asleep. Tap the screen or Wake up to open its eyes.').then(render),
  wake: () => act(async () => { await api('sleep', undefined, 'DELETE'); }, 'Awake.').then(render),
  stopshow: () => act(() => api('demo', undefined, 'DELETE'), 'Stopped.').then(render),
  try: v => { ui.try = v; $$('[data-do=try]').forEach(b => b.classList.toggle('on', b.dataset.v === v)); followNow(); },
  startup: v => patch({default_character: v}, `${charName(v)} will show at startup.`),
  soundtest: () => act(async () => { await api('sound', {sound: 'chirp'}); }, 'Chirp!'),
  askdelete: v => sheet(`<h2>Delete ${esc(charName(v))}?</h2><p class="mute">It is removed for everyone, and for every program that uses it. This cannot be undone.</p><div class="row"><button class="danger" data-do="delete" data-v="${esc(v)}">Delete</button><button data-do="close">Keep it</button></div>`),
  delete: v => act(async () => { await api('characters/' + v, undefined, 'DELETE'); delete S.chars[v]; $('#sheet').close(); location.hash = '#/characters'; }, 'Deleted.'),
  close: () => $('#sheet').close(),
  tab: v => { ui.tab = v; render(); },
  part: (v, el) => { draft.recipe.parts[el.dataset.p] = v; draftChanged(); render(); },
  theme: v => { const [bg, eye, feature] = THEMES[v]; Object.assign(draft.recipe.palette, {bg, eye, feature, pupil: bg === '#0b0d10' ? '#0b0d10' : feature, plate: bg}); draftChanged(); render(); },
  sky: (v, el) => { for (const [p, style] of Object.entries(SKY_PARTS)) draft.recipe.parts[p] = el.checked ? style : 'none'; draftChanged(); render(); },
  trysky: v => { ui.sky = v; render(); if (following) api('weather', {condition: v, duration_ms: 60000}).catch(e => toast(e.message)); },
  follow: (v, el) => setFollow(el.checked, el.checked ? 'The display follows what you look at and try. Other programs wait.' : 'Follow is off.'),
  surprise: () => {
    const R = draft.recipe, parts = S.catalog.parts;
    for (const p of Object.keys(LOOKS)) R.parts[p] = pick(parts[p].values.filter(v => p !== 'eye' || v !== 'wide_visor'));
    R.parts.highlight = pick(['on', 'off']);
    const [bg, eye, feature] = pick(Object.values(THEMES));
    Object.assign(R.palette, {bg, eye, feature, plate: bg, pupil: feature === eye ? bg : feature});
    R.layout.eyeScale = +(0.8 + Math.random() * .6).toFixed(2); R.layout.spacing = Math.round(80 + Math.random() * 40);
    R.personality.energy = +(0.3 + Math.random() * 1.1).toFixed(2);
    draftChanged(); render(); tryStage?.gesture('bounce');
  },
  save: () => act(async () => {
    const R = draft.recipe, {schema, id: _, built_in, etag, ...body} = R;
    let id = draft.id;
    if (!id) { id = idFor(R.name); for (let n = 2; S.chars[id]; n++) id = idFor(R.name).slice(0, 29) + '_' + n; }
    try { S.chars[id] = await api('characters/' + id, body, 'PUT', draft.id ? {'If-Match': `"${draft.etag}"`} : {'If-None-Match': '*'}); }
    catch (e) {
      if (e.status !== 412) throw e;
      await loadCharacters(); draft = null; render();
      throw new Error('Someone else changed this character while you were editing. Your changes were not saved; here is their version.');
    }
    loadVocabulary(S.catalog, S.chars);
    if (following) await api('express', {character: id, caller: APP});
    draft = null; location.hash = '#/characters/' + id;
    return 'Saved.';
  }),
  reel: v => {
    const p = {...BASE, ...PRESETS[v]}, all = Object.keys(S.chars);
    if (p.one) p.characters = [pick(all)];
    if (p.random) Object.assign(p, {step_ms: pick([500, 800, 1000, 1500]), shuffle: true, speak: pick([true, false]), gestures: pick([true, false]), captions: pick(['both', 'character', 'expression'])});
    delete p.one; delete p.random;
    Object.assign(demo, p); DO.playreel(v);
  },
  playreel: name => act(async () => {
    const body = reelBody(), r = await api('demo', body);
    return `${typeof name === 'string' ? name : 'Your reel'}: ${r.scenes} faces${body.loop ? ', until you stop it' : `, about ${Math.round(r.seconds)} seconds`}.`;
  }).then(render),
  // All or none: null means all of them.
  every: k => { const all = k === 'characters' ? Object.keys(S.chars) : Object.keys(S.catalog.states); demo[k] = !demo[k] || demo[k].length === all.length ? [] : null; render(); $('details:not(.req)')?.setAttribute('open', ''); },
  choose: (v, el) => { const k = el.dataset.k, all = k === 'characters' ? Object.keys(S.chars) : Object.keys(S.catalog.states); const list = demo[k] ?? [...all]; demo[k] = list.includes(v) ? list.filter(x => x !== v) : [...list, v]; el.classList.toggle('on'); el.setAttribute('aria-pressed', demo[k].includes(v)); },
  minutes: v => { ui.focus = +v; $$('[data-do=minutes]').forEach(b => b.classList.toggle('on', +b.dataset.v === ui.focus)); },
  focus: () => act(() => api('focus', {minutes: ui.focus, ...($('#focuswords').value.trim() && {caption: $('#focuswords').value.trim()})}, 'POST'), `Focus for ${ui.focus} minutes. Go!`),
  tryweather: v => act(async () => {
    const c = S.settings.weather_units === 'c';
    if (v === 'live') await api('weather', undefined, 'DELETE');
    else await api('weather', {condition: v === 'hot' ? 'sunny' : v === 'cold' ? 'cloudy' : v, ...(v === 'hot' && {temperature: c ? 35 : 95}), ...(v === 'cold' && {temperature: c ? -5 : 25}), duration_ms: 60000});
  }, v === 'live' ? 'Back to the live weather.' : `${cap(v)} for a minute.`),
  // The device knows more zone names than some browsers (Asia/Kolkata as well as Asia/Calcutta), so it judges the place's zone.
  place: v => { const p = places[+v]; places = [];
    act(async () => {
      const body = {weather: true, weather_place: p.label, weather_lat: p.lat, weather_lon: p.lon}, tz = 'time_zone' in S.settings && p.zone;
      try { S.settings = await api('settings', tz ? {...body, time_zone: p.zone} : body, 'PATCH'); }
      catch (e) {
        if (!tz || e.field !== 'time_zone') throw e;
        S.settings = await api('settings', body, 'PATCH'); render();
        return `Weather for ${p.label}. Its time zone, ${p.zone}, is new to the device: choose the nearest one below.`;
      }
      render();
      return `Weather${tz ? ' and time' : ''} for ${p.label}.`;
    }); },
  look: () => { $('#look').hidden = true; $('#choose').hidden = false; $('#networks').onchange = () => { $('#otherlabel').hidden = $('#networks').value !== ''; }; listNetworks($('#networks'), S.wifi.network); },
};

/* ---------------- Ideas, and Play's pretend events ---------------- */
// Words in web/ideas.json, fetched when opened, outside the app's budget. Cards needing what the board or firmware lacks are left out.
let ideas = null, charade = '';
const fits = i => (!i.needs || S.info.features?.[i.needs]) && (!i.setting || i.setting in S.settings);
const named = t => esc(t.replaceAll('espbuddy.local', S.settings.name + '.local'));
const ideaCard = i => `<section class="card idea"><h3>${esc(i.title)}</h3><p class="mute small">${esc(i.hook)}</p>
  <div class="row">${i.buttons.map(([l], k) => `<button class="${k ? '' : 'primary'}" data-do="idea" data-v="${i.id}" data-k="${k}">${esc(l)}</button>`).join('')}</div>
  ${i.id === 'charades' && charade ? `<details><summary>Show the answer</summary><b>${cap(charade)}</b></details>` : ''}
  <details><summary>Make it real</summary><div class="tight"><p class="small">${named(i.real)}</p>
  ${i.code ? `<pre id="c-${i.id}">${named(i.code)}</pre><div class="row"><button data-do="copy" data-v="c-${i.id}">Copy</button></div>` : ''}${i.link ? `<a href="${i.link[0]}">${esc(i.link[1])}</a>` : ''}</div></details></section>`;
pages.ideas = () => {
  store.set('ideas', 1);
  if (!ideas) { ideas = 'loading'; fetch('/ideas.json').then(r => r.json()).then(j => { ideas = j; route()[0] === 'ideas' && render(); }, () => { ideas = null; toast("Can't reach the device."); }); }
  return `<div class="stack"><div class="tight"><h1>Ideas</h1><p class="mute">Try one on the display now, then make it real. Each is a web request: Show the request has it, ready for your own script.</p></div>
  ${ideas.groups?.map((g, n) => `<h2>${esc(g.title)}</h2><div class="do">${g.ideas.filter(fits).map(ideaCard).join('')}</div>${request('ideasreq' + n)}`).join('') ?? '<p class="mute">Loading…</p>'}</div>`;
};
const pretend = () => `<h2>Pretend</h2><section class="card"><p class="mute small">The sky and a game show over a program's face, as real ones do, until a tap on the display or Stop. The weather lasts a minute.</p><div class="row">
  ${'sky' in S.settings ? [['', 'Space station'], ['meteors', 'Meteor shower'], ['moon', 'Eclipse of the moon'], ['sun', 'Eclipse of the sun']].map(([v, l]) => `<button data-do="rehearse"${v && ` data-v="${v}"`}>${l}</button>`).join('') : ''}
  ${'games_teams' in S.settings ? '<button data-do="rehearsegame">A recorded game</button>' : ''}
  ${['storm', 'snow', 'rain', 'sunny'].map(v => `<button data-do="ideaweather" data-v="${v}">${cap(v)}</button>`).join('')}<button class="quiet" data-do="stoprehearsal">Stop the rehearsal</button></div>${request('playreq')}</section>`;
Object.assign(DO, {
  idea: (v, el) => {
    const [, what, said] = ideas.groups.flatMap(g => g.ideas).find(i => i.id === v).buttons[el.dataset.k];
    if (what.do) return DO[what.do](what.v);
    toast(said ?? 'Watch the display.');
    act(async () => { for (const s of what) if (s.wait_ms) await sleep(s.wait_ms); else { const r = await api(s.path, s.body.state ? {...s.body, caller: APP} : s.body, s.method); if (s.path === 'settings') S.settings = r; } });
  },
  go: v => { location.hash = v; },
  ideadice: () => { const r = 1 + Math.floor(Math.random() * 20);
    act(() => api('express', {state: r > 19 ? 'excited' : r < 2 ? 'sad' : 'curious', intensity: r > 19 || r < 2 ? 1 : .7, caption: 'd20: ' + r, gesture: 'bounce', duration_ms: 15000, caller: APP}), `You rolled ${r}.`); },
  ideacharade: () => { const state = pick(FEELINGS);
    act(async () => { await api('express', {state, intensity: .9, duration_ms: 30000, caller: APP}); charade = state; render(); }, 'What is it feeling? Guess, then open the answer.'); },
  // Only characters with a sky show the weather.
  ideaweather: v => act(async () => {
    const c = S.chars.buddy_duck_weather ?? sorted(true).find(hasSky), put = !hasSky(S.chars[S.state.character]) && c;
    if (put) await api('express', {character: c.id});
    await api('weather', {condition: v, duration_ms: 60000});
    return (put ? c.name + ' is on, to show the sky. ' : '') + cap(v) + ' for a minute.';
  }),
});

/* conversations between buddies (plans/conversations-plan.md): this page conducts, each buddy only shows faces */
const talk = {buddies: null, scenes: null, chars: true, playing: null, line: 0, missed: {}, stop: false};
const talkUrl = b => b.self ? '' : `http://${b.address || b.name + '.local'}`;
async function loadTalk(fresh) {
  talk.loading = true;
  try {
    const [peers, scenes] = await Promise.all([api('peers' + (fresh ? '?fresh=1' : '')), talk.scenes ?? fetch('/conversations.json').then(r => r.json())]);
    talk.scenes = scenes.scenes;
    const found = [{name: S.settings.name, self: true}, ...peers.peers.map(p => ({name: p.name, address: p.address}))];
    await Promise.all(found.map(async b => { try { b.state = await (await fetch(talkUrl(b) + '/api/state', {signal: AbortSignal.timeout(4000)})).json(); } catch { b.off = true; } }));
    const before = (talk.buddies ?? []).map(b => b.name);  // keep the places already chosen
    talk.buddies = found.sort((a, b) => ((before.indexOf(a.name) + 1) || 99) - ((before.indexOf(b.name) + 1) || 99));
  } catch (e) { toast(e.message); talk.buddies ??= []; }
  talk.loading = false;
  route()[0] === 'play' && render();
}
pages.talk = () => {
  if (!talk.buddies && !talk.loading) loadTalk(true);
  const here = (talk.buddies ?? []).filter(b => !b.off), n = here.length;
  const who = b => b.state ? esc(S.chars[b.state.character]?.name ?? b.state.character) : '';
  const scenes = (talk.scenes ?? []).filter(s => Object.keys(s.parts).length <= Math.max(n, 1));
  const cast = s => Object.entries(s.parts).map(([k, p], i) => `${esc(p.label)} → <b>${here[i] ? esc(here[i].name) : '?'}</b>`).join(' · ');
  return `<div class="stack">${back('play', 'Play')}<div class="tight"><h1>Conversations</h1><p class="mute">Buddies on this network act out a scene, looking at whoever is talking. Place them as the camera sees them, left to right, then press play.</p></div>
  <section class="card"><h2>On stage, left to right</h2>
   ${!talk.buddies ? '<p class="mute">Looking for buddies…</p>' : talk.buddies.map((b, i) => `<div class="row" style="align-items:center"><span style="min-width:10em"><b>${esc(b.name)}</b>${b.self ? ' <span class="pill">This one</span>' : ''}<br><small class="mute">${b.off ? "Can't reach it" : who(b)}</small></span>
    <button data-do="talkmove" data-v="${i}" data-d="-1" ${i === 0 || talk.playing ? 'disabled' : ''} aria-label="Move left">←</button><button data-do="talkmove" data-v="${i}" data-d="1" ${i === talk.buddies.length - 1 || talk.playing ? 'disabled' : ''} aria-label="Move right">→</button></div>`).join('')}
   ${talk.buddies && n < 2 ? '<p class="mute">Only one buddy here. Others on the same Wi-Fi show up by themselves; they need firmware from December 2026 or later.</p>' : ''}
   <div class="row"><button data-do="talkfind" ${talk.loading || talk.playing ? 'disabled' : ''}>Look again</button></div></section>
  <section class="card"><h2>Scenes</h2>
   <label class="switch"><span>Use the scene's characters<small>Each buddy wears its part's character, then goes back to its own.</small></span><input type="checkbox" data-do="talkchars" ${talk.chars ? 'checked' : ''}></label>
   ${talk.playing ? `<p><b>Playing ${esc(talk.playing.title)}</b>, line ${talk.line} of ${talk.playing.lines.length}</p><div class="row"><button class="danger" data-do="talkstop">Stop</button></div>` : ''}
   ${scenes.map(s => `<div class="stack tight" style="padding:.5em 0;border-top:1px solid var(--line, #ddd)"><b>${esc(s.title)}</b><span class="mute">${esc(s.blurb)}</span><small>${cast(s)}</small>
    <div class="row"><button class="primary" data-do="talkplay" data-v="${esc(s.id)}" ${talk.playing || n < Object.keys(s.parts).length ? 'disabled' : ''}>Play</button></div></div>`).join('') || '<p class="mute">Loading…</p>'}
   ${Object.keys(talk.missed).length ? `<p class="mute">Missed lines: ${Object.entries(talk.missed).map(([k, v]) => `${esc(k)} ${v}`).join(', ')}. Is it asleep, in focus time or off the network?</p>` : ''}</section></div>`;
};
async function playTalk(scene) {
  const parts = Object.keys(scene.parts), cast = talk.buddies.filter(b => !b.off).slice(0, parts.length), n = cast.length;
  const at = Object.fromEntries(parts.map((p, i) => [p, n < 2 ? 0 : -1 + 2 * i / (n - 1)]));
  const toward = (from, to) => ({x: Math.max(-1, Math.min(1, (at[to] - at[from]) * .9)), y: 0});
  const send = (p, msg) => { const b = cast[parts.indexOf(p)];
    return fetch(talkUrl(b) + '/api/express', {method: 'POST', headers: {'Content-Type': 'application/json'}, signal: AbortSignal.timeout(3000), body: JSON.stringify({...msg, caller: 'Conversation'})})
      .then(r => { if (!r.ok) throw 0; }).catch(() => { talk.missed[b.name] = (talk.missed[b.name] ?? 0) + 1; }); };
  const before = cast.map(b => b.state), feel = Object.fromEntries(parts.map(p => [p, 'neutral'])), wear = p => talk.chars && scene.parts[p].character ? {character: scene.parts[p].character} : {};
  talk.playing = scene; talk.line = 0; talk.missed = {}; talk.stop = false; render();
  try {
    for (const count of ['3', '2', '1']) {  // the camera is rolling before anyone speaks
      await Promise.all(parts.map(p => send(p, {state: 'neutral', caption: count, gaze: {x: 0, y: 0}, ...wear(p)})));
      await sleep(1000); if (talk.stop) return;
    }
    let last = null;
    for (const line of scene.lines) {
      talk.line++; render();
      const ms = line.ms ?? Math.max(1200, (line.say?.length ?? 0) * 60 + 700), all = line.who === '*', speakers = all ? parts : [line.who];
      for (const p of speakers) if (line.state) feel[p] = line.state;
      for (const [p, f] of Object.entries(line.react ?? {})) feel[p] = f;
      const target = all || line.look === 'camera' ? null : line.to ?? line.look ?? (last && last !== line.who ? last : null);
      const started = Date.now();
      await Promise.all(parts.map(p => speakers.includes(p)
        ? send(p, {state: feel[p], ...(line.say && {caption: line.say, speak: {mode: 'babble', duration_ms: ms - 250}}), ...(line.gesture && {gesture: line.gesture}), gaze: target && target !== p ? toward(p, target) : {x: 0, y: 0}, ...wear(p)})
        : send(p, {state: feel[p], gaze: toward(p, all ? p : line.who), ...wear(p)})));
      if (!all) last = line.who;
      await sleep(Math.max(0, ms - (Date.now() - started))); if (talk.stop) return;
    }
    await sleep(1200);
  } finally {  // everyone goes back to what it showed
    await Promise.all(parts.map((p, i) => before[i] && send(p, {state: before[i].requested_state ?? before[i].state ?? 'neutral', character: before[i].character})));
    talk.playing = null; render();
  }
}
Object.assign(DO, {
  talkfind: () => loadTalk(true),
  talkmove: (v, el) => { const i = +v, j = i + +el.dataset.d, l = talk.buddies; [l[i], l[j]] = [l[j], l[i]]; render(); },
  talkchars: (v, el) => { talk.chars = el.checked; },
  talkplay: id => { const s = talk.scenes.find(x => x.id === id); if (s) playTalk(s); },
  talkstop: () => { talk.stop = true; },
});
addEventListener('hashchange', () => { if (talk.playing && !location.hash.includes('play/talk')) talk.stop = true; });  // leaving stops the scene
Object.assign(DO, SOUND_DO);
document.addEventListener('click', e => {
  const el = e.target.closest('[data-do]');
  if (!el || el.matches('input[type=checkbox]') || el.disabled) return;
  if (el.tagName !== 'A') e.preventDefault();
  DO[el.dataset.do]?.(el.dataset.v, el);
});
document.addEventListener('change', e => {
  const el = e.target, value = el.type === 'checkbox' ? el.checked : el.type === 'time' ? (([h, m]) => h * 60 + m)(el.value.split(':').map(Number)) : el.type === 'number' || el.type === 'range' || (el.tagName === 'SELECT' && el.value !== '' && !isNaN(el.value)) ? +el.value : el.value;
  if (el.matches('input[type=checkbox][data-do]')) return DO[el.dataset.do](el.dataset.v, el);
  if (el.dataset.change) return DO[el.dataset.change](el.value, el);
  if (el.dataset.set) return patch({[el.dataset.set]: value}, 'Saved.');
  if (el.dataset.ui) ui[el.dataset.ui] = value;
  if (el.dataset.demo) demo[el.dataset.demo] = value;
});
document.addEventListener('input', e => {
  const el = e.target;
  if (!el.dataset.draft) return;
  const [section, key] = el.dataset.draft.split('.');
  if (key) draft.recipe[section][key] = el.type === 'range' ? +el.value : el.value; else draft.recipe[section] = el.value;
  draftChanged(el.type === 'color');
});
const sleep = ms => new Promise(done => setTimeout(done, ms));
document.addEventListener('submit', async e => {
  const form = e.target.dataset.form;
  if (!form) return;
  e.preventDefault();
  const data = Object.fromEntries(new FormData(e.target));
  if (form === 'say') act(() => api('express', {caption: (data.caption ?? '').trim(), ...(who().kind !== 'program' && {caller: APP})}), (data.caption ?? '').trim() ? 'On the display.' : 'Words removed.').then(render);
  if (form === 'name') act(async () => {
    S.settings = await api('settings', {name: data.name}, 'PATCH');
    toast(`Saved. Moving to http://${data.name}.local …`);
    await sleep(2500);
    location.href = `http://${data.name}.local/${location.hash}`;
  });
  if (form === 'wifi') {
    const name = $('#networks').value || $('#other').value;
    act(async () => { await guarded('wifi', {name, password: $('#wifipassword').value}, 'PUT'); toast(`Joining ${name}…`); const said = await joined(name); S.wifi = await api('wifi'); render(); return said; });
  }
  if (form === 'password') act(async () => { await guarded('password', {password: $('#newpassword').value}, 'PUT'); $('#pw').value = $('#newpassword').value; $('#newpassword').value = ''; return 'Password changed.'; });
  if (form === 'update') act(async () => {
    const {build} = await upload($('#file').files[0], $('#pw').value, percent => toast(percent < 100 ? `Sending… ${percent}%` : 'Checking the file…'));
    toast('Restarting. This takes about half a minute…');
    const info = await updated();
    if (info.build !== build) throw new Error('The new firmware did not start properly, so the device went back to the one before.');
    location.reload();
    return 'Updated.';
  });
  if (form === 'reset') {
    if ($('#confirm').value !== S.settings.name) return toast(`Type ${S.settings.name} to confirm.`);
    act(async () => { await guarded('factory-reset', {}, 'POST'); return 'Erased. The display shows how to set it up again.'; });
  }
  if (form === 'place') {
    const name = (data.place ?? '').trim();
    if (!name) return;
    try {
      // The search knows some places only as St. and others only as Saint, so both spellings are asked.
      const found = await Promise.all(spellings(name).map(n => fetch(`https://geocoding-api.open-meteo.com/v1/search?count=8&language=en&format=json&name=${encodeURIComponent(n)}`, {signal: AbortSignal.timeout(8000)}).then(r => r.json())));
      const seen = new Set(), all = found.flatMap(f => f.results ?? []).filter(p => { const key = p.id ?? `${p.latitude},${p.longitude}`; return !seen.has(key) && seen.add(key); });
      // A place with exactly the zip code typed first, then places in the browser's country (the US when it does not
      // say), then the best-known. The search matches zip codes loosely, and can find a near one in another country.
      const typed = name.trim().toUpperCase(), zip = p => (p.postcodes ?? []).some(c => c.toUpperCase() === typed) ? 1 : 0;
      const home = (navigator.language.split('-')[1] ?? 'US').toUpperCase(), ours = p => p.country_code === home ? 1 : 0;
      all.sort((p, q) => zip(q) - zip(p) || ours(q) - ours(p) || (q.population ?? 0) - (p.population ?? 0));
      places = all.slice(0, 8).map(p => ({label: [p.name, p.admin1, p.country_code].filter(Boolean).join(', '), lat: +p.latitude.toFixed(4), lon: +p.longitude.toFixed(4), zone: p.timezone ?? ''}));
    } catch (x) { return toast('The place search needs the internet, and it could not be reached.'); }
    if (!places.length) toast(`Nothing called ${name} was found.`);
    render();
  }
});

/* ---------------- start ---------------- */
try { await connect(); }
catch (e) { $('#view').innerHTML = `<div class="stack solo"><h1>Can't reach the device</h1><p class="mute">${esc(e.message)}</p><div class="row"><button onclick="location.reload()">Try again</button></div></div>`; throw e; }
if (document.fonts?.load) await document.fonts.load('700 24px "Chakra Petch"').catch(() => {});
render();
let ticks = 0;
setInterval(() => { if (!document.hidden) refresh(++ticks % 15 === 0); }, 2000);
document.addEventListener('visibilitychange', () => { if (!document.hidden) refresh(true); });
window.appReady = true;
