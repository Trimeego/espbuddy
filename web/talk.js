// Conversations between buddies, for filming (plans/conversations-plan.md): the page that conducts. Each buddy only
// shows faces, sent to it as ordinary POST /api/express; the scenes are in conversations.json. The app loads this
// module when Conversations is first opened, outside its size budget, and hands it what it needs.
let app, S, api, esc, back, render, route, toast, sleep;

export function start(given) {
  app = given;
  ({S, api, esc, back, render, route, toast, sleep} = given);
  Object.assign(app.DO, {
    talkfind: () => loadTalk(true),
    talkstage: id => openShow(id),
    talkclose: () => { talk.show = null; talk.pick = null; render(); },
    talkpick: name => { if (Date.now() - dragged < 400 || talk.playing) return; talk.pick = talk.pick === name ? null : name; render(); },
    talkput: to => { if (Date.now() - dragged < 400 || talk.playing) return; if (talk.pick) place(talk.pick, to); },
    talkfree: part => { if (!talk.playing) { talk.show.cast[part] = null; saveShow(); render(); } },
    talkshift: (part, el) => { const o = talk.show.order, i = o.indexOf(part), j = i + +el.dataset.d; [o[i], o[j]] = [o[j], o[i]]; saveShow(); render(); },
    talkdress: (v, el) => { talk.dress = el.checked; },
    talkplay: () => { if (talk.show) playTalk(); },
    talkstop: () => { talk.stop = true; },
    talkupload: (v, el) => { const f = el.files?.[0]; el.value = ''; if (f) upload(f); },
    talkremove: id => saveMine(talk.mine.filter(s => s.id !== id), 'Removed.').catch(e => toast(e.message)),
    talkdownload: v => download(v === 'mine' ? talk.mine : talk.built.scenes, v === 'mine' ? 'my-scenes.json' : 'conversations.json'),
  });
  styles(); dragging();
  addEventListener('hashchange', () => { if (talk.playing && !location.hash.includes('play/talk')) talk.stop = true; });  // leaving stops the scene
  return page;
}

// The rules for a scene, shared with test/conversations_check.mjs: problems as "<scene>: <what>", or none. `known` has
// the feelings, gestures and characters as Sets. A part is a role: its label names it (Wizard, Dad), and its optional
// character is only a hint, for suggesting a cast and for dressing a buddy when the show asks for that.
export function checkScenes(data, known) {
  const problems = [], ids = new Set(), fail = (id, what) => problems.push(`${id || 'a scene'}: ${what}`);
  if (!data || !Array.isArray(data.scenes)) return ['The file must be a JSON object with a "scenes" list, as conversations.json is.'];
  for (const s of data.scenes) {
    if (!s || typeof s !== 'object') { fail('', 'is not an object'); continue; }
    const parts = Object.keys(s.parts ?? {}), n = parts.length, lines = Array.isArray(s.lines) ? s.lines : [];
    if (ids.has(s.id) || !/^[a-z0-9_]{1,40}$/.test(s.id ?? '')) fail(s.id, 'id must be unique, lowercase letters, digits and underscores');
    ids.add(s.id);
    if (!s.title || !s.blurb) fail(s.id, 'needs a title and a blurb');
    if (n < 2 || n > 4 || parts.join('') !== 'ABCD'.slice(0, n)) fail(s.id, 'parts must be A and B, up to D');
    for (const [k, p] of Object.entries(s.parts ?? {})) {
      if (!p?.label) fail(s.id, `part ${k} needs a label, its role`);
      if (p?.character && known.characters && !known.characters.has(p.character)) fail(s.id, `part ${k}: no character ${p.character}`);
    }
    if (!lines.length) fail(s.id, 'has no lines');
    const spoke = new Set();
    let seconds = 3;
    lines.forEach((l, i) => {
      const at = `line ${i + 1}`;
      if (l.who !== '*' && !parts.includes(l.who)) fail(s.id, `${at}: who ${l.who}`);
      if (l.who !== '*') spoke.add(l.who);
      if (l.state && !known.states.has(l.state)) fail(s.id, `${at}: feeling ${l.state}`);
      if (l.gesture && !known.gestures.has(l.gesture)) fail(s.id, `${at}: gesture ${l.gesture}`);
      if (l.say && [...l.say].length > 40) fail(s.id, `${at}: "${l.say}" is over 40 characters`);
      if (l.to && (!parts.includes(l.to) || l.to === l.who)) fail(s.id, `${at}: to ${l.to}`);
      if (l.look && !['camera', 'each other'].includes(l.look) && !parts.includes(l.look)) fail(s.id, `${at}: look ${l.look}`);
      if (l.look === 'each other' && l.who !== '*') fail(s.id, `${at}: "each other" is for a line for everyone`);
      for (const [k, f] of Object.entries(l.react ?? {})) {
        if (!parts.includes(k) || k === l.who) fail(s.id, `${at}: react ${k}`);
        if (!known.states.has(f) && !known.gestures.has(f)) fail(s.id, `${at}: react ${f} is neither a feeling nor a gesture`);
      }
      if (l.ms !== undefined && !(l.ms >= 300 && l.ms <= 10000)) fail(s.id, `${at}: ms must be 300 to 10000`);
      if (!l.say && !l.gesture && !l.ms) fail(s.id, `${at}: a line without words or a gesture needs ms`);
      seconds += (l.ms ?? Math.max(1200, [...(l.say ?? '')].length * 60 + 700)) / 1000;
    });
    for (const p of parts) if (!spoke.has(p)) fail(s.id, `part ${p} never speaks alone`);
    if (seconds > 120) fail(s.id, `runs ${Math.round(seconds)} s; two minutes at most`);
  }
  return problems;
}

