// Conversations between buddies, for filming (plans/conversations-plan.md): the page that conducts. Each buddy only
// shows faces, sent to it as ordinary POST /api/express; the scenes are in conversations.json. The app loads this
// module when Conversations is first opened, outside its size budget, and hands it what it needs.
let app, S, api, esc, back, render, route, toast, sleep;

export function start(given) {
  app = given;
  ({S, api, esc, back, render, route, toast, sleep} = given);
  Object.assign(app.DO, {
    talkfind: () => loadTalk(true),
    talkmove: (v, el) => { const i = +v, j = i + +el.dataset.d, l = talk.buddies; [l[i], l[j]] = [l[j], l[i]]; render(); },
    talkplay: id => { const s = talk.scenes.find(x => x.id === id); if (s) playTalk(s); },
    talkstop: () => { talk.stop = true; },
    talkupload: (v, el) => { const f = el.files?.[0]; el.value = ''; if (f) upload(f); },
    talkremove: id => saveMine(talk.mine.filter(s => s.id !== id), 'Removed.').catch(e => toast(e.message)),
    talkdownload: v => download(v === 'mine' ? talk.mine : talk.built.scenes, v === 'mine' ? 'my-scenes.json' : 'conversations.json'),
  });
  addEventListener('hashchange', () => { if (talk.playing && !location.hash.includes('play/talk')) talk.stop = true; });  // leaving stops the scene
  return page;
}

// The rules for a scene, shared with test/conversations_check.mjs: problems as "<scene>: <what>", or none. `known` has
// the feelings, gestures and characters as Sets; a character a buddy doesn't have just isn't worn.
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
      if (!p?.label) fail(s.id, `part ${k} needs a label`);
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

