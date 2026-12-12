// Plays Conversations scenes on a cast of real buddies and drawn ones together, so a scene for three or four can be
// filmed with only one or two boards: the drawn buddies are faces in a Chrome window (tools/stage/), drawn by the
// Lab's code and sent the same messages the boards get, from the same timeline the app uses (cues in web/talk.js).
//
//   node tools/stage.mjs [scene ids… | all] [--cast espbuddy.local,drawn,drawn] [--gap 3]
//
// --cast lists the buddies left to right, as the camera sees them: a board (its address, or name@address), or "drawn". Without it,
// the cast is espbuddy.local and the buddies it hears on the network, then drawn ones up to four. A board stays the
// character it is (it may be dressed for it): parts are cast as the app casts them (castParts in web/talk.js), to the
// board already that part's character first, then to the other boards, then to drawn buddies, which wear their part's
// character. Without scene ids, every scene for three or four is played.
// The drawn buddies share one window: put it beside the boards, after them. Ctrl-C stops, and the boards go back to
// what they showed. For checking, STAGE_SHOTS=<folder> runs the window headless and saves a picture of it per line.
import {readFileSync} from 'node:fs';
import {extname} from 'node:path';
import {chromium} from 'playwright-core';
import {castParts, cues, checkScenes} from '../web/talk.js';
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

// A place is "drawn", a host, or name@host as the peer list gives it.
const cast = (await findCast()).map(s => { const [name, host = name] = s.split('@'); return {name: name.replace(/\.local$/, ''), host, drawn: s === 'drawn'}; });
for (const b of cast.filter(b => !b.drawn)) {
  try { b.before = await get(b.host, 'state'); b.character = b.before.character; } catch { console.log(`Can't reach ${b.name}: is it awake and on this network?`); process.exit(1); }
}
const wanted = args.filter(a => !a.startsWith('--'));
const scenes = wanted.length && wanted[0] !== 'all'
  ? wanted.map(id => library.scenes.find(s => s.id === id) ?? (console.log(`No scene ${id}`), process.exit(2)))
  : library.scenes.filter(s => (wanted[0] === 'all' || Object.keys(s.parts).length > 2) && Object.keys(s.parts).length <= cast.length);
for (const s of scenes) if (Object.keys(s.parts).length > cast.length) { console.log(`${s.id} needs ${Object.keys(s.parts).length} buddies; the cast has ${cast.length}.`); process.exit(2); }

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

console.log(`Cast, left to right: ${cast.map(b => b.name).join(', ')}`);
try {
  for (const [k, scene] of scenes.entries()) {
    const parts = Object.keys(scene.parts), got = castParts(scene, cast), by = Object.fromEntries(parts.map(p => [p, cast[got[p]]]));
    // A buddy with no part this time sits it out, still looking on.
    const playing = new Set(Object.values(got));
    await Promise.all(cast.filter((b, i) => !playing.has(i)).map(b => send(b, {state: 'neutral', gaze: {x: 0, y: 0}})));
    // A drawn buddy wears its part's character, or one no board is wearing, a different one for each drawn place.
    const spare = Object.keys(characters).filter(c => !cast.some(b => b.character === c) && !c.endsWith('_weather'));
    const wear = p => by[p].drawn ? scene.parts[p].character ?? spare[cast.indexOf(by[p]) % spare.length] : null;
    console.log(`${scene.title}: ${parts.map(p => `${scene.parts[p].label} → ${by[p].name}${by[p].drawn ? ` (${characters[wear(p)].name})` : ''}`).join(', ')}`);
    for (const cue of cues(scene, got, isGesture, wear)) {
      const started = Date.now();
      await Promise.all(parts.map(p => send(by[p], cue.send[p])));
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