const talk = {buddies: null, scenes: null, built: null, mine: [], show: null, pick: null, dress: false, playing: null, line: 0, count: null, now: null, next: null, missed: {}, stop: false};
const talkUrl = b => b.self ? '' : `http://${b.address || b.name + '.local'}`;
async function loadTalk(fresh) {
  talk.loading = true;
  try {
    const [peers, scenes, mine] = await Promise.all([api('peers' + (fresh ? '?fresh=1' : '')), talk.built ?? fetch('/conversations.json').then(r => r.json()), api('scenes')]);
    talk.built = scenes; talk.mine = mine.scenes ?? [];
    mixScenes();
    const found = [{name: S.settings.name, self: true}, ...peers.peers.map(p => ({name: p.name, address: p.address}))];
    await Promise.all(found.map(async b => {
      try { b.state = await (await fetch(talkUrl(b) + '/api/state', {signal: AbortSignal.timeout(4000)})).json(); } catch { b.off = true; return; }
      // To draw its face here, the app needs its character, which may be one only that buddy has.
      const c = b.state.character;
      if (c && !S.chars[c]) try { S.chars[c] = await (await fetch(talkUrl(b) + '/api/characters/' + c, {signal: AbortSignal.timeout(4000)})).json(); } catch { /* drawn blank */ }
    }));
    const before = (talk.buddies ?? []).map(b => b.name);  // keep the order already seen
    talk.buddies = found.sort((a, b) => ((before.indexOf(a.name) + 1) || 99) - ((before.indexOf(b.name) + 1) || 99));
  } catch (e) { toast(e.message); talk.buddies ??= []; }
  talk.loading = false;
  route()[0] === 'play' && render();
}
// The built-in scenes and the owner's, theirs replacing one with the same id.
function mixScenes() {
  const own = new Set(talk.mine.map(s => s.id));
  talk.scenes = [...talk.mine.map(s => ({...s, mine: true})), ...talk.built.scenes.filter(s => !own.has(s.id))];
}
const known = () => ({states: new Set(Object.keys(S.catalog.states)), gestures: new Set(Object.keys(S.catalog.gestures)), characters: null});
async function saveMine(list, done) {
  if (list.length) await api('scenes', {about: 'Your own scenes for Conversations, in the conversations.json format.', scenes: list}, 'PUT');
  else await api('scenes', undefined, 'DELETE');
  talk.mine = list; mixScenes(); render(); toast(done);
}
async function upload(file) {
  let data;
  try { data = JSON.parse(await file.text()); } catch { return toast("That file isn't JSON."); }
  const problems = checkScenes(data, known());
  if (problems.length) { talk.problems = problems; render(); return toast(`${problems.length} problem${problems.length > 1 ? 's' : ''} in that file; nothing was added.`); }
  talk.problems = null;
  const ids = new Set(data.scenes.map(s => s.id)), list = [...talk.mine.filter(s => !ids.has(s.id)), ...data.scenes.map(({mine, ...s}) => s)];
  if (JSON.stringify({scenes: list}).length > 32000) return toast('That is more than this buddy can keep: remove some of your scenes first.');
  try { await saveMine(list, `Added ${data.scenes.length} scene${data.scenes.length > 1 ? 's' : ''}.`); } catch (e) { toast(e.message); }
}
function download(list, name) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([JSON.stringify({scenes: list.map(({mine, ...s}) => s)}, null, 1)], {type: 'application/json'}));
  a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

