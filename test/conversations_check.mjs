// Checks every scene in web/conversations.json against the vocabulary, by the same rules the app applies to an
// uploaded file (checkScenes in web/talk.js).
import {readFileSync} from 'node:fs';
import {checkScenes} from '../web/talk.js';
const root = new URL('..', import.meta.url);
const vocab = JSON.parse(readFileSync(new URL('vocabulary/vocabulary.json', root)));
const data = JSON.parse(readFileSync(new URL('web/conversations.json', root)));
const known = {states: new Set(Object.keys(vocab.states)), gestures: new Set(Object.keys(vocab.gestures)), characters: new Set(Object.keys(vocab.characters))};
const problems = checkScenes(data, known);
for (const p of problems) console.log(`FAIL ${p}`);
const count = n => data.scenes.filter(s => Object.keys(s.parts).length === n).length;
// Built-in scenes are kept short for filming; an owner's may run to two minutes.
for (const s of data.scenes) {
  const seconds = 3 + s.lines.reduce((t, l) => t + (l.ms ?? Math.max(1200, [...(l.say ?? '')].length * 60 + 700)) / 1000, 0);
  if (seconds > 75) problems.push(s.id), console.log(`FAIL ${s.id}: runs ${Math.round(seconds)} s`);
}
// The rules must refuse what they should, too.
const bad = {scenes: [{id: 'Bad id', title: 't', blurb: 'b', parts: {A: {label: 'a', character: 'nobody'}, C: {label: 'c'}},
  lines: [{who: 'A', state: 'grumpy', say: 'x'.repeat(41)}, {who: 'A', react: {A: 'jump'}, look: 'each other'}, {who: 'Z'}]}]};
const caught = checkScenes(bad, known).join(' | ');
for (const want of ['id must be', 'parts must be', 'no character nobody', 'feeling grumpy', 'over 40 characters', 'react A', 'neither a feeling nor a gesture', 'for a line for everyone', 'who Z', 'needs ms'])
  if (!caught.includes(want)) problems.push(want), console.log(`FAIL the rules miss: ${want}`);
if (checkScenes({}, known).length !== 1 || checkScenes({scenes: []}, known).length) problems.push('shape'), console.log('FAIL the file shape');
console.log(`conversations: ${data.scenes.length} scenes (${count(2)} for two, ${count(3)} for three, ${count(4)} for four), ${problems.length} failures`);
process.exit(problems.length ? 1 : 0);
