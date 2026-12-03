// The vocabulary, taken from the Lab's own constants in web/face.js. The tests check that it equals
// vocabulary/vocabulary.json, until the Lab loads that file itself. With --write, writes the file.
import {readFileSync, writeFileSync} from 'node:fs';
import * as lab from '../web/face.js';

const path = new URL('../vocabulary/vocabulary.json', import.meta.url);
export const saved = () => JSON.parse(readFileSync(path, 'utf8'));
const map = (o, f) => Object.fromEntries(Object.entries(o).map(([k, v]) => [k, f(v, k)]));

export function fromLab() {
  const defaults = lab.base({});
  const changed = (recipe, section) => Object.fromEntries(Object.entries(recipe[section]).filter(([k, v]) => v !== defaults[section][k]));
  return {
    params: map(lab.RANGE, ([min, max, group], k) => ({neutral: lab.NEUTRAL[k], min, max, group})),
    states: map(lab.ST, s => ({
      group: s.g,
      aliases: Object.fromEntries(s.a.map(a => a.split('@')).map(([name, at]) => [name, at ? +at : null])),
      targets: s.t,
      motion: {type: s.m[0], amplitude: s.m[1], hz: s.m[2]},
      ...(s.fx && {effect: {type: s.fx[0], from: s.fx[1]}}),
      ...(s.gl && {glyph: {type: s.gl[0], from: s.gl[1]}}),
      ...(s.noBlink && {blinks: false}),
    })),
    gestures: lab.GESTURES,
    eyes: map(lab.EYES, e => ({w: e.w, h: e.h, ...(e.r && {r: e.r}), ...(e.e && {ellipse: true}), ...(e.ring && {ring: true}), ...(e.minLid && {minLid: e.minLid})})),
    parts: map(lab.PARTS, (values, k) => ({note: lab.PART_NOTE[k], values})),
    layout: lab.LAYOUT.map(([label, part, fields]) => ({label, part, fields: Object.fromEntries(fields.map(([k, min, max, step, name]) => [k, {label: name, min, max, step}]))})),
    palette: lab.PALETTE,
    personality: map(lab.PERS, ([min, max, label]) => ({label, min, max})),
    defaults,
    characters: map(lab.PRESETS, p => ({name: p.name, blurb: p.blurb, ...map(defaults, (_, section) => changed(p, section))})),
  };
}

if (process.argv.includes('--write')) {
  // One line for each object or list that holds only plain values.
  const text = JSON.stringify(fromLab(), null, 2).replace(/([{[])\n\s+([^{}[\]]*?)\n\s+([}\]])/g, (_, a, body, b) => a + body.replace(/\n\s+/g, ' ') + b);
  writeFileSync(path, text + '\n');
}