// Staging a show: the owner casts a buddy in each role, or leaves the role to a person, and lines everyone up left to
// right as the camera sees them. talk.show is {id, cast: {part: buddy name, or null for a person}, order: [parts]},
// kept on this phone for each scene, so the same buddy plays the wizard next time.
const scene = () => talk.scenes?.find(s => s.id === talk.show?.id);
const reachable = () => (talk.buddies ?? []).filter(b => !b.off);
const keep = (k, v) => { try { localStorage[k] = JSON.stringify(v); } catch { /* private browsing */ } };
const kept = k => { try { return JSON.parse(localStorage[k] ?? 'null'); } catch { return null; } };
function openShow(id) {
  const s = talk.scenes.find(x => x.id === id); if (!s) return;
  const parts = Object.keys(s.parts), here = reachable(), names = here.map(b => b.name), was = kept('talk.show.' + id);
  let cast, order;
  if (was?.cast) {
    const used = new Set();
    cast = Object.fromEntries(parts.map(p => { const n = was.cast[p]; return [p, names.includes(n) && !used.has(n) && used.add(n) ? n : null]; }));
    order = Array.isArray(was.order) && was.order.length === parts.length && parts.every(p => was.order.includes(p)) ? was.order : null;
  } else {
    // A new show starts from where the buddies stood last time: that is the desk, not the scene.
    const desk = kept('talk.desk') ?? [], at = n => (desk.indexOf(n) + 1) || 99;
    here.sort((a, b) => at(a.name) - at(b.name)); names.sort((a, b) => at(a) - at(b));
    const got = suggestCast(s, here.map(b => ({character: b.state?.character})));
    cast = Object.fromEntries(parts.map(p => [p, got[p] == null ? null : names[got[p]]]));
  }
  // People stand after the buddies, unless the owner placed them.
  order ??= [...parts].sort((a, b) => (cast[a] ? names.indexOf(cast[a]) : 99 + parts.indexOf(a)) - (cast[b] ? names.indexOf(cast[b]) : 99 + parts.indexOf(b)));
  talk.show = {id, cast, order}; talk.pick = null; talk.missed = {}; talk.dress = false;
  render(); scrollTo(0, 0);
}
// Kept when the owner changes something, never merely on opening: a buddy asleep today keeps its role for tomorrow.
function saveShow() {
  const {id, cast, order} = talk.show, placed = order.map(p => cast[p]).filter(Boolean);
  keep('talk.show.' + id, {cast, order});
  keep('talk.desk', [...placed, ...(kept('talk.desk') ?? []).filter(n => !placed.includes(n))]);
}
// A buddy goes to a role, or "off" stage. One already in that role swaps places with it, or leaves the stage.
function place(name, to) {
  const c = talk.show.cast, from = Object.keys(c).find(p => c[p] === name);
  if (to === 'off') { if (from) c[from] = null; }
  else if (to in c) { const there = c[to]; c[to] = name; if (from && from !== to) c[from] = there; }
  talk.pick = null; saveShow(); render();
}
// Moves a part in the line up to where another stands, before it or after it.
function moveSlot(part, to, after) {
  const o = talk.show.order.filter(p => p !== part), i = o.indexOf(to);
  if (i < 0 || part === to) return;
  o.splice(after ? i + 1 : i, 0, part); talk.show.order = o; saveShow(); render();
}

