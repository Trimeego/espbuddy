// Plays Conversations scenes on a cast of real buddies and drawn ones together, so a scene for three or four can be
// filmed with only one or two boards: the drawn buddies are faces in a Chrome window (tools/stage/), drawn by the
// Lab's code and sent the same messages the boards get, from the same timeline the app uses (cues in web/talk.js).
//
//   node tools/stage.mjs [scene ids… | all] [--cast espbuddy.local,drawn,drawn] [--gap 3]
//   node tools/stage.mjs <scene id> --cast A=wiz-buddy@192.168.4.24,C=person,B=espbuddy.local
//
// --cast lists who stands where, left to right, as the camera sees them: a board (its address, or name@address),
// "drawn", or "person" for someone standing in, whom the buddies look at but who is sent nothing. Given as role=who,
// it casts each role (A, B…) as the app's stage does, in that order; given as a plain list, parts are suggested as the
// app suggests them (suggestCast in web/talk.js), and roles left over are played by people at the right end. Without
// --cast, the cast is espbuddy.local and the buddies it hears on the network, then drawn ones up to four.
// A board keeps its own face; a drawn buddy wears its role's character, or a spare one. Without scene ids, every
// scene for three or four is played.
// The drawn buddies share one window: put it beside the boards, after them. Ctrl-C stops, and the boards go back to
// what they showed. For checking, STAGE_SHOTS=<folder> runs the window headless and saves a picture of it per line.
import {readFileSync} from 'node:fs';
import {extname} from 'node:path';
import {chromium} from 'playwright-core';
import {suggestCast, cues, checkScenes} from '../web/talk.js';
import {saved, recipes} from '../test/vocabulary_from_lab.mjs';

const root = new URL('..', import.meta.url);
const args = process.argv.slice(2), flag = (name, fallback) => { const i = args.indexOf(name); return i < 0 ? fallback : args.splice(i, 2)[1]; };
const castArg = flag('--cast'), gap = +flag('--gap', 3) * 1000;
const vocabulary = saved(), characters = recipes(vocabulary);
const isGesture = f => f in vocabulary.gestures;
const library = JSON.parse(readFileSync(new URL('web/conversations.json', root)));
const problems = checkScenes(library, {states: new Set(Object.keys(vocabulary.states)), gestures: new Set(Object.keys(vocabulary.gestures)), characters: new Set(Object.keys(characters))});
if (problems.length) { console.log(problems.join('\n')); process.exit(1); }

const sleep = ms => new Promise(done => setTimeout(done, ms));
const get = (host, path) => fetch(`http://${host}/api/${path}`, {signal: AbortSignal.timeout(4000)}).then(r => r.json());

async function findCast() {
  if (castArg) return castArg.split(',').map(s => s.trim()).filter(Boolean);
  const first = 'espbuddy.local', boards = [first];
  try { for (const p of (await get(first, 'peers?fresh=1')).peers) boards.push(`${p.name}@${p.address || p.name + '.local'}`); }
  catch { console.log(`Can't reach ${first}; only drawn buddies will play. Name the boards with --cast.`); boards.length = 0; }
  return [...boards, ...Array(Math.max(0, 4 - boards.length)).fill('drawn')];
}

// A place is "drawn", "person", a host, or name@host as the peer list gives it; with role= in front, it plays that role.
const places = (await findCast()).map(s => { const [, role, who] = s.match(/^(?:([A-D])=)?(.*)$/); return {role, who}; });
const byRole = places.some(p => p.role);
if (byRole && places.some(p => !p.role)) { console.log('Give every place in --cast a role (A=…), or none.'); process.exit(2); }
const cast = places.filter(p => p.who !== 'person').map(({role, who}) => { const [name, host = name] = who.split('@'); return {role, name: name.replace(/\.local$/, ''), host, drawn: who === 'drawn'}; });
for (const b of cast.filter(b => !b.drawn)) {
  try { b.before = await get(b.host, 'state'); b.character = b.before.character; } catch { console.log(`Can't reach ${b.name}: is it awake and on this network?`); process.exit(1); }
}
const wanted = args.filter(a => !a.startsWith('--'));
const scenes = wanted.length && wanted[0] !== 'all'
  ? wanted.map(id => library.scenes.find(s => s.id === id) ?? (console.log(`No scene ${id}`), process.exit(2)))
  : library.scenes.filter(s => (wanted[0] === 'all' || Object.keys(s.parts).length > 2) && (byRole || Object.keys(s.parts).length <= cast.length));
for (const s of scenes) for (const p of places) if (p.role && !(p.role in s.parts)) { console.log(`${s.id} has no role ${p.role}.`); process.exit(2); }