const talk = {buddies: null, scenes: null, built: null, mine: [], playing: null, line: 0, missed: {}, stop: false};
const talkUrl = b => b.self ? '' : `http://${b.address || b.name + '.local'}`;
async function loadTalk(fresh) {
  talk.loading = true;
  try {
    const [peers, scenes, mine] = await Promise.all([api('peers' + (fresh ? '?fresh=1' : '')), talk.built ?? fetch('/conversations.json').then(r => r.json()), api('scenes')]);
    talk.built = scenes; talk.mine = mine.scenes ?? [];
    mixScenes();
    const found = [{name: S.settings.name, self: true}, ...peers.peers.map(p => ({name: p.name, address: p.address}))];
    await Promise.all(found.map(async b => { try { b.state = await (await fetch(talkUrl(b) + '/api/state', {signal: AbortSignal.timeout(4000)})).json(); } catch { b.off = true; } }));
    const before = (talk.buddies ?? []).map(b => b.name);  // keep the places already chosen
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

const page = () => {
  if (!talk.buddies && !talk.loading) loadTalk(true);
  const here = (talk.buddies ?? []).filter(b => !b.off), n = here.length;
  const who = b => b.state ? esc(S.chars[b.state.character]?.name ?? b.state.character) : '';
  const scenes = (talk.scenes ?? []).filter(s => Object.keys(s.parts).length <= Math.max(n, 1));
  const cast = s => { const got = castParts(s, here.map(b => ({character: b.state?.character})));
    return Object.entries(s.parts).map(([k, p]) => `${esc(p.label)} → <b>${got ? esc(here[got[k]].name) : '?'}</b>`).join(' · '); };
  return `<div class="stack">${back('play', 'Play')}<div class="tight"><h1>Conversations</h1><p class="mute">Buddies on this network act out a scene, looking at whoever is talking. Place them as the camera sees them, left to right, then press play.</p></div>
  <section class="card"><h2>On stage, left to right</h2>
   ${!talk.buddies ? '<p class="mute">Looking for buddies…</p>' : talk.buddies.map((b, i) => `<div class="row" style="align-items:center"><span style="min-width:10em"><b>${esc(b.name)}</b>${b.self ? ' <span class="pill">This one</span>' : ''}<br><small class="mute">${b.off ? "Can't reach it" : who(b)}</small></span>
    <button data-do="talkmove" data-v="${i}" data-d="-1" ${i === 0 || talk.playing ? 'disabled' : ''} aria-label="Move left">←</button><button data-do="talkmove" data-v="${i}" data-d="1" ${i === talk.buddies.length - 1 || talk.playing ? 'disabled' : ''} aria-label="Move right">→</button></div>`).join('')}
   ${talk.buddies && n < 2 ? '<p class="mute">Only one buddy here. Others on the same Wi-Fi show up by themselves; they need firmware from December 2026 or later.</p>' : ''}
   <div class="row"><button data-do="talkfind" ${talk.loading || talk.playing ? 'disabled' : ''}>Look again</button></div></section>
  <section class="card"><h2>Scenes</h2>
   ${talk.playing ? `<p><b>Playing ${esc(talk.playing.title)}</b>, line ${talk.line} of ${talk.playing.lines.length}</p><div class="row"><button class="danger" data-do="talkstop">Stop</button></div>` : ''}
   ${scenes.map(s => `<div class="stack tight" style="padding:.5em 0;border-top:1px solid var(--line, #ddd)"><b>${esc(s.title)}${s.mine ? ' <span class="pill">Yours</span>' : ''}</b><span class="mute">${esc(s.blurb)}</span><small>${cast(s)}</small>
    <div class="row"><button class="primary" data-do="talkplay" data-v="${esc(s.id)}" ${talk.playing || n < Object.keys(s.parts).length ? 'disabled' : ''}>Play</button>${s.mine ? `<button class="quiet" data-do="talkremove" data-v="${esc(s.id)}">Remove</button>` : ''}</div></div>`).join('') || '<p class="mute">Loading…</p>'}
   <h3>Your own scenes</h3><p class="mute">Write scenes in the same format as the built-in ones and upload the file: they stay on this buddy, for any phone or laptop to play. A scene with the same id as one already here replaces it.</p>
   <div class="row"><label class="btn">Upload scenes<input type="file" accept=".json,application/json" hidden data-change="talkupload"></label>
    <button data-do="talkdownload" data-v="built">Download the built-in ones</button>${talk.mine.length ? '<button data-do="talkdownload" data-v="mine">Download yours</button>' : ''}</div>
   ${talk.problems ? `<div class="stack tight"><b>Nothing was added. Fix these and upload again:</b><ul>${talk.problems.slice(0, 12).map(p => `<li>${esc(p)}</li>`).join('')}</ul>${talk.problems.length > 12 ? `<small class="mute">and ${talk.problems.length - 12} more</small>` : ''}</div>` : ''}
   ${Object.keys(talk.missed).length ? `<p class="mute">Missed lines: ${Object.entries(talk.missed).map(([k, v]) => `${esc(k)} ${v}`).join(', ')}. Is it asleep, in focus time or off the network?</p>` : ''}</section></div>`;
};
// Which buddy plays each part: {part: index into `buddies`}, or null if there are too few. `buddies` are left to right
// as placed, each {character, drawn}. A board always stays the character it is, since a buddy may be dressed for it (a
// wizard's hat, a hunter's cap): a part goes first to a board already that part's character, then the rest to the
// other boards left to right, then to drawn buddies, which wear their part's character.
export function castParts(scene, buddies) {
  const parts = Object.keys(scene.parts), got = {}, free = buddies.map((b, i) => i);
  const take = i => free.splice(free.indexOf(i), 1)[0];
  for (const p of parts) {
    const c = scene.parts[p].character, i = free.find(i => !buddies[i].drawn && c && buddies[i].character === c);
    if (i !== undefined) got[p] = take(i);
  }
  const rest = free.filter(i => !buddies[i].drawn).concat(free.filter(i => buddies[i].drawn));
  for (const p of parts) if (!(p in got)) { if (!rest.length) return null; got[p] = rest.shift(); }
  return got;
}

// A scene as timed cues, for the app and tools/stage.mjs alike: {ms, line, send: {part: express message}}, a countdown
// first, then one per line. `slot` is where each part's buddy stands, as castParts gives it: the parts are spread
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

async function playTalk(scene) {
  const parts = Object.keys(scene.parts), here = talk.buddies.filter(b => !b.off);
  const got = castParts(scene, here.map(b => ({character: b.state?.character}))), cast = parts.map(p => here[got[p]]);
  const send = (p, msg) => { const b = cast[parts.indexOf(p)];
    return fetch(talkUrl(b) + '/api/express', {method: 'POST', headers: {'Content-Type': 'application/json'}, signal: AbortSignal.timeout(3000), body: JSON.stringify({...msg, caller: 'Conversation'})})
      .then(r => { if (!r.ok) throw 0; }).catch(() => { talk.missed[b.name] = (talk.missed[b.name] ?? 0) + 1; }); };
  const before = cast.map(b => b.state);
  talk.playing = scene; talk.line = 0; talk.missed = {}; talk.stop = false; render();
  try {
    for (const cue of cues(scene, got, f => !!S.catalog.gestures[f])) {
      if (cue.line) { talk.line = cue.line; render(); }
      const started = Date.now();
      await Promise.all(Object.entries(cue.send).map(([p, msg]) => send(p, msg)));
      await sleep(Math.max(0, cue.ms - (Date.now() - started))); if (talk.stop) return;
    }
    await sleep(1200);
  } finally {  // everyone goes back to what it showed
    await Promise.all(parts.map((p, i) => before[i] && send(p, {state: before[i].requested_state ?? before[i].state ?? 'neutral', character: before[i].character})));
    talk.playing = null; render();
  }
}