// Dragging, with a finger or a mouse: a copy of the card follows the pointer and the card under it, if it takes the
// drop, lights up. The page may draw itself again meanwhile (a line plays, a buddy changes), so a drop is resolved by
// what is under the pointer when it lifts, by name and role, never by the element picked up.
let drag = null, dragged = 0;
function dragging() {
  const over = e => { const t = document.elementFromPoint(e.clientX, e.clientY)?.closest('[data-drop]'); return t && t.dataset.drop.split(' ').includes(drag.kind) ? t : null; };
  const light = t => { for (const x of document.querySelectorAll('.tk-over')) if (x !== t) x.classList.remove('tk-over'); t?.classList.add('tk-over'); };
  const end = () => { clearInterval(drag?.scroll); drag?.ghost?.remove(); light(null); drag = null; };
  // Held near the top or bottom of the screen, the page scrolls, to reach a role or the line up out of sight.
  const edge = () => { if (!drag?.at) return; const y = drag.at.clientY, h = innerHeight, d = y < 70 ? -1 : y > h - 70 ? 1 : 0; if (d) { scrollBy(0, d * 14); light(over(drag.at)); } };
  document.addEventListener('pointerdown', e => {
    const el = e.target.closest('[data-drag]');
    if (!el || e.button || talk.playing || e.target.closest('button:not([data-drag])')) return;
    drag = {el, kind: el.dataset.drag, v: el.dataset.v, x: e.clientX, y: e.clientY, ghost: null};
  });
  document.addEventListener('pointermove', e => {
    if (!drag) return;
    if (!drag.ghost) {
      if (Math.hypot(e.clientX - drag.x, e.clientY - drag.y) < 8) return;
      const g = drag.ghost = drag.el.cloneNode(true), from = drag.el.querySelectorAll('canvas');
      g.querySelectorAll('canvas').forEach((c, i) => { c.width = from[i].width; c.height = from[i].height; c.getContext('2d').drawImage(from[i], 0, 0); });
      g.classList.add('tk-ghost'); g.style.width = drag.el.offsetWidth + 'px';
      document.body.append(g);
      drag.scroll = setInterval(edge, 30);
    }
    e.preventDefault(); drag.at = {clientX: e.clientX, clientY: e.clientY};
    drag.ghost.style.left = e.clientX + 'px'; drag.ghost.style.top = e.clientY + 'px';
    light(over(e));
  });
  document.addEventListener('pointerup', e => {
    if (!drag) return;
    const d = drag, t = d.ghost && over(e);
    end();
    if (!d.ghost) return;
    dragged = Date.now();
    if (!t || !talk.show) return;
    if (d.kind === 'buddy') place(d.v, t.dataset.v);
    else { const r = t.getBoundingClientRect(); moveSlot(d.v, t.dataset.v, e.clientX > r.left + r.width / 2); }
  });
  document.addEventListener('pointercancel', end);
}
// The page's own look: app.css counts against the app's budget, this module doesn't.
function styles() {
  if (document.getElementById('talkcss')) return;
  const css = document.createElement('style'); css.id = 'talkcss';
  css.textContent = `.tk-tok{display:grid;justify-items:center;gap:2px;padding:6px;width:96px;border-radius:14px;border:1.5px solid var(--line);background:var(--card);color:var(--ink);font-size:14.5px;line-height:1.25;text-align:center;touch-action:none;user-select:none;-webkit-user-select:none;cursor:grab}
.tk-tok canvas,.tk-who{width:60px;height:60px;border-radius:12px;display:block}.tk-who{display:grid;place-items:center;background:var(--accbg);color:var(--acc)}.tk-who svg{width:36px;height:36px;fill:none;stroke:currentColor;stroke-width:1.6}
.tk-tok.tk-pick{outline:3px solid var(--acc);outline-offset:2px}.tk-tok.tk-off{opacity:.5;cursor:default}
.tk-roles{display:grid;gap:10px;grid-template-columns:repeat(auto-fill,minmax(108px,1fr))}
.tk-role{display:grid;justify-items:center;align-content:start;gap:4px;padding:8px 4px;border:1.5px dashed var(--edge);border-radius:var(--r);text-align:center;cursor:pointer}
.tk-role b{font-size:17px}.tk-role small{color:var(--mute)}
.tk-bench{display:flex;flex-wrap:wrap;gap:8px;min-height:84px;padding:8px;border:1.5px dashed var(--line);border-radius:var(--r)}
.tk-line{display:flex;flex-wrap:wrap;gap:6px;padding:6px 2px}.tk-slot{display:grid;justify-items:center;gap:4px}
.tk-slot .tk-tok{width:76px;font-size:13.5px}.tk-slot .tk-tok canvas,.tk-slot .tk-who{width:48px;height:48px}.tk-slot .row{gap:4px}.tk-slot .tk-tok :is(b,small){max-width:100%;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.tk-slot .row button{min-height:36px;padding:0 9px}.tk-free{min-height:32px!important;padding:0 10px!important;font-size:13.5px!important;border:0!important}
.tk-over{background:var(--accbg)!important;border-color:var(--acc)!important}
.tk-ghost{position:fixed;z-index:50;pointer-events:none;transform:translate(-50%,-50%) scale(1.06);box-shadow:0 12px 30px -6px #0006;opacity:.95}
.tk-now{outline:3px solid var(--acc);outline-offset:2px}
.tk-prompt{position:sticky;top:72px;z-index:5;display:grid;gap:4px;padding:14px;border-radius:var(--r);background:var(--accbg);box-shadow:0 8px 20px -10px #0005}.tk-prompt q{font-size:22px;font-weight:600;quotes:"“" "”"}.tk-prompt small q{font-size:inherit}
.tk-chips{display:flex;flex-wrap:wrap;gap:6px}`;
  document.head.append(css);
}

