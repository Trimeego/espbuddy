// Compares the device's face code with the Character Lab's: names, poses, motion and pictures.
// Usage: test/run.sh [words to match in picture names]
// Pictures that differ are saved in build/faces as Lab, device, difference.
import {execFileSync, spawnSync} from 'node:child_process';
import {mkdirSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {isDeepStrictEqual} from 'node:util';
import {chromium} from 'playwright-core';
import * as lab from '../web/face.js';
import {fromLab, recipes, saved} from './vocabulary_from_lab.mjs';

const root = new URL('..', import.meta.url).pathname, tool = root + 'build/face_tool', out = root + 'build/faces';
const only = process.argv.slice(2);
let failures = 0;
lab.loadVocabulary(saved(), recipes(saved()));
const check = (ok, text) => { if (!ok) { failures++; console.log('FAIL', text); } };

// ---- vocabulary, names, poses, motion and gestures ----

check(isDeepStrictEqual(saved(), fromLab()), 'vocabulary.json differs from the Lab');

// The same random numbers as lib/face/random.h.
const random = `(seed => { let s = seed; return () => { s ^= s << 13; s ^= s >>> 17; s ^= s << 5; return (s >>> 8) / 16777216; }; })`;
const seeded = eval(random);
// Every intensity where an effect starts, and values just around the middle.
const numbers = [...new Set(Object.values(lab.ST).flatMap(s => [s.fx?.[1], s.gl?.[1]]).filter(Boolean).concat(.05, .1, .25, .35, .9, 1))].sort();
const line = (label, P) => [label, ...Object.keys(lab.RANGE).map(k => P[k]), P.blink ?? 0, P.winkL ?? 0, P.puff ?? 0, P._eff, P._glyph ?? 'none', P._fx ?? 'none', P._sweat ?? 'none', P._glitch ? 1 : 0];
const want = [];
for (const [word, a] of Object.entries(lab.ALIAS)) want.push(['word', word, a.state, a.intensity ?? -1]);
for (const [id, r] of Object.entries(lab.PRESETS)) for (const state in lab.ST) for (const n of numbers) {
  want.push(line(`pose/${id}/${state}/${n}`, lab.targetsFor(state, n, r)));
  const P = lab.targetsFor(state, 1, r);
  Math.random = seeded(7);
  lab.applyMotion(P, lab.ST[state].m, P._eff, r.personality.energy, n * 20);
  want.push(line(`motion/${id}/${state}/${n}`, P));
}
for (const g in lab.GESTURES) for (const n of numbers) {
  const P = lab.targetsFor('curious', 1, Object.values(lab.PRESETS)[0]);
  Math.random = seeded(7);
  lab.applyGesture(P, g, n);
  want.push(line(`gesture/${g}/${n}`, P));
}
const got = new Map(execFileSync(tool, ['values', ...numbers], {maxBuffer: 1e9}).toString().trim().split('\n').map(l => {
  const f = l.split(' ');
  return [f[0] === 'word' ? 'word ' + f[1] : f[0], f];
}));
for (const w of want) {
  const g = got.get(w[0] === 'word' ? 'word ' + w[1] : w[0]);
  const same = g?.length === w.length && w.every((v, i) => typeof v === 'number' ? Math.abs(v - g[i]) < .002 : v === g[i]);
  check(same, `${w.join(' ')}\n  device: ${g?.join(' ')}`);
}
check(got.size === want.length, `${got.size} values from the device, ${want.length} from the Lab`);
console.log(`${want.length} names, poses, motions and gestures compared, ${failures} different`);

// ---- redrawing only what changed ----

const [frames, stale] = execFileSync(tool, ['changes']).toString().split(' ').map(Number);
check(stale === 0, `${stale} frames have leftovers`);
console.log(`${frames} animated frames checked for leftovers, ${stale} wrong`);

// ---- pictures ----

const pictures = [];  // [character, state, intensity, seconds, changes]
for (const id in lab.PRESETS) for (const state in lab.ST) pictures.push([id, state, 1, 1.3, {}]);
// Every part, with the mouth closed and open, on a character that shows it well.
for (const [part, values] of Object.entries(lab.PARTS)) for (const value of values) for (const open of [0, .7])
  pictures.push(['friendly_companion', 'neutral', 1, 2.1, {[part]: value, mouthOpen: open, mouthCurve: open ? -.4 : .8, mouthSkew: .3, gazeX: .4, browCurve: .5, blush: .5}]);
for (const cheeks of lab.PARTS.cheeks) pictures.push(['cyclops', 'happy', .7, 1.3, {cheeks}]);
// Every beard, on a character with two eyes and on one with one.
for (const beard of lab.PARTS.beard) for (const id of ['friendly_companion', 'cyclops']) pictures.push([id, 'happy', .6, 1.3, {beard}]);
// Every nose, over a mustache and on one eye.
for (const nose of lab.PARTS.nose) for (const [id, more] of [['friendly_companion', {beard: 'mustache'}], ['cyclops', {}]]) pictures.push([id, 'happy', .6, 1.3, {nose, ...more}]);
// Each flair in the states that set it off, on a character with two eyes and on one with one.
for (const [flair, states] of [['antenna', ['neutral', 'thinking', 'excited', 'sad']], ['steam', ['angry']], ['fireworks', ['excited', 'happy']], ['feathers', ['scared']], ['orbit', ['neutral', 'excited', 'surprised', 'dizzy', 'sleepy']], ['runes', ['neutral', 'thinking', 'surprised', 'angry', 'sad']], ['arcane', ['happy']], ['sweat', ['happy', 'focused', 'scared']]])
  for (const state of states) for (const [id, t] of [['classic_bot', 1.3], ['cyclops', 2.45]]) pictures.push([id, state, 1, t, {flair}]);
// Gritted teeth closed, talking and lopsided, and a stray curl on its way up. Then the busiest the loader plate gets, with a long caption.
for (const [browTilt, mouthOpen] of [[5, 0], [12, 0], [12, .7], [0, .7]]) pictures.push(['loader_pilot', 'neutral', 1, 2.1, {browTilt, mouthOpen, mouthCurve: -.4, mouthSkew: .5}]);
for (const puff of [.2, .6, 1]) pictures.push(['loader_pilot', 'bored', 1, 3.7, {puff}]);
for (const state of ['dizzy', 'angry', 'excited']) pictures.push(['loader_pilot', state, 1, 1.3, {puff: .5, mouthOpen: .8, caption: 'Please hold the crate & question: how exactly does this go up? 88'}]);
for (const id in lab.PRESETS) {
  pictures.push([id, 'angry', .6, 3.7, {rotation: 30, faceScale: .8, faceX: 20, headRot: -10, blink: .5}]);
  pictures.push([id, 'sad', .8, 5.2, {faceScale: 1.3, blink: .96, gazeX: -.8}]);
}
for (const turns of [1, 2, 3]) pictures.push(['alley_cat', 'confused', 1, 1.3, {turns}], ['classic_bot', 'error', 1, 1.3, {turns, glitch: 99}]);

for (const [id, caption] of [['kawaii_pet', 'Hello there'], ['cyclops', 'Zoë’s café — 12°'], ['alley_cat', 'This caption is much too long to fit on one line'],
    ['buddy_duck', 'Space station! south-southwest, halfway up · 30 s'], ['classic_bot', 'Supercalifragilisticexpialidociousandmoreandmore, then words'],
    ['cyclops', 'Two lines are not enough for a caption this long, so the second one is cut short']])
  pictures.push([id, 'happy', .7, 1.3, {caption}]);

// Weather: three sets of weather parts on characters with and without a plate, under every kind of sky.
const looks = [
  {sun: 'rays', moon: 'crescent', cloud: 'puffy', fog: 'bands', wind: 'streams', rain: 'drops', snow: 'flakes', lightning: 'bolt', readout: 'in_icon'},
  {sun: 'disc', moon: 'full', cloud: 'pill', fog: 'haze', wind: 'dashes', rain: 'streaks', snow: 'dots', lightning: 'bolt', readout: 'corner'},
  {sun: 'glow', moon: 'crescent', cloud: 'pixel', fog: 'bands', wind: 'streams', rain: 'drops', snow: 'dots', lightning: 'bolt', readout: 'thermometer'},
];
const skies = [
  {sky_sun: .2, sky_temp: 72}, {sky_sun: .5, sky_clouds: .3, sky_temp: 88}, {sky_sun: .8, sky_clouds: .6, sky_wind: .5, sky_temp: 64},
  {sky_clouds: .9, sky_rain: .8, sky_wind: .3, sky_temp: 51}, {sky_clouds: 1, sky_rain: 1, sky_storm: 1, sky_wind: .9, sky_temp: 66},
  {sky_clouds: .8, sky_snow: .9, sky_temp: -3, sky_unit: 'C'}, {sky_fog: .8, sky_clouds: .2, sky_temp: 45},
  {sky_day: 0, sky_sun: .3, sky_temp: 58}, {sky_day: 0, sky_sun: .75, sky_clouds: .4, sky_temp: 40},
];
for (const [i, parts] of looks.entries()) for (const sky of skies) for (const id of ['buddy_duck', 'classic_bot'])
  pictures.push([id, 'neutral', .7, sky.sky_storm ? .1 : 1.3 + i * 7.9, {...parts, ...sky}]);
pictures.push(['alley_cat', 'happy', .7, 2.2, {...looks[0], ...skies[3], rotation: 30}], ['cyclops', 'sad', .7, .2, {...looks[1], ...skies[4], turns: 1}]);
// The busiest sky the canvas must hold: every weather part at its largest, a long caption and a quarter turn.
for (const sky of [skies[4], skies[5], {sky_clouds: .84, sky_wind: .3, sky_fog: 1, sky_sun: .5, sky_temp: -88}])
  pictures.push(['buddy_duck', 'excited', 1, 1.7, {...looks[0], sun: 'glow', moon: 'full', readout: 'thermometer', ...sky, skyScale: 1.3, turns: 1, caption: 'W'.repeat(64)}]);
// The real moon in each phase, by night and by day beside the sun, in both hemispheres, and with the temperature in it.
for (const [i, phase] of [.03, .15, .25, .4, .5, .62, .75, .9].entries())
  for (const look of [looks[0], looks[1]])
    pictures.push(['buddy_duck', 'neutral', .7, 1.3, {...look, sky_day: i % 3 ? 0 : 1, sky_sun: .35, sky_phase: phase, sky_moon: [.3, .5, .7, .45][i % 4], sky_south: i % 2, sky_temp: 61}]);
pictures.push(['classic_bot', 'neutral', .7, 1.3, {...looks[1], sky_day: 1, sky_sun: .5, sky_phase: .5, sky_moon: .52, sky_temp: 70}]);  // the moon in front of the sun
pictures.push(['classic_bot', 'neutral', .7, 1.3, {...looks[1], sky_day: 0, sky_phase: .3, sky_moon: -1, sky_temp: 50}]);  // down: no moon
// Without weather parts, a sky changes nothing.
pictures.push(['kawaii_pet', 'happy', .7, 1.3, skies[4]]);

const FAR = 20;  // a color channel this far off (of 255) makes a pixel wrong
// Edge smoothing differs by about one pixel, so a wrong pixel alone is fine. A 3 by 3 block of them means a
// shape is missing, misplaced or the wrong size.

const browser = await chromium.launch({channel: 'chrome'});
const page = await browser.newPage();
const code = readFileSync(root + 'web/face.js', 'utf8').replace(/export \{[^}]*\};/, '');
await page.addScriptTag({content: `${code};loadVocabulary(${JSON.stringify(saved())},${JSON.stringify(recipes(saved()))});window.lab={PRESETS,PARTS,LAYOUT,targetsFor,drawFace,drawCaption};window.seeded=${random}`});
const font = readFileSync(root + 'web/fonts/ChakraPetch-Bold.ttf').toString('base64');
check(await page.evaluate(async font => {
  const face = new FontFace('Chakra Petch', `url(data:font/ttf;base64,${font})`, {weight: '700'});
  document.fonts.add(await face.load());
  return document.fonts.check('700 72px "Chakra Petch"');
}, font), 'the font did not load');

