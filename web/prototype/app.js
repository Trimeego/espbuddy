// The ESP Buddy app, as a clickable prototype (docs/app/design.md).
// It runs on made-up data straight from disk, and on a real device when one answers at /api (see serve.mjs).
// Faces are drawn by ../face.js, the same code the Character Lab uses. Opened from disk, browsers will not load a
// module, so the prototype then loads face.classic.js, a copy made by `serve.mjs --write-mock`.
'use strict';
(async () => {
const APP = 'ESP Buddy app';  // sent as `caller`, so /api/state can say it was a person with the app
const $ = (s, el = document) => el.querySelector(s), $$ = (s, el = document) => [...el.querySelectorAll(s)];
const esc = s => String(s ?? '').replace(/[&<>"']/g, c => `&#${c.charCodeAt()};`);
const clone = o => JSON.parse(JSON.stringify(o));
const cap = s => s[0].toUpperCase() + s.slice(1).replaceAll('_', ' ');
const query = new URLSearchParams(location.search);
const proto = {later: true, ai: false, buddies: false, theme: 'auto', welcome: true, ...JSON.parse(sessionStorage.proto ?? '{}')};
const keep = () => { sessionStorage.proto = JSON.stringify(proto); };

/* ---------------- the made-up device ---------------- */
const now = () => Date.now();
const SKIES = {sunny: {}, cloudy: {clouds: .6}, wind: {clouds: .4, wind: .8}, rain: {clouds: .9, rain: .7, wind: .2}, storm: {clouds: 1, rain: 1, wind: .7, storm: true},
  snow: {clouds: .8, snow: .8}, fog: {fog: .8, clouds: .2}, night: {day: false, sun: .35}};
const skyOf = (condition, temperature, unit = 'F') => ({day: true, sun: .42, clouds: 0, wind: 0, fog: 0, rain: 0, snow: 0, storm: false, temperature, unit, ...SKIES[condition]});
const M = {
  info: {name: 'buddy', firmware: '1.0.0', build: 'prototype', on_trial: false, api: 1, uptime_s: 86400, features: {touch: true}, limits: {request_bytes: 8192, saved_characters: 100}, saved_characters: 2, storage_ok: true, free_memory: 62000, least_free_memory: 33700},
  settings: {name: 'buddy', default_character: 'buddy_duck_weather', orientation: 180, brightness: 80, idle_minutes: 15, weather: true, weather_place: 'Paris, Île-de-France, FR', time_zone: 'Europe/Paris', weather_units: 'f',
    weather_reactions: true, weather_lat: 48.8534, weather_lon: 2.3488, weather_hot: 85, weather_cold: 40, weather_windy: 20},
  wifi: {network: 'Home Wi-Fi', joining: '', problem: '', password_set: true},
  chars: Object.fromEntries(window.MOCK.characters.map(c => [c.id, c])),
  face: {character: 'buddy_duck_weather', state: 'neutral', requested: 'neutral', intensity: .7, caption: '', caller: '', since: now(), message: now() - 3600e3, asleep: false, demo: 0, until: 0, then: 'neutral'},
  wx: {condition: 'sunny', temperature: 72, summary: 'Sunny, 72°F', manual: 0, read: now() - 400e3},
};
const WX = ['sun', 'moon', 'cloud', 'fog', 'wind', 'rain', 'snow', 'lightning', 'readout'];
const hasSky = R => !!R && WX.some(p => R.parts[p] && R.parts[p] !== 'none');
const refuse = (status, message, field) => Object.assign(new Error(message), {status, field});
function mockConditions() {
  const w = M.wx, f = M.settings.weather_units === 'c' ? w.temperature * 9 / 5 + 32 : w.temperature;
  const hot = M.settings.weather_units === 'c' ? M.settings.weather_hot * 9 / 5 + 32 : M.settings.weather_hot, cold = M.settings.weather_units === 'c' ? M.settings.weather_cold * 9 / 5 + 32 : M.settings.weather_cold;
  return [w.condition, ...(f >= hot ? ['hot'] : f <= cold ? ['cold'] : [])];
}
function mockWeather() {
  const s = M.settings, known = s.weather || M.wx.manual > now(), R = M.chars[M.face.character], f = M.face;
  const resting = f.state === 'neutral' && !f.caption && !f.asleep && !f.demo;
  const reacting = known && hasSky(R) && resting && (s.weather_reactions || M.wx.manual > now());
  return {enabled: s.weather, place: s.weather_place, age_s: known ? Math.round((now() - M.wx.read) / 1000) : -1, summary: known ? M.wx.summary : '', error: known ? '' : s.weather_place ? 'Live weather is off' : 'No place chosen',
    known, manual_ms: Math.max(0, M.wx.manual - now()), reacting, conditions: known ? mockConditions() : [],
    sky: known ? skyOf(M.wx.condition, M.wx.temperature, s.weather_units.toUpperCase()) : null};
}
function mockState() {
  const f = M.face, w = mockWeather();
  if (f.until && now() > f.until) Object.assign(f, {state: f.then, requested: f.then, until: 0, caption: '', since: now()});
  if (f.demo && now() > f.demo) f.demo = 0;
  let state = f.state, intensity = f.intensity, character = f.character;
  if (f.demo) { const ids = Object.keys(M.chars), all = Object.keys(S.catalog.states), i = Math.floor(now() / 1500); character = ids[i % ids.length]; state = all[i % all.length]; intensity = .9; }
  else if (w.reacting) { const r = {...S.catalog.defaults.weather[w.conditions[0]], ...M.chars[character].weather?.[w.conditions[0]]}; if (r.state) { state = r.state; intensity = r.intensity ?? .5; } }
  return {character, state, requested_state: f.requested, intensity, caption: f.demo ? cap(state) : f.caption, caller: f.caller, state_ms: now() - f.since, last_message_ms: now() - f.message, asleep: f.asleep, demo: !!f.demo,
    weather: w.known ? {conditions: w.conditions, reacting: w.reacting} : null};
}
function alias(word) {
  const states = S.catalog.states;
  if (states[word]) return {state: word};
  for (const [k, s] of Object.entries(states)) if (word in s.aliases) return {state: k, intensity: s.aliases[word] ?? undefined};
  return null;
}
async function mock(path, body, method) {
  await new Promise(done => setTimeout(done, 60));
  const [name, id] = path.split('?')[0].split('/'), f = M.face;
  if (method === 'GET') {
    if (name === 'state') return mockState();
    if (name === 'weather') return mockWeather();
    if (name === 'characters') return id ? M.chars[id] ?? Promise.reject(refuse(404, 'There is no such character.')) : {characters: Object.values(M.chars)};
    if (name === 'catalog') return {...window.MOCK.catalog, characters: Object.values(M.chars).map(({id, name, blurb, built_in}) => ({id, name, blurb, built_in}))};
    return clone(M[name]);
  }
  if (name === 'express') {
    f.demo = 0; f.message = now();
    if (body.character) { if (!M.chars[body.character]) throw refuse(422, 'is not a character', 'character'); f.character = body.character; }
    if (body.state) {
      const a = alias(body.state);
      if (!a) throw refuse(422, 'is not a state or alias; GET /api/catalog lists them', 'state');
      Object.assign(f, {state: a.state, requested: body.state, intensity: body.intensity ?? a.intensity ?? .7, caption: body.caption ?? '', caller: body.caller ?? '', since: now(), asleep: false,
        until: body.duration_ms ? now() + body.duration_ms : 0, then: body.then ?? 'neutral'});
    } else { f.asleep = false; for (const k of ['caption', 'intensity', 'caller']) if (k in body) f[k] = body[k]; }
    return {...mockState(), warnings: []};
  }
  if (name === 'settings') {
    if ('name' in body && !/^[a-z0-9]([a-z0-9-]*[a-z0-9])?$/.test(body.name)) throw refuse(422, 'Use lowercase letters, digits and hyphens.', 'name');
    Object.assign(M.settings, body); M.info.name = M.settings.name;
    return clone(M.settings);
  }
  if (name === 'demo') { if (method === 'DELETE') { f.demo = 0; return null; } const scenes = Math.max(Object.keys(M.chars).length, 21), seconds = scenes * (body?.step_ms ?? 1000) / 1000; f.demo = now() + (body?.loop ? 3600e3 : seconds * 1000); return {scenes, seconds, warnings: []}; }
  if (name === 'weather') {
    if (method === 'DELETE') { Object.assign(M.wx, {manual: 0, condition: 'sunny', temperature: 72, summary: 'Sunny, 72°F'}); return null; }
    Object.assign(M.wx, {condition: body.condition, temperature: body.temperature ?? 70, manual: now() + (body.duration_ms ?? 600e3)});
    return mockWeather();
  }
  if (name === 'characters') {
    if (method === 'DELETE') { delete M.chars[id]; return null; }
    M.chars[id] = {schema: 1, id, built_in: false, etag: String(now()), blurb: '', ...body};
    return M.chars[id];
  }
  return {};  // Wi-Fi, password, update and reset do nothing in the prototype
}

/* ---------------- talking to a device ---------------- */
const S = {live: false, catalog: window.MOCK.catalog, chars: {}, settings: null, info: null, wifi: null, state: null, weather: null, last: null};
async function real(path, body, method) {
  let r;
  try { r = await fetch('/api/' + path, {method, signal: AbortSignal.timeout(8000), body: body && JSON.stringify(body), headers: body ? {'Content-Type': 'application/json'} : {}}); }
  catch (e) { throw new Error("Can't reach the device."); }
  const reply = r.status === 204 ? null : await r.json();
  if (!r.ok) throw Object.assign(new Error(reply?.error?.message ?? 'The device said no.'), {status: r.status, field: reply?.error?.field});
  return reply;
}
// Character saves, Wi-Fi, password, update and reset stay made-up even with a real device: a prototype should not be able to break one.
const PRETEND = /^(characters\/|wifi|password|update|factory-reset)/;
async function api(path, body, method = body ? 'POST' : 'GET') {
  if (method !== 'GET') S.last = {path, body, method};
  return S.live && !(method !== 'GET' && PRETEND.test(path)) ? real(path, body, method) : mock(path, body, method);
}
const curl = ({path, body, method}) => `curl ${method === 'POST' && body ? '' : `-X ${method} `}${body ? `--json '${JSON.stringify(body).replaceAll("'", "'\\''")}' ` : ''}http://${S.settings?.name ?? 'espbuddy'}.local/api/${path}`;

async function connect() {
  S.live = false;
  // Only when asked, with ?live or the Connect box, so a plain static server is not asked for /api.
  if (location.protocol.startsWith('http') && (query.has('live') || sessionStorage.live)) try {
    const r = await fetch('/api/info', {signal: AbortSignal.timeout(2500)});
    S.live = r.ok && 'build' in await r.json();
  } catch (e) { /* no device behind this server */ }
  const [info, settings, wifi, catalog, all] = await Promise.all([api('info'), api('settings'), api('wifi'), api('catalog'), api('characters?full=1')]);
  Object.assign(S, {info, settings, wifi, catalog, chars: Object.fromEntries(all.characters.map(c => [c.id, c]))});
  if (S.live) Object.assign(M.chars, clone(S.chars));  // pretend saves start from the real ones
  F?.loadVocabulary(S.catalog, S.chars);
  await refresh(true);
}
async function refresh(weatherToo) {
  try {
    const [state, weather] = await Promise.all([api('state'), weatherToo || !S.weather ? api('weather') : S.weather]);
    const before = S.state && who();
    Object.assign(S, {state, weather, lost: false});
    if (!S.chars[state.character]) try { S.chars[state.character] = await api('characters/' + state.character); } catch (e) { /* deleted while showing */ }
    const after = who();
    if (before?.kind === 'you' && after.kind === 'program') toast(`${after.name} took the display.`);
    if (before && (before.character !== after.character || before.kind !== after.kind) && !document.activeElement?.matches('input,textarea,select')) render();
  } catch (e) { S.lost = true; }
  paintStatus();
}

/* ---------------- who is using the display ---------------- */
const ago = ms => ms < 5000 ? 'just now' : ms < 90e3 ? `${Math.round(ms / 1000)} seconds ago` : ms < 5400e3 ? `${Math.round(ms / 60e3)} minutes ago` : `${Math.round(ms / 3600e3)} hours ago`;
const WEATHER_WORD = {storm: 'the storm', snow: 'the snow', rain: 'the rain', fog: 'the fog', wind: 'the wind', sunny: 'the sunshine', cloudy: 'the clouds', night: 'the night', hot: 'the heat', cold: 'the cold'};
// Built only from what GET /api/state says today. design.md lists what it cannot tell apart.
function who() {
  const s = S.state, c = S.chars[s.character], name = c?.name ?? s.character, base = {character: s.character, face: name};
  if (S.lost) return {...base, kind: 'lost', title: "Can't reach " + S.settings.name, detail: 'Is it plugged in, and are you on the same Wi-Fi?'};
  if (s.demo) return {...base, kind: 'show', title: 'A show is playing', detail: 'The demo reel is on the display.', act: ['stopshow', 'Stop the show']};
  if (s.asleep) return {...base, kind: 'asleep', title: `${name} is asleep`, detail: 'Pick a feeling to wake it. If the screen stays dark, someone closed its eyes: tap the screen.'};
  // As lib/director does it: the display is free while the face is neutral with no words under it, whoever asked last.
  // `caller` stays after a timed face ends, so it cannot say this by itself.
  if (s.weather?.reacting) return {...base, kind: 'weather', title: `${name} is watching ${WEATHER_WORD[s.weather.conditions[0]] ?? 'the weather'}`, detail: `Nobody is using the display, so it reacts to the weather${s.weather.conditions[1] ? ` and ${WEATHER_WORD[s.weather.conditions[1]]}` : ''}.`};
  if (s.state === 'neutral' && !s.caption) return {...base, kind: 'rest', title: `${name} is resting`, detail: s.caller && s.caller !== APP ? `Nobody is using the display. ${s.caller} was last, ${ago(s.last_message_ms)}.` : 'Nobody is using the display.'};
  const showing = `${s.state === 'neutral' ? 'words' : s.requested_state}${s.caption ? `, “${s.caption}”` : ''}`;
  if (s.caller === APP) return {...base, kind: 'you', title: s.state === 'neutral' ? `${name} is showing your words` : `${name} feels ${s.state}`, detail: `Chosen in this app · ${ago(s.last_message_ms)}`, act: ['rest', 'Let it rest']};
  if (s.caller) return {...base, kind: 'program', name: s.caller, title: `${s.caller} is using the display`, detail: `Showing ${showing} · ${ago(s.last_message_ms)}`};
  return {...base, kind: 'program', name: 'A program', title: 'A program is using the display', detail: `Showing ${showing} · ${ago(s.last_message_ms)}. It did not give its name.`};
}
function paintStatus() {
  if (!S.state) return;
  const w = who();
  $('#buddyname').textContent = S.settings.name;
  $('#dot').classList.toggle('off', !!S.lost);
  const box = $('#status');
  if (box) {
    const html = `<span class="pill ${w.kind === 'program' ? 'warn' : ''}">${{program: 'In use by a program', you: 'Your choice', weather: 'Weather', show: 'Show', asleep: 'Asleep', rest: 'Free', lost: 'Not connected'}[w.kind]}</span>
      <h1>${esc(w.title)}</h1><p class="mute">${esc(w.detail)}</p>${w.act ? `<div class="row"><button data-do="${w.act[0]}">${w.act[1]}</button></div>` : ''}`;
    if (box.dataset.was !== html) { box.innerHTML = html; box.dataset.was = html; }  // keeps focus, and screen readers quiet
    $('#bz')?.classList.toggle('dim', w.kind === 'asleep');
    const hint = $('#busy');
    if (hint) { hint.hidden = w.kind !== 'program'; hint.textContent = `${w.name} is using the display. Your choice shows straight away, and ${w.name} takes over again with its next message.`; }
  }
  const strip = $('#now');
  const line = `<b>${esc(w.title)}</b><small>${esc(w.kind === 'program' ? w.detail : S.settings.name + '.local')}</small>`;
  if (!strip.hidden && $('span', strip).innerHTML !== line) $('span', strip).innerHTML = line;
}

/* ---------------- faces ---------------- */
let F = null;
try { F = await import('../face.js'); }
catch (e) {  // opened from disk, where browsers refuse modules: use the copy that serve.mjs --write-mock makes
  await new Promise(done => { const t = document.createElement('script'); t.src = 'face.classic.js'; t.onload = t.onerror = done; document.head.append(t); });
  F = window.FACE ?? null;
}
const dpr = Math.min(2, window.devicePixelRatio || 1);
// A stand-in when face.js cannot load: the character's colors and two eyes.
function simple(c, size, R) {
  const p = R.palette, L = R.layout, k = size / 480;
  c.setTransform(k, 0, 0, k, 0, 0); c.fillStyle = p.bg; c.fillRect(0, 0, 480, 480);
  if (R.parts.plate === 'round') { c.fillStyle = p.plate; c.beginPath(); c.arc(240, 240, 226, 0, 7); c.fill(); }
  c.fillStyle = p.eye;
  for (const side of L.mono ? [0] : [-1, 1]) { c.beginPath(); c.roundRect(240 + L.faceX + side * L.spacing * L.faceScale - 36, 240 + L.faceY + L.eyeY * L.faceScale - 56, 72, 112, 30); c.fill(); }
  if (R.parts.mouth !== 'none') { c.fillStyle = R.parts.mouth === 'beak' ? p.beak : p.feature; c.beginPath(); c.roundRect(240 + L.faceX - 44, 240 + L.faceY + L.mouthY * L.faceScale - 10, 88, 22, 11); c.fill(); }
}
function fit(cv) { const size = Math.round((cv.clientWidth || 120) * dpr); if (cv.width !== size) { cv.width = size; cv.height = size; } return size; }
function still(cv, R, state = 'neutral', intensity = .7, sky = null) {
  const size = fit(cv), c = cv.getContext('2d');
  if (!R) return;
  if (!F) return simple(c, size, R);
  F.drawFace(c, size, R, F.targetsFor(F.ST[state] ? state : 'neutral', intensity, R), 1.3, {sky: hasSky(R) ? sky ?? skyOf('sunny', 72) : null});
}
// Draws every <canvas data-face> on the page once. data-part and data-value try one part on the character.
function paint() {
  for (const cv of $$('canvas[data-face]')) {
    let R = cv.dataset.face === '@draft' ? draft?.recipe : S.chars[cv.dataset.face];
    if (R && cv.dataset.part) { R = clone(R); R.parts[cv.dataset.part] = cv.dataset.value; }
    still(cv, R, cv.dataset.state, +(cv.dataset.intensity ?? .7), cv.dataset.sky ? skyOf(cv.dataset.sky, 72) : null);
  }
}
// A moving face. `get` returns {R, state, intensity, caption, sky, talk} each frame. Stops when the canvas leaves the page.
function animate(cv, get) {
  const c = cv.getContext('2d'), gestures = [], a = {blinkNext: 2, blinkAt: -1, sacAt: 1, sx: 0, sy: 0, cx: 0, cy: 0, talkAt: 0, tv: 0, ctv: 0};
  let cur = null, last = performance.now() / 1000;
  function frame(ms) {
    if (!cv.isConnected) return;
    const t = ms / 1000, dt = Math.min(.05, Math.max(0, t - last)), v = get(), R = v.R, size = fit(cv);
    last = t;
    if (R && !F) simple(c, size, R);
    else if (R) {
      const state = F.ST[v.state] ? v.state : 'neutral', T = F.targetsFor(state, v.intensity ?? .7, R), p = R.personality, ease = 1 - Math.exp(-dt * (3 + p.snappiness * 16));
      cur ??= {...F.NEUTRAL};
      for (const k in F.NEUTRAL) cur[k] += (T[k] - cur[k]) * ease;
      const P = {...cur, _glyph: T._glyph, _fx: T._fx, blink: 0, winkL: 0};
      F.applyMotion(P, F.ST[state].m, T._eff, p.energy, t);
      P.headY += Math.sin(t * .35 * F.TAU) * 2.5;
      if (!F.ST[state].noBlink && p.blinkRate > 0) {
        if (t > a.blinkNext) { a.blinkAt = t; a.blinkNext = t + (3 + Math.random() * 2.5) / p.blinkRate; }
        const b = (t - a.blinkAt) / .13; if (b >= 0 && b <= 1) P.blink = Math.sin(b * Math.PI);
      }
      if (p.restless > 0) {
        if (t > a.sacAt) { a.sx = (Math.random() - .5) * .3; a.sy = (Math.random() - .5) * .2; a.sacAt = t + (1.2 + Math.random() * 2.3) / (.3 + p.restless); }
        a.cx += (a.sx - a.cx) * Math.min(1, dt * 18); a.cy += (a.sy - a.cy) * Math.min(1, dt * 18);
        P.gazeX += a.cx * p.restless; P.gazeY += a.cy * p.restless;
      }
      for (let i = gestures.length - 1; i >= 0; i--) { const g = gestures[i], at = (t - g.start) / g.seconds; if (at >= 1) gestures.splice(i, 1); else if (at >= 0) F.applyGesture(P, g.name, at); }
      if (v.talk) { if (t > a.talkAt) { a.tv = Math.random() < .18 ? 0 : .15 + Math.random() * .6; a.talkAt = t + .07 + Math.random() * .08; } a.ctv += (a.tv - a.ctv) * Math.min(1, dt * 25); P.mouthOpen += a.ctv; }
      for (const [k, lo, hi] of [['gazeX', -1, 1], ['gazeY', -1, 1], ['lidTop', 0, 1], ['mouthOpen', 0, 1]]) P[k] = F.clamp(P[k], lo, hi);
      F.drawFace(c, size, R, P, t, {sky: hasSky(R) ? v.sky : null});
      F.drawCaption(c, size, R, v.caption);
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
  return {gesture: name => gestures.push({name, start: performance.now() / 1000, seconds: (S.catalog.gestures[name] ?? 800) / 1000})};
}
// What the display shows now, as closely as /api/state lets a page copy it.
const mirror = () => { const s = S.state; return {R: S.chars[s.character], state: s.asleep ? 'sleeping' : s.state, intensity: s.intensity, caption: s.asleep ? '' : s.caption, sky: S.weather?.sky}; };

/* ---------------- small helpers for pages ---------------- */
const ICON = {
  home: '<path d="M4 11l8-7 8 7v8a1 1 0 0 1-1 1h-4v-6h-6v6H5a1 1 0 0 1-1-1z"/>',
  faces: '<rect x="3" y="3" width="18" height="18" rx="5"/><path d="M8.5 9v3M15.5 9v3M8.5 16c2 1.6 5 1.6 7 0"/>',
  play: '<path d="M12 3l2.4 5.6L20 9.3l-4.2 3.9 1.2 5.8-5-3-5 3 1.2-5.8L4 9.300l5.6-.7z"/>',
  settings: '<path d="M4 7h10M18 7h2M4 17h2M10 17h10"/><circle cx="16" cy="7" r="2"/><circle cx="8" cy="17" r="2"/>',
  go: '<path d="M9 6l6 6-6 6"/>', back: '<path d="M15 6l-6 6 6 6"/>', plus: '<path d="M12 5v14M5 12h14"/>',
  sun: '<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.5 1.500M17.5 17.500L19 19M5 19l1.5-1.500M17.5 6.500L19 5"/>',
  screen: '<rect x="4" y="4" width="16" height="16" rx="3"/><path d="M9 20v1M15 20v1"/>', tag: '<path d="M4 4h8l8 8-8 8-8-8z"/><circle cx="8.5" cy="8.5" r="1"/>',
  lock: '<rect x="5" y="11" width="14" height="9" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/>', moon: '<path d="M20 14A8 8 0 1 1 10 4a6.5 6.5 0 0 0 10 10z"/>',
  spark: '<path d="M12 3v6M12 15v6M3 12h6M15 12h6"/>', two: '<rect x="3" y="7" width="8" height="10" rx="2"/><rect x="13" y="7" width="8" height="10" rx="2"/>',
  book: '<path d="M5 4h11a3 3 0 0 1 3 3v13H8a3 3 0 0 1-3-3zM9 4v16"/>', code: '<path d="M8 7l-5 5 5 5M16 7l5 5-5 5"/>', info: '<circle cx="12" cy="12" r="9"/><path d="M12 11v6M12 7.500v.5"/>',
};
const icon = n => `<svg viewBox="0 0 24 24" aria-hidden="true">${ICON[n]}</svg>`;
const back = (to, label) => `<a class="back" href="#/${to}">${icon('back')}${label}</a>`;
const laterPill = '<span class="pill later">Later</span>';
const needs = text => `<p class="needs"><b>Not built yet.</b> Needs: ${text}</p>`;
const request = id => `<details class="req" id="${id}"><summary>${icon('code')} Show the request</summary><pre>Do something first. The request this app sent appears here, ready to paste into a program.</pre></details>`;
const face = (id, more = '') => `<canvas data-face="${esc(id)}" ${more}></canvas>`;
const option = (value, label, selected) => `<option value="${esc(value)}"${String(value) === String(selected) ? ' selected' : ''}>${esc(label)}</option>`;
let toastTimer;
function toast(text) { const t = $('#toast'); t.textContent = text; t.classList.add('show'); clearTimeout(toastTimer); toastTimer = setTimeout(() => t.classList.remove('show'), 3200); }
function sheet(html) { const d = $('#sheet'); d.innerHTML = `<div class="in">${html}</div>`; if (!d.open) d.showModal(); paint(); }
$('#sheet').addEventListener('click', e => { if (e.target.id === 'sheet') e.target.close(); });
// Runs a request, says what happened, and refreshes what is on the display.
async function act(run, done) {
  try { await run(); if (done) toast(done); await refresh(true); for (const d of $$('details.req pre')) if (S.last) d.textContent = curl(S.last); }
  catch (e) { toast(e.field ? `${cap(e.field)}: ${e.message}` : e.message); }
}
const express = (message, done) => act(() => api('express', {...message, ...(message.state && {caller: APP})}), done);

/* ---------------- pages ---------------- */
const FEELINGS = ['happy', 'excited', 'love', 'curious', 'thinking', 'surprised', 'smug', 'sleepy', 'sad', 'angry'];
const TRICKS = ['wink', 'nod', 'shake', 'bounce', 'eyeroll', 'sigh'];
const ui = {intensity: .7, hold: 60000, all: false, tab: 'face', try: 'neutral', sky: 'sunny'};
const charName = id => S.chars[id]?.name ?? id;
const sorted = builtIn => Object.values(S.chars).filter(c => !!c.built_in === builtIn);

const pages = {};
pages.home = () => {
  const s = S.state, w = S.weather, R = S.chars[s.character], set = S.settings;
  const steps = [['Meet the cast', '#/characters', !!sessionStorage.met], ['Tell it where you live, for the weather', '#/settings/weather', !!set.weather_place], ['Make a character of your own', '#/characters/new', sorted(false).length > 0]];
  return `<div class="home">
  <section class="hero" aria-label="On the display now">
   <div class="bezel" id="bz"><canvas id="live" aria-label="A copy of the face on the display"></canvas></div>
   <div class="status" id="status" aria-live="polite"></div>
   <p class="mute small" style="text-align:center">A copy drawn here. The display itself is the real thing.</p>
  </section>
  <div class="stack">
   ${proto.welcome ? `<section class="card" style="border-color:var(--acc)"><div class="head"><h2>Hello! This is ${esc(set.name)}.</h2><button class="quiet" data-do="welcome">Hide</button></div>
    <p>It shows a face, and anything on your Wi-Fi can change how it feels. Three things to try:</p>
    <ul class="checks">${steps.map(([label, to, done], i) => `<li class="${done ? 'done' : ''}"><i>${done ? '✓' : ''}</i><a href="${to}">${label}</a></li>`).join('')}</ul></section>` : ''}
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
    ${w.known ? `<p><b>${esc(w.summary || cap(w.conditions[0]))}</b> <span class="mute">· ${esc(w.place || 'trying it out')}</span></p>
      <p class="mute small">${hasSky(R) ? (w.reacting ? `${esc(R.name)} shows this sky and reacts to it.` : `${esc(R.name)} shows this sky.`) : `${esc(R?.name)} has no sky. Try <a href="#/characters/buddy_duck_weather">Buddy the Weather Duck</a>.`}</p>`
     : `<p class="mute">${set.weather_place ? esc(w.error || 'Waiting for the first reading.') : 'Some characters can show the sky outside and react to it. Tell Buddy where you live to turn it on.'}</p>`}
   </section>
   <section class="card later"><div class="head"><h2>When nobody is using the display</h2>${laterPill}</div>
    <div class="row"><button class="chip on" disabled>Agent mode</button><button class="chip" disabled>Buddy mode</button></div>
    <p class="mute small">Agent mode waits quietly for programs. Buddy mode gives it a day of its own. Programs can use the display in both. <a href="#/play/buddy">See Buddy mode</a></p>
   </section>
   <section class="card later"><div class="head"><h2>Leave a note</h2>${laterPill}</div>
    <p class="mute small">Seal a note from your phone. Buddy holds the envelope until someone taps it open. <a href="#/play/note">See love notes</a></p>
   </section>
  </div></div>`;
};

pages.characters = () => {
  sessionStorage.met = 1;
  const s = S.state, tile = c => `<a class="tile ${c.id === s.character ? 'on' : ''}" href="#/characters/${esc(c.id)}">${face(c.id)}<b>${esc(c.name)}</b>
    <small>${[c.id === s.character && 'On the display', c.id === S.settings.default_character && 'Shown at startup', hasSky(c) && 'Shows the sky'].filter(Boolean).join(' · ') || esc(c.blurb)}</small></a>`;
  return `<div class="stack"><div class="tight"><h1>Characters</h1><p class="mute">Pick who is on the display, or make your own. Every character can show every feeling.</p></div>
   <h2>Yours</h2>
   <div class="grid"><a class="tile new" href="#/characters/new">${icon('plus')}<b>Make a new one</b><small>Start from any character</small></a>${sorted(false).map(tile).join('')}</div>
   <h2>Built in</h2><div class="grid">${sorted(true).map(tile).join('')}</div>
   <section class="card later"><div class="head"><h2>Eggs</h2>${laterPill}</div><p class="mute small">Two characters make an egg. It hatches into a mix of both, with a surprise or two.</p>
    ${needs('saved “life” data on the device, and <code>POST /api/eggs</code>. See docs/ideas, idea 23.')}</section></div>`;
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
    <section class="card"><h2>Try a feeling</h2><p class="mute small">Only here, not on the display.</p>
     <div class="row">${['neutral', ...FEELINGS].map(k => `<button class="chip ${ui.try === k ? 'on' : ''}" data-do="try" data-v="${k}">${cap(k)}</button>`).join('')}</div></section>
    <section class="card"><label class="switch"><span>Show at startup<small>The face ${esc(S.settings.name)} wakes up with.</small></span><input type="checkbox" data-do="startup" data-v="${esc(id)}" ${starts ? 'checked disabled' : ''}></label>
     ${c.built_in ? '' : `<div class="row"><button class="danger" data-do="askdelete" data-v="${esc(id)}">Delete</button></div>`}</section>
   </div></div></div>`;
};

/* ---- the simple editor ---- */
let draft = null;
const LOOKS = {eye: 'Eyes', pupil: 'Pupils', brow: 'Eyebrows', mouth: 'Mouth', cheeks: 'Cheeks'};
const COLOURS = {bg: 'Background', eye: 'Eyes', pupil: 'Pupils', iris: 'Iris', feature: 'Brows and mouth', beak: 'Beak', blush: 'Blush', plate: 'Plate'};
const THEMES = {Night: ['#0b0d10', '#3ee6c4', '#3ee6c4'], Paper: ['#fff3e3', '#2b2622', '#2b2622'], Candy: ['#ffd8e2', '#ffffff', '#b0305c'], Mint: ['#d9f2b4', '#ffffff', '#17320f'], Sunset: ['#2a1633', '#ffb347', '#ff7a59'], Sky: ['#bfe3f7', '#16302b', '#16302b']};
const FEEL = {energy: ['How much it moves', 'Calm', 'Bouncy'], snappiness: ['How fast it changes', 'Slow', 'Snappy'], expressiveness: ['How big its feelings are', 'Subtle', 'Dramatic'], blinkRate: ['Blinking', 'Never', 'A lot'], restless: ['Looking around', 'Steady', 'Curious']};
const SKY_PARTS = {sun: 'rays', moon: 'crescent', cloud: 'puffy', fog: 'bands', wind: 'streams', rain: 'drops', snow: 'flakes', lightning: 'bolt', readout: 'in_icon'};
const pick = list => list[Math.floor(Math.random() * list.length)];
const idFor = name => (name.toLowerCase().replace(/[^a-z0-9]+/g, '_').replace(/^_+|_+$/g, '').slice(0, 32) || 'my_character');
function startDraft(id) {
  const from = S.chars[id] ?? S.chars[S.state.character];
  if (draft?.from === id) return;
  const mine = S.chars[id] && !from.built_in;
  draft = {from: id, id: mine ? id : null, recipe: {...clone(from), name: mine ? from.name : id === 'new' ? 'My character' : 'My ' + from.name, blurb: mine ? from.blurb : ''}, changed: false, follow: false};
}
pages.edit = id => {
  startDraft(id);
  const R = draft.recipe, parts = S.catalog.parts, sky = hasSky(R);
  const tab = {
    face: () => Object.entries(LOOKS).map(([p, label]) => `<h3>${label}</h3><div class="opts">${parts[p].values.map(v => `<button class="tile ${R.parts[p] === v ? 'on' : ''}" data-do="part" data-p="${p}" data-v="${v}" aria-pressed="${R.parts[p] === v}">${face('@draft', `data-part="${p}" data-value="${v}"`)}<b>${cap(v)}</b></button>`).join('')}</div>`).join('')
      + `<h3>Size</h3><div class="two"><label>Eye size<input type="range" min="0.5" max="1.8" step="0.01" value="${R.layout.eyeScale}" data-draft="layout.eyeScale"></label><label>Eyes apart<input type="range" min="40" max="170" step="1" value="${R.layout.spacing}" data-draft="layout.spacing"></label></div>`,
    colors: () => `<h3>Quick colors</h3><div class="row">${Object.entries(THEMES).map(([n, [bg, eye]]) => `<button class="chip" data-do="theme" data-v="${n}"><i class="dot" style="background:${bg};outline:3px solid ${eye};outline-offset:-5px;width:22px;height:22px"></i>${n}</button>`).join('')}</div>
      <h3>Each color</h3><div class="two">${Object.entries(COLOURS).filter(([k]) => (k !== 'beak' || R.parts.mouth === 'beak') && (k !== 'plate' || R.parts.plate !== 'none') && (k !== 'iris' || R.parts.pupil === 'iris')).map(([k, label]) => `<label>${label}<input type="color" value="${R.palette[k]}" data-draft="palette.${k}"></label>`).join('')}</div>`,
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
     <label class="switch"><span>Show changes on the display as I go<small>Nothing is saved until you press Save.</small></span><input type="checkbox" data-do="follow" ${draft.follow ? 'checked' : ''}></label></section>
    <p class="mute small">Want every dial? The <a href="../lab.html">Character Lab</a> (which needs a device) has placement, sky styles, weather reactions, import and export, and the request for each change.</p>
   </div></div></div>`;
};
let followTimer;
function draftChanged(repaint) {
  draft.changed = true;
  if (repaint) paint();
  if (!draft.follow) return;
  clearTimeout(followTimer);
  const {parts, layout, palette, personality} = draft.recipe, base = S.chars[draft.from] ? draft.from : S.state.character;
  followTimer = setTimeout(() => api('express', {character: base, overrides: {parts, layout, palette, personality}}).catch(e => toast(e.message)), 250);
}

/* ---- play ---- */
const PRESETS = {Highlights: {}, 'Meet the cast': {title: 'Meet the cast', step_ms: 2000, captions: 'character', speak: true, states: ['happy', 'excited', 'curious', 'smug', 'love', 'surprised', 'listening']},
  'Every feeling': {captions: 'expression'}, 'Rapid fire': {step_ms: 300, shuffle: true, intensity: 1, captions: 'off'},
  Party: {step_ms: 800, shuffle: true, loop: true, gestures: true, intensity: 1, captions: 'off', states: ['happy', 'excited', 'love', 'smug', 'surprised', 'dizzy']}};
const demo = {step_ms: 1000, style: 'mix', captions: 'both', title: '', shuffle: false, loop: false, speak: false, gestures: false};
const card = (to, title, text, tag = '') => `<a class="card ${tag === 'later' ? 'later' : ''}" href="#/${to}"><div class="head"><h3>${title}</h3>${tag === 'later' ? laterPill : tag ? `<span class="pill">${tag}</span>` : ''}</div><p class="mute small">${text}</p></a>`;
const idea = (title, text, need) => `<div class="card later"><div class="head"><h3>${title}</h3>${laterPill}</div><p class="mute small">${text}</p>${need ? needs(need) : ''}</div>`;
pages.play = () => `<div class="stack"><div class="tight"><h1>Play</h1><p class="mute">Things ${esc(S.settings.name)} can do. A program's message still wins over all of them.</p></div>
  <h2>Shows</h2><div class="do">
   ${card('play/demo', 'Demo reel', 'Every character and every feeling, one after another.', 'Works today')}
   ${card('play/focus', 'Focus timer', 'A focused face for 25 minutes, then a celebration.', 'Works today')}
   ${card('play/show', 'Make a show', 'Put faces, words and tricks in order. Play it once, or leave it running.', 'later')}</div>
  <h2>When nobody is using the display</h2><div class="do">
   <div class="card"><div class="head"><h3>Agent mode</h3><span class="pill">On now</span></div><p class="mute small">Waits quietly for programs, and sleeps after ${S.settings.idle_minutes || 'no'} minutes. This is how it works today.</p></div>
   ${card('play/buddy', 'Buddy mode', 'A day of its own: wakes up, gets sleepy, likes being petted.', 'later')}</div>
  <h2 class="laterrow">Games</h2><div class="do">
   ${idea('Feeling charades', 'Buddy acts out a feeling. Pick the right word out of four.')}
   ${idea('Blink reflex', 'Tap the moment Buddy blinks. It will try to fool you.')}
   ${idea('Simon Face', 'Buddy winks, nods and glances. Repeat it from memory.', 'a game mode in the firmware, started with <code>POST /api/mode</code>; scores from <code>GET /api/life</code>.')}</div>
  <h2 class="laterrow">Together</h2><div class="do">
   ${card('play/note', 'Love notes', 'Send a sealed note from your phone.', 'later')}
   ${idea('Countdowns', '“9 sleeps to vacation.” More excited every day.', 'device time with a timezone, and <code>/api/countdowns</code>.')}
   ${idea('Streaks', 'Tap to log reading or chores. No penalty for a missed day.')}
   ${idea('Sticker book', 'Everything you have discovered: tricks, visitors, secret gestures.', 'saved “life” data, read with <code>GET /api/life</code>.')}</div>
  ${proto.ai ? `<h2>Ask Buddy</h2><div class="do">
   ${idea('Ask Buddy', 'Type a question. Get a face and a few words back.')}
   ${idea('Twenty Questions', 'Think of something. Buddy guesses.')}
   ${idea('A daily note', 'A line about today, from the weather and what happened.', 'your own Claude or Kimi key in Settings, an outbound call from the device, and <code>POST /api/ask</code>. Hidden when there is no key.')}</div>` : ''}
 </div>`;

pages.demo = () => `<div class="stack">${back('play', 'Play')}<div class="tight"><h1>Demo reel</h1><p class="mute">Pick a reel and it plays on the display. Any message from a program stops it.</p></div>
  <section class="card"><h2>Ready-made</h2><div class="row">${Object.keys(PRESETS).map(n => `<button class="chip" data-do="reel" data-v="${n}">${n}</button>`).join('')}</div></section>
  <section class="card"><h2>Your own</h2>
   <label>Each face stays for<select data-demo="step_ms">${[[300, 'A blink (0.3 s)'], [1000, '1 second'], [2000, '2 seconds'], [5000, '5 seconds']].map(([v, l]) => option(v, l, demo.step_ms)).join('')}</select></label>
   <label>Order<select data-demo="style">${option('mix', 'Each feeling on the next character', demo.style)}${option('every', 'Every character in every feeling', demo.style)}</select></label>
   <label>Words under the face<select data-demo="captions">${option('both', 'Character and feeling', demo.captions)}${option('character', 'Character', demo.captions)}${option('expression', 'Feeling', demo.captions)}${option('off', 'None', demo.captions)}</select></label>
   <label>Title, at the start and end<input type="text" maxlength="64" placeholder="Meet ${esc(S.settings.name)}" data-demo="title" value="${esc(demo.title)}" autocomplete="off"></label>
   ${[['shuffle', 'Shuffle'], ['loop', 'Repeat until stopped'], ['speak', 'Talking'], ['gestures', 'Tricks']].map(([k, l]) => `<label class="switch">${l}<input type="checkbox" data-demo="${k}" ${demo[k] ? 'checked' : ''}></label>`).join('')}
   <div class="row"><button class="primary" data-do="playreel">Play</button><button data-do="stopshow">Stop</button></div>
   ${request('demoreq')}</section></div>`;

pages.focus = () => `<div class="stack solo">${back('play', 'Play')}<div class="tight"><h1>Focus timer</h1><p class="mute">${esc(charName(S.state.character))} concentrates with you, then celebrates. No sound.</p></div>
  <section class="card"><h3>How long</h3><div class="row">${[10, 25, 45].map(m => `<button class="chip ${ui.focus === m ? 'on' : ''}" data-do="minutes" data-v="${m}">${m} minutes</button>`).join('')}</div>
   <label>Words under the face<input type="text" maxlength="64" value="Homework time" id="focuswords" autocomplete="off"></label>
   <div class="row"><button class="primary" data-do="focus">Start</button><button data-do="rest">Stop</button></div>
   <p class="mute small">This uses one message that already works today: a face for a set time, then another. The celebration lasts until something else is shown.</p>
   ${request('focusreq')}</section></div>`;

const show = {name: 'Good morning', character: 'buddy_duck', loop: false, at: -1, steps: [{state: 'sleepy', caption: '…', seconds: 3}, {state: 'surprised', caption: 'Oh! Morning!', seconds: 2}, {state: 'happy', caption: 'Good morning!', seconds: 4}, {state: 'excited', caption: 'Pancakes?', seconds: 3}]};
pages.show = () => `<div class="stack">${back('play', 'Play')}<div class="row"><h1>Make a show</h1>${laterPill}</div>
  <div class="split"><div class="pin stick"><div class="bezel"><canvas id="showface" aria-label="Preview of the show"></canvas></div></div>
  <div class="stack">
   <div class="two"><label>Name<input type="text" value="${esc(show.name)}" maxlength="40" data-show="name"></label>
    <label>Who<select data-show="character">${Object.values(S.chars).map(c => option(c.id, c.name, show.character)).join('')}</select></label></div>
   <ol class="steps">${show.steps.map((st, i) => `<li class="${show.at === i ? 'on' : ''}">${face(show.character, `data-state="${st.state}"`)}
     <div class="f"><select aria-label="Feeling in step ${i + 1}" data-step="${i}" data-k="state">${Object.keys(S.catalog.states).map(k => option(k, cap(k), st.state)).join('')}</select>
      <input type="text" aria-label="Words in step ${i + 1}" maxlength="64" placeholder="Words" value="${esc(st.caption)}" data-step="${i}" data-k="caption">
      <select aria-label="Seconds for step ${i + 1}" data-step="${i}" data-k="seconds">${[1, 2, 3, 4, 5, 10, 30, 60].map(n => option(n, n + ' s', st.seconds)).join('')}</select></div>
     <button aria-label="Remove step ${i + 1}" data-do="delstep" data-v="${i}">✕</button></li>`).join('')}</ol>
   <div class="row"><button data-do="addstep">${icon('plus')} Add a step</button></div>
   <div class="row"><button class="primary" data-do="previewshow">Preview here</button><button data-do="runshow">Play on the display</button><button disabled>Save on ${esc(S.settings.name)}</button></div>
   <p class="mute small"><b>Works today:</b> “Play on the display” sends each step from this page, so it stops if you close the page.</p>
   ${needs('saved shows that run without a phone: <code>PUT /api/shows/{id}</code>, <code>POST /api/shows/{id}/play</code>, and a repeat or schedule option. The reel in <code>/api/demo</code> is the first built-in show.')}
  </div></div></div>`;

pages.buddy = () => `<div class="stack">${back('play', 'Play')}<div class="row"><h1>Buddy mode</h1>${laterPill}</div>
  <p class="mute">What ${esc(S.settings.name)} does when no program is using the display. Messages from programs still win, then Buddy carries on.</p>
  <section class="card later"><label class="switch"><span>Buddy mode<small>Off: Agent mode, as today.</small></span><input type="checkbox" disabled></label>
   <h3>A day</h3><div class="day" aria-label="Asleep until 7, awake, a yawn mid-afternoon, sleepy from 8, asleep at 9">${Array.from({length: 24}, (_, h) => `<i class="${h < 7 || h >= 21 ? 's' : h === 14 || h === 20 ? 'n' : ''}"></i>`).join('')}</div>
   <div class="ends" style="margin-top:0"><span>Midnight</span><span>Wakes 7:00</span><span>Yawn</span><span>Bed 9:00</span></div>
   <div class="two"><label>Wakes up<select disabled><option>At sunrise</option><option>7:00</option></select></label><label>Bedtime<select disabled><option>9:00 pm</option></select></label></div>
   <label class="switch"><span>Touch toys<small>Stroke for hearts, tickle, boop the bill.</small></span><input type="checkbox" checked disabled></label>
   <label class="switch"><span>Remembers the day<small>Gets fonder with petting. Never sick, never sad at you.</small></span><input type="checkbox" checked disabled></label>
   ${needs('decision 0002 (life mode) approved; a <code>mode</code> setting; a timezone and bedtime in <code>/api/settings</code>; <code>GET /api/state</code> saying what is in charge (<code>"source"</code>); more touch gestures in the firmware.')}</section></div>`;

pages.note = () => `<div class="stack solo">${back('play', 'Play')}<div class="row"><h1>Love notes</h1>${laterPill}</div>
  <section class="card later"><label>Your note<textarea placeholder="Good luck at the recital! Back by six."></textarea></label><label>From<input type="text" placeholder="Mom"></label>
   <button class="primary" disabled>Seal and send</button>
   <p class="mute small">Buddy holds the envelope, awake and bright, until someone taps it open.</p>
   ${needs('<code>POST /api/notes</code>, an envelope drawn over the face, and a tap to open. A short link, <code>${esc(S.settings.name)}.local/note</code>, opens this screen.')}</section>
  <section class="card"><h3>Works today</h3><p class="mute small">A few words under the face, until the next message.</p>
   <form class="row" data-form="say"><input type="text" name="caption" maxlength="64" placeholder="Back by six. Love you!" aria-label="Words to show under the face" style="flex:1 1 180px" autocomplete="off"><button>Show</button></form></section></div>`;

/* ---- settings ---- */
const row = (to, ic, title, text, later) => `<a href="${to.startsWith('.') || to.startsWith('/') ? to : '#/' + to}" class="${later ? 'laterrow' : ''}">${icon(ic)}<span><b>${title}</b><small>${text}</small></span>${later ? laterPill : ''}${icon('go')}</a>`;
pages.settings = () => { const s = S.settings, w = S.weather; return `<div class="stack" style="max-width:720px"><h1>Settings</h1>
  <div class="menu">
   ${row('settings/buddy', 'tag', 'Name and startup', `${esc(s.name)}.local · starts with ${esc(charName(s.default_character))}`)}
   ${row('settings/screen', 'screen', 'Screen', `Brightness ${s.brightness}% · sleeps after ${s.idle_minutes ? s.idle_minutes + ' minutes' : 'never'}`)}
   ${row('settings/weather', 'sun', 'Weather', s.weather ? esc(s.weather_place || 'No place chosen') + (w.summary ? ' · ' + esc(w.summary) : '') : 'Off')}
   ${row('settings/safety', 'lock', 'Wi-Fi and safety', `${esc(S.wifi.network)} · password, update, reset`)}
  </div>
  <div class="menu">
   ${row('play/buddy', 'moon', 'Buddy’s day', 'Time zone, wake-up and bedtime', true)}
   ${row('settings/ai', 'spark', 'AI helper', proto.ai ? 'Claude key set' : 'Off. Uses your own key', true)}
   ${row('settings/buddies', 'two', 'Other buddies', proto.buddies ? 'kitchen-buddy' : 'None found', true)}
  </div>
  <div class="menu">
   ${row('../../docs/guide.md', 'book', 'Guide', 'Characters, feelings and weather')}
   ${row('settings/programs', 'code', 'For programs', 'Send a face from a script or an agent')}
   ${row('settings/about', 'info', 'About', `Version ${esc(S.info.firmware)} · build ${esc(S.info.build)}`)}
  </div></div>`; };
const sub = (title, body, lead = '') => `<div class="stack" style="max-width:720px">${back('settings', 'Settings')}<div class="tight"><h1>${title}</h1>${lead ? `<p class="mute">${lead}</p>` : ''}</div>${body}</div>`;
pages.buddy_settings = () => { const s = S.settings; return sub('Name and startup', `
  <form class="card" data-form="name"><label>Name<input type="text" name="name" value="${esc(s.name)}" required maxlength="32" pattern="[a-z0-9]([a-z0-9\\-]*[a-z0-9])?" autocapitalize="off" autocomplete="off"></label>
   <p class="mute small">Lowercase letters, digits and hyphens. You open this app at <b>http://${esc(s.name)}.local</b>. After a new name, the app moves to the new address.</p><div class="row"><button>Change name</button></div></form>
  <section class="card"><h2>Shown at startup</h2><div class="scroll">${Object.values(S.chars).map(c => `<button class="tile ${c.id === s.default_character ? 'on' : ''}" data-do="startup" data-v="${esc(c.id)}" aria-pressed="${c.id === s.default_character}">${face(c.id)}<b>${esc(c.name)}</b></button>`).join('')}</div></section>`); };
pages.screen = () => { const s = S.settings; return sub('Screen', `<section class="card">
  <label>Brightness<input type="range" min="5" max="100" value="${s.brightness}" data-set="brightness"></label><div class="ends"><span>Dim</span><span>Bright</span></div>
  <label>Falls asleep after<select data-set="idle_minutes">${[[1, '1 minute'], [5, '5 minutes'], [15, '15 minutes'], [60, '1 hour'], [0, 'Never']].map(([v, l]) => option(v, l, s.idle_minutes)).join('')}</select></label>
  <label>Which way up<select data-set="orientation">${[[0, 'Not turned'], [90, 'Turned 90°'], [180, 'Turned 180° (the printed case)'], [270, 'Turned 270°']].map(([v, l]) => option(v, l, s.orientation)).join('')}</select></label>
  <p class="mute small">To close its eyes at any time, swipe down on the screen with two fingers. Tap to open them.</p></section>`); };
let places = [];
pages.weather = () => { const s = S.settings, w = S.weather, f = s.weather_units === 'f'; return sub('Weather', `
  <section class="card"><h2>Where</h2><p>${s.weather_place ? `<b>${esc(s.weather_place)}</b>` : '<span class="mute">No place yet.</span>'}${s.time_zone ? ` <span class="mute">· time zone ${esc(s.time_zone.replace(/_/g, ' '))} (Later: change it here)</span>` : ''}${w.known && w.summary ? ` <span class="mute">· ${esc(w.summary)}, ${Math.max(0, Math.round(w.age_s / 60))} min ago</span>` : w.error ? ` <span class="mute">· ${esc(w.error)}</span>` : ''}</p>
   <form class="row" data-form="place"><input type="search" name="place" placeholder="A town, city or postcode" maxlength="80" aria-label="Town or city" style="flex:1 1 180px" autocomplete="off"><button>Find</button></form>
   ${places.length ? `<div class="tight">${places.map((p, i) => `<button data-do="place" data-v="${i}" style="justify-content:start">${esc(p.label)}${p.zone ? ` <span class="mute">· ${esc(p.zone.replace(/_/g, ' '))}</span>` : ''}</button>`).join('')}</div>` : ''}
   <p class="mute small">The search asks Open-Meteo from this phone, so it needs the internet. Only the place you pick is saved on the device.</p></section>
  <section class="card">
   <label class="switch"><span>Live weather<small>Checked every 15 minutes. No account needed.</small></span><input type="checkbox" data-set="weather" ${s.weather ? 'checked' : ''}></label>
   <label class="switch"><span>Characters react to it<small>Off: they show the sky but keep a straight face.</small></span><input type="checkbox" data-set="weather_reactions" ${s.weather_reactions ? 'checked' : ''}></label>
   <label>Units<select data-set="weather_units">${option('f', '°F and mph', s.weather_units)}${option('c', '°C and km/h', s.weather_units)}</select></label></section>
  <section class="card"><h2>Try it</h2><p class="mute small">For one minute, on the display. Only characters with a sky show it.</p>
   <div class="row">${[['sunny', 'Sunny'], ['cloudy', 'Cloudy'], ['wind', 'Windy'], ['rain', 'Rain'], ['storm', 'Storm'], ['snow', 'Snow'], ['fog', 'Fog'], ['night', 'Night'], ['hot', 'Hot'], ['cold', 'Cold']].map(([k, l]) => `<button class="chip" data-do="tryweather" data-v="${k}">${l}</button>`).join('')}<button class="chip quiet" data-do="tryweather" data-v="live">Back to live</button></div>
   ${request('weatherreq')}</section>
  <details class="card"><summary><b>Fine-tune</b> <span class="mute small">when it counts as hot, cold or windy</span></summary><div class="two" style="margin-top:12px">
   <label>Hot at, ${f ? '°F' : '°C'}<input type="number" step="0.5" value="${Math.round(s.weather_hot * 10) / 10}" data-set="weather_hot"></label>
   <label>Cold at, ${f ? '°F' : '°C'}<input type="number" step="0.5" value="${Math.round(s.weather_cold * 10) / 10}" data-set="weather_cold"></label>
   <label>Windy at, ${f ? 'mph' : 'km/h'}<input type="number" step="1" min="1" value="${Math.round(s.weather_windy)}" data-set="weather_windy"></label></div></details>`,
  'Characters with a sky show the weather outside and react to it.'); };
pages.safety = () => sub('Wi-Fi and safety', `
  <section class="card"><label>Device password<input type="password" id="pw" autocomplete="current-password" placeholder="Needed for everything on this page"></label>
   <p class="mute small">You chose it during setup. ${S.live ? '' : '<b>In this prototype nothing here is sent.</b>'}</p></section>
  <section class="card"><div class="head"><h2>Wi-Fi</h2><span class="pill">${esc(S.wifi.network)}</span></div><p class="mute small">If a new network does not work, ${esc(S.settings.name)} goes back to this one.</p><div class="row"><button data-do="pretend" data-v="It would now look for networks nearby.">Choose another network</button></div></section>
  <section class="card"><h2>Password</h2><label>New password<input type="password" minlength="8" maxlength="64" autocomplete="new-password"></label><div class="row"><button data-do="pretend" data-v="Password changed (not really).">Change password</button></div></section>
  <section class="card"><div class="head"><h2>Update</h2><span class="pill">Build ${esc(S.info.build)}</span></div><label>Firmware file<input type="file" accept=".bin"></label><p class="mute small">If the new version does not start, it goes back to this one by itself.</p><div class="row"><button data-do="pretend" data-v="It would send the file, restart, and check the new version.">Install</button></div></section>
  <section class="card" style="border-color:var(--warn)"><h2>Start over</h2><p class="mute small">Deletes every saved character and all settings. To confirm, type the name of this device.</p><label>Name<input type="text" autocapitalize="off" autocomplete="off" placeholder="${esc(S.settings.name)}"></label><div class="row"><button class="danger" data-do="pretend" data-v="Nothing was erased. This is a prototype.">Erase everything</button></div></section>`,
  'These can lock you out or erase things, so they ask for the device password.');
pages.programs = () => { const s = S.state, a = `http://${esc(S.settings.name)}.local`; return sub('For programs', `
  <section class="card"><h2>On the display now</h2><p>${s.caller ? `<b>${esc(s.caller)}</b> sent <code>${esc(s.requested_state)}</code> ${ago(s.last_message_ms)}.` : `No program has given its name. Last message ${ago(s.last_message_ms)}.`}</p>
   <p class="mute small">The latest message wins. This app is a caller too, named “${APP}”.</p><pre>curl ${a}/api/state</pre></section>
  <section class="card"><h2>Send a face</h2><pre>curl --json '{"state":"happy","caption":"Build passed","caller":"CI","duration_ms":8000}' ${a}/api/express</pre>
   <p class="mute small">Every button in this app has a “Show the request” line under it. Paste it into a script.</p>
   <div class="row"><a class="btn" href="../../docs/api.md">API reference</a><a class="btn" href="../lab.html">Character Lab</a></div></section>
  <section class="card"><h2>The last thing this app sent</h2><pre>${S.last ? esc(curl(S.last)) : 'Nothing yet.'}</pre></section>`, 'Anything on your Wi-Fi can change the face with one request. No account, no key.'); };
pages.about = () => { const i = S.info; return sub('About', `<section class="card"><p><b>ESP Buddy ${esc(i.firmware)}</b> · build ${esc(i.build)}</p>
  <p class="mute small">Address http://${esc(i.name)}.local · ${i.saved_characters} of ${i.limits.saved_characters} saved characters · touch ${i.features.touch ? 'works' : 'not found'} · ${Math.round(i.free_memory / 1024)} KB free memory · up ${Math.round(i.uptime_s / 3600)} hours</p></section>`); };
pages.ai = () => sub(`AI helper ${laterPill}`, `<section class="card later"><label>Whose AI<select disabled><option>Claude</option><option>Kimi</option></select></label><label>Your key<input type="password" disabled placeholder="sk-…  shown as dots, never in captions or logs"></label>
  <p class="mute small">With no key, every AI feature stays hidden and nothing else changes.</p>
  ${needs('a key in <code>/api/settings</code>, never sent back (shown masked); outbound HTTPS to the AI; <code>POST /api/ask</code>.')}</section>`, 'Optional. Buddy can write a daily note or answer questions with your own Claude or Kimi key.');
pages.buddies = () => sub(`Other buddies ${laterPill}`, `<section class="card later"><div class="menu"><a href="#/settings/buddies">${icon('faces')}<span><b>${esc(S.settings.name)}</b><small>This one</small></span></a>
  ${proto.buddies ? `<a href="#/settings/buddies">${icon('faces')}<span><b>kitchen-buddy</b><small>Opens its own app at kitchen-buddy.local</small></span>${icon('go')}</a>` : ''}</div>
  <p class="mute small">Each buddy serves its own app, so switching is a link to the other one.</p>
  ${needs('<code>GET /api/buddies</code>: the device looks for others (mDNS <code>_espbuddy._tcp</code>), because a web page cannot. A picture of each one’s face needs <code>GET /api/state/image</code>.')}</section>`, 'Buddies on the same Wi-Fi find each other.');

/* ---- first run, on the device's own hotspot ---- */
pages.setup = () => `<div class="stack solo"><div class="tight"><span class="pill later">Prototype of the setup page</span><h1>Hello! Let’s get Buddy on your Wi-Fi.</h1><p class="mute">You are connected to Buddy’s own network. This takes a minute.</p></div>
  <form class="card" data-form="setup">
   <h2>1. Your Wi-Fi</h2><label>Network<select><option>Home Wi-Fi</option><option>Home Wi-Fi 5G</option><option>Neighbor (weak)</option><option>Another network…</option></select></label><label>Wi-Fi password<input type="password" autocomplete="off"></label>
   <h2>2. A name</h2><label>Name for this buddy<input type="text" value="buddy" maxlength="32" autocapitalize="off"><span>You will find it at <b>http://buddy.local</b></span></label>
   <h2>3. A password for grown-up settings</h2><label>Device password<input type="password" minlength="8" autocomplete="new-password"><span>At least 8 characters. Needed later to change Wi-Fi or update.</span></label>
   <button class="primary">Connect</button><p class="mute small">If this page closes by itself, look at Buddy’s screen. It says what to do next.</p></form></div>`;

/* ---------------- routing ---------------- */
const TABS = [['home', 'Home', 'home'], ['characters', 'Characters', 'faces'], ['play', 'Play', 'play'], ['settings', 'Settings', 'settings']];
function route() {
  const [a = 'home', b, c] = location.hash.replace(/^#\/?/, '').split('/').map(decodeURIComponent);
  if (a === 'characters') return b ? (c === 'edit' || b === 'new' ? ['characters', () => pages.edit(b)] : ['characters', () => pages.character(b)]) : ['characters', pages.characters];
  if (a === 'play') return ['play', pages[b] && ['demo', 'focus', 'show', 'buddy', 'note'].includes(b) ? pages[b] : pages.play];
  if (a === 'settings') return ['settings', {buddy: pages.buddy_settings, screen: pages.screen, weather: pages.weather, safety: pages.safety, programs: pages.programs, about: pages.about, ai: pages.ai, buddies: pages.buddies}[b] ?? pages.settings];
  if (a === 'setup') return ['', pages.setup];
  return ['home', pages.home];
}
let showTimer;
function render() {
  const [tab, page] = route(), view = $('#view');
  if (!location.hash.includes('/edit') && !location.hash.includes('/new')) draft = null;
  $('#tabs').innerHTML = TABS.map(([k, label, ic]) => `<a href="#/${k}" ${k === tab ? 'aria-current="page"' : ''}>${icon(ic)}${label}</a>`).join('');
  $('#tabs').hidden = !tab; $('#protobtn').hidden = false;
  const wasOpen = !!$('details.req[open]');
  view.innerHTML = page();
  for (const d of $$('details.req')) { d.open = wasOpen; if (S.last) $('pre', d).textContent = curl(S.last); }
  document.body.classList.toggle('nolater', !proto.later);
  const strip = $('#now'), home = tab === 'home' || !tab;
  strip.hidden = home; $('#app').classList.toggle('hasnow', !home);
  if (!home) { strip.innerHTML = '<canvas aria-hidden="true"></canvas><span></span>'; animate($('canvas', strip), mirror); }
  if ($('#live')) animate($('#live'), mirror);
  if ($('#try')) tryStage = animate($('#try'), () => ({R: S.chars[location.hash.split('/')[2]], state: ui.try, intensity: .8, sky: skyOf('sunny', 72)}));
  if ($('#draftface')) animate($('#draftface'), () => ({R: draft?.recipe, state: ui.try, intensity: .8, sky: skyOf(ui.sky, ui.sky === 'snow' ? 28 : 72)}));
  if ($('#showface')) animate($('#showface'), () => { const st = show.steps[show.at] ?? show.steps[0]; return {R: S.chars[show.character], state: st?.state ?? 'neutral', intensity: .8, caption: show.at >= 0 ? st?.caption : '', sky: skyOf('sunny', 72)}; });
  paint(); paintStatus();
}
let tryStage, liveStage;
addEventListener('hashchange', () => { clearInterval(showTimer); show.at = -1; ui.try = 'neutral'; render(); scrollTo(0, 0); $('#view').focus({preventScroll: true}); });

/* ---------------- what the buttons do ---------------- */
const patch = (body, done) => act(async () => { S.settings = await api('settings', body, 'PATCH'); render(); }, done);
const DO = {
  feel: v => express({state: v, intensity: +ui.intensity, ...(+ui.hold && {duration_ms: +ui.hold}), ...($('[name=caption]')?.value.trim() && {caption: $('[name=caption]').value.trim()})}).then(render),
  trick: v => express({gesture: v}),
  rest: () => express({state: 'neutral'}, 'Resting.').then(render),
  all: () => { ui.all = !ui.all; render(); },
  wear: v => express({character: v}, `${charName(v)} is on the display.`).then(render),
  welcome: () => { proto.welcome = false; keep(); render(); },
  stopshow: () => act(() => api('demo', undefined, 'DELETE'), 'Stopped.').then(render),
  try: v => { ui.try = v; $$('[data-do=try]').forEach(b => b.classList.toggle('on', b.dataset.v === v)); },
  startup: v => patch({default_character: v}, `${charName(v)} will show at startup.`),
  askdelete: v => sheet(`<h2>Delete ${esc(charName(v))}?</h2><p class="mute">It is removed for everyone, and for every program that uses it. This cannot be undone.</p><div class="row"><button class="danger" data-do="delete" data-v="${esc(v)}">Delete</button><button data-do="close">Keep it</button></div>`),
  delete: v => act(async () => { await api('characters/' + v, undefined, 'DELETE'); delete S.chars[v]; $('#sheet').close(); location.hash = '#/characters'; }, S.live ? 'Removed here only. The prototype does not delete from a real device.' : 'Deleted.'),
  close: () => $('#sheet').close(),
  tab: v => { ui.tab = v; render(); },
  part: (v, el) => { draft.recipe.parts[el.dataset.p] = v; draftChanged(); render(); },
  theme: v => { const [bg, eye, feature] = THEMES[v]; Object.assign(draft.recipe.palette, {bg, eye, feature, pupil: bg === '#0b0d10' ? '#0b0d10' : feature, plate: bg}); draftChanged(); render(); },
  sky: (v, el) => { for (const [p, style] of Object.entries(SKY_PARTS)) draft.recipe.parts[p] = el.checked ? style : 'none'; draftChanged(); render(); },
  trysky: v => { ui.sky = v; render(); },
  follow: (v, el) => { draft.follow = el.checked; if (draft.follow) { draftChanged(); toast('The display follows your changes.'); } },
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
    S.chars[id] = await api('characters/' + id, body, 'PUT');
    F?.loadVocabulary(S.catalog, S.chars);
    draft = null; location.hash = '#/characters/' + id;
  }, S.live ? 'Saved here only. The prototype does not change a real device’s characters.' : 'Saved.'),
  reel: v => { Object.assign(demo, {step_ms: 1000, style: 'mix', captions: 'both', title: '', shuffle: false, loop: false, speak: false, gestures: false}); DO.playreel(PRESETS[v], v); },
  playreel: (preset, name) => act(async () => {
    const body = preset && typeof preset === 'object' ? preset : {...Object.fromEntries(Object.entries(demo).filter(([k, v]) => v !== false && v !== '')), intensity: .9};
    const r = await api('demo', body); toast(`${name ?? 'Your reel'}: ${r.scenes} faces${body.loop ? ', until you stop it' : `, about ${Math.round(r.seconds)} seconds`}.`);
  }).then(render),
  minutes: v => { ui.focus = +v; render(); },
  focus: () => express({state: 'focused', duration_ms: (ui.focus ?? 25) * 60000, then: 'excited', stay_awake: true, caption: $('#focuswords').value.trim() || undefined}, `Focus for ${ui.focus ?? 25} minutes. Go!`),
  addstep: () => { show.steps.push({state: 'happy', caption: '', seconds: 3}); render(); },
  delstep: v => { show.steps.splice(+v, 1); render(); },
  previewshow: () => playShow(false),
  runshow: () => playShow(true),
  tryweather: v => act(async () => {
    const c = S.settings.weather_units === 'c';
    if (v === 'live') await api('weather', undefined, 'DELETE');
    else await api('weather', {condition: v === 'hot' ? 'sunny' : v === 'cold' ? 'cloudy' : v, ...(v === 'hot' && {temperature: c ? 35 : 95}), ...(v === 'cold' && {temperature: c ? -5 : 25}), duration_ms: 60000});
  }, v === 'live' ? 'Back to the live weather.' : `${cap(v)} for a minute.`),
  place: v => { const p = places[+v]; places = []; patch({weather: true, weather_place: p.label, weather_lat: p.lat, weather_lon: p.lon, ...(p.zone && !S.live && {time_zone: p.zone})}, `Weather and time for ${p.label}.`); },
  pretend: v => toast(v),
  proto: () => protoSheet(),
  buddies: () => sheet(`<h2>Your buddies</h2><div class="menu"><a href="#/home" data-do="close">${icon('faces')}<span><b>${esc(S.settings.name)}</b><small>http://${esc(S.settings.name)}.local · this one</small></span><span class="pill">Here</span></a>
    ${proto.buddies ? `<a href="#/settings/buddies" data-do="close" class="laterrow">${icon('faces')}<span><b>kitchen-buddy</b><small>Opens kitchen-buddy.local</small></span>${laterPill}</a>` : ''}</div>
    <p class="mute small">${proto.buddies ? 'Each buddy has its own app. Tapping one opens it.' : 'More than one buddy on your Wi-Fi? They will be listed here.'} <span class="pill later">Later</span></p><div class="row"><button data-do="close">Done</button></div>`),
  scene: v => { scenes[v](); keep(); $('#sheet').close(); refresh(true).then(render); },
  flag: (v, el) => { proto[v] = el.checked; keep(); render(); },
  theme2: v => { proto.theme = v; keep(); theme(); protoSheet(); },
  device: () => act(async () => {
    const host = $('#host').value.trim();
    const r = await fetch('/_device', {method: 'POST', body: JSON.stringify({host})}).catch(() => null);
    if (!r?.ok) throw new Error('Start the prototype with: node web/prototype/serve.mjs ' + (host || 'espbuddy.local'));
    sessionStorage.live = host ? '1' : '';
    await connect(); $('#sheet').close(); render();
    if (host && !S.live) throw new Error(`${host} did not answer.`);
  }, 'Done.'),
};
async function playShow(onDisplay) {
  clearInterval(showTimer);
  const step = async i => {
    show.at = i; $$('.steps li').forEach((li, n) => li.classList.toggle('on', n === i));
    const st = show.steps[i];
    if (onDisplay && st) await api('express', {character: show.character, state: st.state, caption: st.caption || undefined, caller: APP, duration_ms: st.seconds * 1000 + 500}).catch(e => toast(e.message));
  };
  let i = 0, left = 0;
  await step(0);
  left = show.steps[0]?.seconds ?? 0;
  showTimer = setInterval(() => { if (--left > 0) return; if (++i >= show.steps.length) { clearInterval(showTimer); show.at = -1; $$('.steps li').forEach(li => li.classList.remove('on')); if (onDisplay) refresh(); return; } left = show.steps[i].seconds; step(i); }, 1000);
}
// Made-up situations, to see how the app explains each one.
const scenes = {
  rest: () => Object.assign(M.face, {state: 'neutral', requested: 'neutral', caller: '', caption: '', asleep: false, demo: 0, until: 0}),
  program: () => Object.assign(M.face, {character: 'cyclops', state: 'thinking', requested: 'thinking', caller: 'Claude Code', caption: 'Running the tests', asleep: false, demo: 0, until: 0, message: now() - 120e3, since: now() - 120e3}),
  rain: () => { scenes.rest(); M.face.character = 'buddy_duck_weather'; Object.assign(M.wx, {condition: 'rain', temperature: 41, summary: 'Light rain, 41°F', manual: 0}); M.settings.weather = true; },
  asleep: () => Object.assign(M.face, {state: 'neutral', requested: 'neutral', caller: '', caption: '', asleep: true, demo: 0}),
  noweather: () => { scenes.rest(); Object.assign(M.settings, {weather: false, weather_place: ''}); },
  first: () => { scenes.noweather(); for (const c of Object.values(M.chars)) if (!c.built_in) delete M.chars[c.id]; M.face.character = M.settings.default_character = 'buddy_duck'; delete sessionStorage.met; proto.welcome = true; S.chars = {...M.chars}; },
};
function theme() { if (proto.theme === 'auto') delete document.documentElement.dataset.theme; else document.documentElement.dataset.theme = proto.theme; }
function protoSheet() {
  sheet(`<h2>Prototype controls</h2><p class="mute small">Not part of the app. They let you see every situation without a device.</p>
   <p class="note">${S.live ? `Talking to <b>${esc(S.settings.name)}</b>. Faces, feelings, weather and settings are real. Character saves and everything under Wi-Fi and safety are pretend.` : 'Using made-up data. Nothing leaves this page.'}${F ? '' : ' <b>Simple stand-in faces:</b> face.js could not be loaded.'}</p>
   ${S.live ? '' : `<h3>Situations</h3><div class="row">${[['rest', 'Nobody is using it'], ['program', 'An agent is using it'], ['rain', 'It is raining'], ['asleep', 'Asleep'], ['noweather', 'Weather not set up'], ['first', 'Brand new']].map(([k, l]) => `<button class="chip" data-do="scene" data-v="${k}">${l}</button>`).join('')}</div>`}
   <h3>Show</h3>
   <label class="switch">Ideas marked “Later”<input type="checkbox" data-do="flag" data-v="later" ${proto.later ? 'checked' : ''}></label>
   <label class="switch">An AI key is set<input type="checkbox" data-do="flag" data-v="ai" ${proto.ai ? 'checked' : ''}></label>
   <label class="switch">A second buddy on the Wi-Fi<input type="checkbox" data-do="flag" data-v="buddies" ${proto.buddies ? 'checked' : ''}></label>
   <label class="switch">The welcome card<input type="checkbox" data-do="flag" data-v="welcome" ${proto.welcome ? 'checked' : ''}></label>
   <div class="row">${['auto', 'light', 'dark'].map(t => `<button class="chip ${proto.theme === t ? 'on' : ''}" data-do="theme2" data-v="${t}">${cap(t)}</button>`).join('')}<a class="btn chip" href="#/setup" data-do="close">First-time setup page</a></div>
   <h3>A real device</h3><form class="row" data-form="device"><input type="text" id="host" placeholder="espbuddy.local" aria-label="Device address" style="flex:1 1 180px" autocapitalize="off" autocomplete="off"><button>Connect</button></form>
   <p class="mute small">A device only answers pages it served itself, so this needs the small server: <code>node web/prototype/serve.mjs espbuddy.local</code></p>
   <div class="row"><button data-do="close">Done</button></div>`);
}

document.addEventListener('click', e => {
  const el = e.target.closest('[data-do]');
  if (!el || el.matches('input[type=checkbox]') || el.disabled) return;
  if (el.tagName !== 'A') e.preventDefault();
  DO[el.dataset.do]?.(el.dataset.v, el);
});
document.addEventListener('change', e => {
  const el = e.target, value = el.type === 'checkbox' ? el.checked : el.type === 'number' || el.type === 'range' || (el.tagName === 'SELECT' && el.value !== '' && !isNaN(el.value)) ? +el.value : el.value;
  if (el.matches('input[type=checkbox][data-do]')) return DO[el.dataset.do](el.dataset.v, el);
  if (el.dataset.set) return patch({[el.dataset.set]: value}, 'Saved.');
  if (el.dataset.ui) ui[el.dataset.ui] = value;
  if (el.dataset.demo) demo[el.dataset.demo] = value;
  if (el.dataset.show) { show[el.dataset.show] = value; if (el.dataset.show === 'character') render(); }
  if (el.dataset.step) { show.steps[+el.dataset.step][el.dataset.k] = value; paintSteps(); }
});
const paintSteps = () => $$('.steps li').forEach((li, i) => { $('canvas', li).dataset.state = show.steps[i].state; paint(); });
document.addEventListener('input', e => {
  const el = e.target;
  if (!el.dataset.draft) return;
  const [section, key] = el.dataset.draft.split('.');
  if (key) draft.recipe[section][key] = el.type === 'range' ? +el.value : el.value; else draft.recipe[section] = el.value;
  draftChanged(el.type === 'color');
});
document.addEventListener('submit', async e => {
  const form = e.target.dataset.form;
  if (!form) return;
  e.preventDefault();
  const data = Object.fromEntries(new FormData(e.target));
  if (form === 'say') act(() => api('express', {caption: data.caption.trim(), ...(who().kind !== 'program' && {caller: APP})}), data.caption.trim() ? 'On the display.' : 'Words removed.').then(render);
  if (form === 'name') patch({name: data.name}, `Saved. It is now at http://${data.name}.local`);
  if (form === 'device') DO.device();
  if (form === 'setup') { e.target.outerHTML = `<section class="card"><h2>Connected to Home Wi-Fi.</h2><p>Now put your phone back on your own Wi-Fi and open <b>http://buddy.local</b>. Buddy’s screen shows the address too.</p><div class="row"><a class="btn primary" href="#/home">Open the app</a></div></section>`; proto.welcome = true; keep(); }
  if (form === 'place') {
    const name = data.place.trim();
    if (!name) return;
    if (!S.live) places = [['Paris, Île-de-France, FR', 48.8534, 2.3488, 'Europe/Paris'], ['Paris, Texas, US', 33.6609, -95.5555, 'America/Chicago'], ['Paris, Ontario, CA', 43.2, -80.3831, 'America/Toronto']].map(([label, lat, lon, zone]) => ({label: label.replace(/^[^,]+/, name[0].toUpperCase() + name.slice(1)), lat, lon, zone}));
    else try {
      const r = await fetch(`https://geocoding-api.open-meteo.com/v1/search?count=8&language=en&format=json&name=${encodeURIComponent(name)}`, {signal: AbortSignal.timeout(8000)});
      places = ((await r.json()).results ?? []).map(p => ({label: [p.name, p.admin1, p.country_code].filter(Boolean).join(', '), lat: +p.latitude.toFixed(4), lon: +p.longitude.toFixed(4), zone: p.timezone ?? ''}));
    } catch (x) { return toast('The place search needs the internet. This phone could not reach it.'); }
    if (!places.length) toast(`Nothing called ${name} was found.`);
    render();
  }
});
$('#protobtn').onclick = protoSheet;
$('#buddies').onclick = DO.buddies;

/* ---------------- start ---------------- */
theme();
if (query.has('scene')) (S.catalog = window.MOCK.catalog, scenes[query.get('scene')]?.());
for (const k of ['later', 'ai', 'buddies', 'welcome']) if (query.has(k)) proto[k] = query.get(k) !== '0';
if (query.has('theme')) { proto.theme = query.get('theme'); theme(); }
await connect();
if (document.fonts?.load) await document.fonts.load('700 24px "Chakra Petch"').catch(() => {});
render();
let ticks = 0;
setInterval(() => { if (!document.hidden) refresh(++ticks % 15 === 0); }, 2000);
document.addEventListener('visibilitychange', () => { if (!document.hidden) refresh(true); });
window.prototypeReady = true;
})();