const PERSON = '<svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="8" r="4"/><path d="M4 21c0-4.4 3.6-7 8-7s8 2.6 8 7"/></svg>';
const nameOf = c => S.chars[c]?.name ?? c;
// A buddy's card: its own face as it is now, and its name.
const token = (b, still) => `<div class="tk-tok${talk.pick === b.name ? ' tk-pick' : ''}${b.off ? ' tk-off' : ''}" ${b.off || still ? 'style="cursor:default"' : `data-drag="buddy" data-v="${esc(b.name)}" data-do="talkpick"`}>
  <canvas data-face="${esc(b.state?.character ?? '')}" data-state="happy" aria-hidden="true"></canvas><b>${esc(b.name)}</b><small class="mute">${b.off ? "Can't reach it" : esc(nameOf(b.state?.character))}</small></div>`;
const person = label => `<div class="tk-tok" style="cursor:default"><span class="tk-who">${PERSON}</span><b>A person</b><small class="mute">${esc(label)}</small></div>`;

const page = () => {
  if (!talk.buddies && !talk.loading) loadTalk(true);
  if (talk.show && !scene()) talk.show = null;
  return `<div class="stack">${back('play', 'Play')}<div class="tight"><h1>Conversations</h1><p class="mute">Buddies act out a scene together, looking at whoever is talking. Pick a script, give each role a buddy (or a person), line everyone up as the camera sees them, and press play.</p></div>
  ${talk.show ? stage() : scripts()}</div>`;
};
function scripts() {
  const here = reachable();
  return `<section class="card"><h2>Buddies here</h2>
   ${!talk.buddies ? '<p class="mute">Looking for buddies…</p>' : `<div class="row">${talk.buddies.map(b => token(b, true)).join('')}</div>`}
   ${talk.buddies && here.length < 2 ? '<p class="mute">Others on the same Wi-Fi show up by themselves; they need firmware from December 2026 or later. A person can play any role a buddy doesn\'t.</p>' : ''}
   <div class="row"><button data-do="talkfind" ${talk.loading ? 'disabled' : ''}>Look again</button></div></section>
  <section class="card"><h2>Scripts</h2>
   ${(talk.scenes ?? []).map(s => `<div class="stack tight" style="padding:.5em 0;border-top:1px solid var(--line)"><b>${esc(s.title)}${s.mine ? ' <span class="pill">Yours</span>' : ''}</b><span class="mute">${esc(s.blurb)}</span>
    <div class="tk-chips">${Object.values(s.parts).map(p => `<span class="pill">${esc(p.label)}</span>`).join('')}</div>
    <div class="row"><button class="primary" data-do="talkstage" data-v="${esc(s.id)}" ${talk.buddies ? '' : 'disabled'}>Stage it</button>${s.mine ? `<button class="quiet" data-do="talkremove" data-v="${esc(s.id)}">Remove</button>` : ''}</div></div>`).join('') || '<p class="mute">Loading…</p>'}
   <h3>Your own scenes</h3><p class="mute">Write scenes in the same format as the built-in ones and upload the file: they stay on this buddy, for any phone or laptop to play. A scene with the same id as one already here replaces it.</p>
   <div class="row"><label class="btn">Upload scenes<input type="file" accept=".json,application/json" hidden data-change="talkupload"></label>
    <button data-do="talkdownload" data-v="built">Download the built-in ones</button>${talk.mine.length ? '<button data-do="talkdownload" data-v="mine">Download yours</button>' : ''}</div>
   ${talk.problems ? `<div class="stack tight"><b>Nothing was added. Fix these and upload again:</b><ul>${talk.problems.slice(0, 12).map(p => `<li>${esc(p)}</li>`).join('')}</ul>${talk.problems.length > 12 ? `<small class="mute">and ${talk.problems.length - 12} more</small>` : ''}</div>` : ''}</section>`;
}
function stage() {
  const s = scene(), {cast, order} = talk.show, playing = !!talk.playing, by = name => talk.buddies.find(b => b.name === name);
  const bench = talk.buddies.filter(b => !Object.values(cast).includes(b.name)), cast_ = Object.values(cast).filter(Boolean).length;
  const speaking = talk.now ? (talk.now.who === '*' ? order : [talk.now.who]) : [];
  const hint = p => s.parts[p].character && S.chars[s.parts[p].character] ? `<small>suits ${esc(nameOf(s.parts[p].character))}</small>` : '';
  const role = p => `<div class="tk-role" data-drop="buddy" data-v="${p}" data-do="talkput"><b>${esc(s.parts[p].label)}</b>${hint(p)}
    ${cast[p] && by(cast[p]) ? token(by(cast[p])) + (playing ? '' : `<button class="quiet tk-free" data-do="talkfree" data-v="${p}">A person instead</button>`) : person('plays this')}</div>`;
  const slot = (p, i) => { const b = cast[p] && by(cast[p]);
    return `<div class="tk-slot" data-drop="slot" data-v="${p}"><div class="${speaking.includes(p) ? 'tk-now' : ''}" style="border-radius:14px">${b
      ? `<div class="tk-tok" data-drag="slot" data-v="${p}"><canvas data-face="${esc(b.state?.character ?? '')}" data-state="happy" aria-hidden="true"></canvas><b>${esc(s.parts[p].label)}</b><small class="mute">${esc(b.name)}</small></div>`
      : `<div class="tk-tok" data-drag="slot" data-v="${p}"><span class="tk-who">${PERSON}</span><b>${esc(s.parts[p].label)}</b><small class="mute">A person</small></div>`}</div>
     <div class="row"><button data-do="talkshift" data-v="${p}" data-d="-1" ${i === 0 || playing ? 'disabled' : ''} aria-label="Move ${esc(s.parts[p].label)} left">←</button><button data-do="talkshift" data-v="${p}" data-d="1" ${i === order.length - 1 || playing ? 'disabled' : ''} aria-label="Move ${esc(s.parts[p].label)} right">→</button></div></div>`; };
  const people = order.filter(p => !cast[p]), line = l => l && `<b>${l.who === '*' ? 'Everyone' : esc(s.parts[l.who].label)}</b>${l.say ? ` <q>${esc(l.say)}</q>` : ` <span class="mute">(${esc(l.state ?? l.gesture ?? 'a pause')})</span>`}`;
  const forPerson = l => l && (l.who === '*' ? people.length : people.includes(l.who));
  return `<div class="row"><button data-do="talkclose" ${playing ? 'disabled' : ''}>← All scripts</button></div>
  <div class="tight"><h2>${esc(s.title)}</h2><p class="mute">${esc(s.blurb)}</p></div>
   ${playing ? `<div class="tk-prompt" aria-live="polite">${talk.line ? `<small class="mute">Line ${talk.line} of ${s.lines.length}${forPerson(talk.now) ? ' · <b>say it now</b>' : ''}</small><div>${line(talk.now)}</div>` : `<b>Starting in ${esc(talk.count ?? '3')}…</b>`}
    ${forPerson(talk.next) ? `<small class="mute">${talk.next === s.lines[talk.line] ? '<b>Up next:</b>' : 'Next for a person:'} ${line(talk.next)}</small>` : ''}</div>` : ''}
  <section class="card"><h2>Cast</h2><p class="mute small">Drag a buddy onto a role, or tap the buddy and then the role. A role without a buddy is played by a person: their lines show below as the scene plays. A buddy keeps its own face.</p>
   <div class="tk-roles">${Object.keys(s.parts).map(role).join('')}</div>
   <h3>Offstage</h3><div class="tk-bench" data-drop="buddy" data-v="off" data-do="talkput">${bench.map(b => token(b)).join('') || '<span class="mute small">Everyone has a role.</span>'}</div></section>
  <section class="card"><h2>Line up, left to right</h2><p class="mute small">As the camera sees them, people too: everyone looks toward whoever is talking. Drag to reorder, or use the arrows.</p>
   <div class="tk-line">${order.map(slot).join('')}</div>
   ${Object.values(s.parts).some(p => p.character) ? `<label class="switch"><span>Dress buddies as their roles<small>Each buddy puts on the character its role suits for the scene, then goes back. Off, every buddy stays as it is.</small></span><input type="checkbox" data-do="talkdress" ${talk.dress ? 'checked' : ''} ${playing ? 'disabled' : ''}></label>` : ''}
   <div class="row">${playing ? '<button class="danger" data-do="talkstop">Stop</button>' : `<button class="primary" data-do="talkplay" ${cast_ ? '' : 'disabled'}>Play</button>`}${cast_ ? '' : '<span class="mute small">Give at least one role a buddy.</span>'}</div>
   ${Object.keys(talk.missed).length ? `<p class="mute">Missed lines: ${Object.entries(talk.missed).map(([k, v]) => `${esc(k)} ${v}`).join(', ')}. Is it asleep, in focus time or off the network?</p>` : ''}</section>`;
}