rmSync(out, {recursive: true, force: true});
mkdirSync(out, {recursive: true});
const most = [0, 0, 0, 0, 0];
let drawn = 0, different = 0;
for (const [id, state, intensity, t, changes] of pictures) {
  const args = Object.entries(changes).map(([k, v]) => `${k}=${v}`), name = [id, state, ...args].join(' ');
  if (!only.every(w => name.includes(w))) continue;
  drawn++;
  const run = spawnSync(tool, ['draw', id, state, intensity, t, ...args], {maxBuffer: 1e9});
  if (run.status !== 0) { check(false, `${name}: ${run.stderr}`); continue; }
  const [complete, ...usage] = run.stderr.toString().split(' ').map(Number);
  usage.forEach((n, i) => { most[i] = Math.max(most[i], n); });
  check(complete, `${name}: too many shapes for the canvas`);
  const r = await page.evaluate(({id, state, intensity, t, changes, raw, FAR}) => {
    const S = 480, recipe = structuredClone(lab.PRESETS[id]);
    for (const [k, v] of Object.entries(changes)) if (k in lab.PARTS) recipe.parts[k] = v;  // parts first: flair changes the pose
    const pose = lab.targetsFor(state, intensity, recipe);
    let sky = null;
    const layout = lab.LAYOUT.flatMap(s => s[2].map(f => f[0]));
    for (const [k, v] of Object.entries(changes)) {
      if (k in lab.PARTS) recipe.parts[k] = v;
      else if (layout.includes(k)) recipe.layout[k] = v;
      else if (k === 'glitch') { pose._glitch = true; Math.random = seeded(v); }
      else if (k.startsWith('sky_')) (sky ??= {day: true, sun: .5, clouds: 0, wind: 0, fog: 0, rain: 0, snow: 0, storm: false, temperature: 0, unit: 'F', phase: -1, moon: -1, south: false})[{sky_temp: 'temperature'}[k] ?? k.slice(4)] = k === 'sky_day' || k === 'sky_storm' || k === 'sky_south' ? !!v : v;
      else if (k !== 'turns' && k !== 'caption') pose[k] = v;
    }
    const make = () => Object.assign(document.createElement('canvas'), {width: S, height: S}).getContext('2d', {willReadFrequently: true});
    let c = make();
    lab.drawFace(c, S, recipe, pose, t, sky ? {sky} : {});
    lab.drawCaption(c, S, recipe, changes.caption);
    if (changes.turns) {
      const turned = make();
      turned.translate(S / 2, S / 2); turned.rotate(changes.turns * Math.PI / 2); turned.drawImage(c.canvas, -S / 2, -S / 2);
      c = turned;
    }
    const want = c.getImageData(0, 0, S, S), got = new ImageData(S, S), diff = new ImageData(S, S), wrong = new Uint8Array(S * S);
    const px = new Uint16Array(Uint8Array.from(atob(raw), ch => ch.charCodeAt(0)).buffer);
    const five = n => n << 3 | n >> 2, six = n => n << 2 | n >> 4;
    for (let i = 0; i < S * S; i++) {
      const v = px[i], g = [five(v >> 11), six(v >> 5 & 63), five(v & 31)], w = want.data.subarray(i * 4, i * 4 + 3);
      const panel = [five(w[0] >> 3), six(w[1] >> 2), five(w[2] >> 3)];  // the Lab's color as the panel can show it
      const d = Math.max(...g.map((n, k) => Math.abs(n - panel[k])));
      wrong[i] = d > FAR;
      got.data.set([...g, 255], i * 4); want.data.set([...panel, 255], i * 4); diff.data.set([d * 3, d * 3, d * 3, 255], i * 4);
    }
    let blocks = 0;
    for (let y = 1; y < S - 1; y++) for (let x = 1; x < S - 1; x++) {
      let n = 0;
      for (let k = 0; k < 9; k++) n += wrong[(y + (k / 3 | 0) - 1) * S + x + k % 3 - 1];
      if (n === 9) blocks++;
    }
    if (!blocks) return {blocks};
    const sheet = Object.assign(document.createElement('canvas'), {width: S * 3, height: S}), s = sheet.getContext('2d');
    [want, got, diff].forEach((image, k) => s.putImageData(image, k * S, 0));
    return {blocks, png: sheet.toDataURL().split(',')[1]};
  }, {id, state, intensity, t, changes, raw: run.stdout.toString('base64'), FAR});
  if (r.blocks) {
    different++;
    writeFileSync(`${out}/${name.replaceAll(' ', '_')}.png`, Buffer.from(r.png, 'base64'));
  }
  check(!r.blocks, `${name}: ${r.blocks} wrong blocks`);
}
await browser.close();
console.log(`${drawn} pictures compared, ${different} different`);
console.log(`most canvas room used: ${['edges', 'shapes', 'clips', 'points', 'subpaths'].map((n, i) => `${most[i]} ${n}`).join(', ')}`);
process.exitCode = failures ? 1 : 0;