// The drawn buddies' window, its files served from the repository at a made-up address.
const drawn = cast.filter(b => b.drawn);
let browser, page;
if (drawn.length) {
  const types = {'.html': 'text/html', '.js': 'text/javascript', '.ttf': 'font/ttf'};
  browser = await chromium.launch({channel: 'chrome', headless: !!process.env.STAGE_SHOTS, args: ['--window-size=1400,560']});
  page = await browser.newPage({viewport: null});
  await page.route('http://stage.test/**', route => {
    const path = new URL(route.request().url()).pathname;
    try { route.fulfill({body: readFileSync(new URL('.' + path, root)), contentType: types[extname(path)] ?? 'application/octet-stream'}); }
    catch { route.fulfill({status: 404}); }
  });
  page.on('pageerror', e => console.log('Stage page:', e.message));
  await page.goto('http://stage.test/tools/stage/index.html');
  await page.waitForFunction(() => window.stage);
  await page.evaluate(([v, c, n]) => window.stage.setup(v, c, n), [vocabulary, characters, drawn.map(() => 'classic_bot')]);
  drawn.forEach((b, i) => { b.tile = i; });
}

const missed = {};
const send = (b, msg) => b.drawn
  ? page.evaluate(([i, m]) => window.stage.express(i, m), [b.tile, msg])
  : fetch(`http://${b.host}/api/express`, {method: 'POST', headers: {'Content-Type': 'application/json'}, signal: AbortSignal.timeout(3000), body: JSON.stringify({...msg, caller: 'Conversation'})})
    .then(r => { if (!r.ok) throw 0; }).catch(() => { missed[b.name] = (missed[b.name] ?? 0) + 1; });

let stopping = false;
async function restore() {
  await Promise.all(cast.filter(b => b.before).map(b => send(b, {state: b.before.requested_state ?? b.before.state ?? 'neutral', intensity: b.before.intensity, character: b.before.character})));
  await browser?.close();
}
process.on('SIGINT', () => { if (stopping) process.exit(130); stopping = true; console.log('\nStopping.'); });

console.log(`Cast, left to right: ${places.map(p => (p.role ? p.role + '=' : '') + p.who.split('@')[0]).join(', ')}`);
try {
  for (const [k, scene] of scenes.entries()) {
    // Who plays each role (null: a person), and the line up: as given, or suggested with people at the right end.
    const parts = Object.keys(scene.parts);
    let by, slot;
    if (byRole) {
      by = Object.fromEntries(parts.map(p => [p, cast.find(b => b.role === p) ?? null]));
      const order = [...places.map(p => p.role), ...parts.filter(p => !places.some(x => x.role === p))];
      slot = Object.fromEntries(order.map((p, i) => [p, i]));
    } else {
      const got = suggestCast(scene, cast);
      by = Object.fromEntries(parts.map(p => [p, got[p] == null ? null : cast[got[p]]]));
      slot = Object.fromEntries(parts.map((p, i) => [p, got[p] ?? cast.length + i]));
    }
    // A buddy with no part this time sits it out, still looking on.
    const playing = new Set(Object.values(by));
    await Promise.all(cast.filter(b => !playing.has(b)).map(b => send(b, {state: 'neutral', gaze: {x: 0, y: 0}})));
    // A drawn buddy wears its part's character, or one no board is wearing, a different one for each drawn place.
    const spare = Object.keys(characters).filter(c => !cast.some(b => b.character === c) && !c.endsWith('_weather'));
    const wear = p => by[p]?.drawn ? scene.parts[p].character ?? spare[cast.indexOf(by[p]) % spare.length] : null;
    console.log(`${scene.title}: ${parts.map(p => `${scene.parts[p].label} → ${by[p] ? by[p].name + (by[p].drawn ? ` (${characters[wear(p)].name})` : '') : 'a person'}`).join(', ')}`);
    for (const cue of cues(scene, slot, isGesture, wear)) {
      const started = Date.now();
      if (cue.line && parts.some(p => !by[p])) { const l = scene.lines[cue.line - 1]; if (l.who === '*' || !by[l.who]) console.log(`  ${l.who === '*' ? 'Everyone' : scene.parts[l.who].label}: ${l.say ?? '…'}`); }
      await Promise.all(parts.filter(p => by[p]).map(p => send(by[p], cue.send[p])));
      if (process.env.STAGE_SHOTS && page && cue.line) { await sleep(Math.min(700, cue.ms * .5)); await page.screenshot({path: `${process.env.STAGE_SHOTS}/${scene.id}-${String(cue.line).padStart(2, '0')}.png`}); }
      await sleep(Math.max(0, cue.ms - (Date.now() - started)));
      if (stopping) break;
    }
    if (stopping) break;
    await sleep(k < scenes.length - 1 ? gap : 1200);
  }
} finally {
  await restore();
  if (Object.keys(missed).length) console.log(`Missed lines: ${Object.entries(missed).map(([k, v]) => `${k} ${v}`).join(', ')}`);
}