// A suggested cast: {part: index into `buddies`, or null for a person}. `buddies` are left to right, each {character,
// drawn}. Only a suggestion, which the owner changes by hand: a part goes first to a board already showing its role's
// character, then the rest to the other boards left to right, then to drawn buddies; parts left over go to people.
export function suggestCast(scene, buddies) {
  const parts = Object.keys(scene.parts), got = {}, free = buddies.map((b, i) => i);
  const take = i => free.splice(free.indexOf(i), 1)[0];
  for (const p of parts) {
    const c = scene.parts[p].character, i = free.find(i => !buddies[i].drawn && c && buddies[i].character === c);
    if (i !== undefined) got[p] = take(i);
  }
  const rest = free.filter(i => !buddies[i].drawn).concat(free.filter(i => buddies[i].drawn));
  for (const p of parts) if (!(p in got)) got[p] = rest.length ? rest.shift() : null;
  return got;
}

// A scene as timed cues, for the app and tools/stage.mjs alike: {ms, line, send: {part: express message}}, a countdown
// first, then one per line. `slot` is where each part's buddy stands, people included, from the line up: the parts are spread
// left to right in that order. `gesture(f)` says whether a reaction is a gesture; `wear(part)` is the character a
// part's buddy should put on, or none to stay as it is.
export function* cues(scene, slot, gesture, wear = () => null) {
  const parts = Object.keys(scene.parts), n = parts.length, order = [...parts].sort((a, b) => slot[a] - slot[b]);
  const at = Object.fromEntries(order.map((p, i) => [p, n < 2 ? 0 : -1 + 2 * i / (n - 1)]));
  const toward = (from, to) => ({x: Math.max(-1, Math.min(1, (at[to] - at[from]) * .9)), y: 0});
  // "each other", on a line for everyone: each looks toward the middle of the others.
  const others = p => ({x: Math.max(-1, Math.min(1, (parts.filter(q => q !== p).reduce((t, q) => t + at[q], 0) / (n - 1) - at[p]) * .9)), y: 0});
  const feel = Object.fromEntries(parts.map(p => [p, 'neutral'])), dress = p => wear(p) ? {character: wear(p)} : {};
  for (const count of ['3', '2', '1'])  // the camera is rolling before anyone speaks
    yield {ms: 1000, line: 0, send: Object.fromEntries(parts.map(p => [p, {state: 'neutral', caption: count, gaze: {x: 0, y: 0}, ...dress(p)}]))};
  let last = null;
  for (const [i, line] of scene.lines.entries()) {
    const ms = line.ms ?? Math.max(1200, (line.say?.length ?? 0) * 60 + 700), all = line.who === '*', speakers = all ? parts : [line.who];
    for (const p of speakers) if (line.state) feel[p] = line.state;
    const nudge = {};  // a listener's gesture, such as a nod while the other talks
    for (const [p, f] of Object.entries(line.react ?? {})) if (gesture(f)) nudge[p] = f; else feel[p] = f;
    const target = all || line.look === 'camera' || line.look === 'each other' ? null : line.to ?? line.look ?? (last && last !== line.who ? last : null);
    yield {ms, line: i + 1, send: Object.fromEntries(parts.map(p => [p, speakers.includes(p)
      ? {state: feel[p], ...(line.say && {caption: line.say, speak: {mode: 'babble', duration_ms: ms - 250}}), ...(line.gesture && {gesture: line.gesture}), gaze: all && line.look === 'each other' && n > 1 ? others(p) : target && target !== p ? toward(p, target) : {x: 0, y: 0}, ...dress(p)}
      : {state: feel[p], gaze: toward(p, all ? p : line.who), ...(nudge[p] && {gesture: nudge[p]}), ...dress(p)}]))};
    if (!all) last = line.who;
  }
}

