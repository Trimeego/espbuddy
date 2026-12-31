// The vocabulary, taken from the constants in web/reference/character-lab.html. The tests check that
// vocabulary/vocabulary.json still equals it. With --write, writes the file.
import {readFileSync, writeFileSync} from 'node:fs';

const path = new URL('../vocabulary/vocabulary.json', import.meta.url);
export const saved = () => JSON.parse(readFileSync(path, 'utf8'));

// The built-in characters as whole recipes, as GET /api/characters?full=1 returns them.
export const recipes = v => map(v.characters, c => ({name: c.name, blurb: c.blurb, ...map(v.defaults, (d, section) => ({...d, ...c[section]}))}));

const page = readFileSync(new URL('../web/reference/character-lab.html', import.meta.url), 'utf8');
const constants = page.slice(page.indexOf('/* ---------- parameter model'), page.indexOf('/* ---------- drawing'));
const lab = new Function(constants + 'return {base,NEUTRAL,RANGE,ST,GESTURES,EYES,PARTS,PART_NOTE,FEATHERS,STEAM,FIREWORKS,ANTENNA,ORBIT,RUNES,SWEAT,LAYOUT,PALETTE,WEATHER,PERS,SOUND,PRESETS}')();
const map = (o, f) => Object.fromEntries(Object.entries(o).map(([k, v]) => [k, f(v, k)]));

export function fromLab() {
  const defaults = lab.base({});
  const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
  const changed = (recipe, section) => Object.fromEntries(Object.entries(recipe[section]).filter(([k, v]) => !same(v, defaults[section][k])));
  return {
    params: map(lab.RANGE, ([min, max, group], k) => ({neutral: lab.NEUTRAL[k], min, max, group})),
    states: map(lab.ST, (s, k) => ({
      group: s.g,
      aliases: Object.fromEntries(s.a.map(a => a.split('@')).map(([name, at]) => [name, at ? +at : null])),
      targets: s.t,
      motion: {type: s.m[0], amplitude: s.m[1], hz: s.m[2]},
      ...(s.fx && {effect: {type: s.fx[0], from: s.fx[1]}}),
      ...(s.gl && {glyph: {type: s.gl[0], from: s.gl[1]}}),
      ...(lab.FEATHERS[k] && {feathers: lab.FEATHERS[k]}),
      ...(lab.STEAM[k] && {steam: lab.STEAM[k]}),
      ...(lab.FIREWORKS[k] && {fireworks: lab.FIREWORKS[k]}),
      ...(lab.ANTENNA[k] && {antenna: lab.ANTENNA[k]}),
      ...(lab.ORBIT[k] && {orbit: lab.ORBIT[k]}),
      ...(lab.RUNES[k] && {runes: lab.RUNES[k]}),
      ...(lab.SWEAT[k] && {sweat: lab.SWEAT[k]}),
      ...(s.noBlink && {blinks: false}),
    })),
    gestures: lab.GESTURES,
    eyes: map(lab.EYES, e => ({w: e.w, h: e.h, ...(e.r && {r: e.r}), ...(e.e && {ellipse: true}), ...(e.ring && {ring: true}), ...(e.minLid && {minLid: e.minLid})})),
    parts: map(lab.PARTS, (values, k) => ({note: lab.PART_NOTE[k], values})),
    layout: lab.LAYOUT.map(([label, part, fields]) => ({label, part, fields: Object.fromEntries(fields.map(([k, min, max, step, name]) => [k, {label: name, min, max, step}]))})),
    palette: lab.PALETTE,
    personality: map(lab.PERS, ([min, max, label]) => ({label, min, max})),
    sound: map(lab.SOUND, ([min, max, label]) => ({label, min, max})),
    weather: lab.WEATHER,
    defaults,
    characters: map(lab.PRESETS, p => ({name: p.name, blurb: p.blurb, ...map(defaults, (_, section) => changed(p, section))})),
  };
}

if (process.argv.includes('--write')) {
  // One line for each object or list that holds only plain values.
  const text = JSON.stringify(fromLab(), null, 2).replace(/([{[])\n\s+([^{}[\]]*?)\n\s+([}\]])/g, (_, a, body, b) => a + body.replace(/\n\s+/g, ' ') + b);
  writeFileSync(path, text + '\n');
}