async function playTalk() {
  const s = scene(), {cast, order} = talk.show, parts = Object.keys(s.parts);
  const by = Object.fromEntries(parts.map(p => [p, cast[p] ? reachable().find(b => b.name === cast[p]) : null])), played = parts.filter(p => by[p]);
  if (!played.length) return toast('Give at least one role a buddy.');
  const slot = Object.fromEntries(order.map((p, i) => [p, i])), dress = talk.dress, people = parts.filter(p => !by[p]);
  const send = (p, msg) => { const b = by[p];
    return fetch(talkUrl(b) + '/api/express', {method: 'POST', headers: {'Content-Type': 'application/json'}, signal: AbortSignal.timeout(3000), body: JSON.stringify({...msg, caller: 'Conversation'})})
      .then(r => { if (!r.ok) throw 0; }).catch(() => { talk.missed[b.name] = (talk.missed[b.name] ?? 0) + 1; }); };
  // What each showed just now, to put back afterwards.
  const before = Object.fromEntries(await Promise.all(played.map(async p => [p, await fetch(talkUrl(by[p]) + '/api/state', {signal: AbortSignal.timeout(3000)}).then(r => r.json(), () => by[p].state)])));
  const wear = p => dress ? s.parts[p].character ?? null : null, mine = l => l && (l.who === '*' ? people.length : people.includes(l.who));
  talk.playing = s; talk.line = 0; talk.now = talk.next = null; talk.missed = {}; talk.stop = false; render();
  try {
    for (const cue of cues(s, slot, f => !!S.catalog.gestures[f], wear)) {
      if (cue.line) { talk.line = cue.line; talk.count = null; talk.now = s.lines[cue.line - 1]; talk.next = s.lines.slice(cue.line).find(mine) ?? null; }
      else { talk.count = Object.values(cue.send)[0].caption; talk.next = s.lines.find(mine) ?? null; }
      render();
      const started = Date.now();
      await Promise.all(played.map(p => send(p, cue.send[p])));
      await sleep(Math.max(0, cue.ms - (Date.now() - started))); if (talk.stop) return;
    }
    await sleep(1200);
  } finally {  // everyone goes back to what it showed; its character too, only if the show dressed it
    await Promise.all(played.map(p => before[p] && send(p, {state: before[p].requested_state ?? before[p].state ?? 'neutral', ...(before[p].intensity != null && {intensity: before[p].intensity}), ...(dress && {character: before[p].character})})));
    talk.playing = null; talk.now = talk.next = talk.count = null; render();
  }
}
