// Checks every scene in web/conversations.json against the vocabulary, by the same rules the app applies to an
// uploaded file (checkScenes in web/talk.js).
import {readFileSync} from 'node:fs';
import {checkScenes, cues, suggestCast} from '../web/talk.js';
const root = new URL('..', import.meta.url);
const vocab = JSON.parse(readFileSync(new URL('vocabulary/vocabulary.json', root)));
const data = JSON.parse(readFileSync(new URL('web/conversations.json', root)));
const known = {states: new Set(Object.keys(vocab.states)), gestures: new Set(Object.keys(vocab.gestures)), characters: new Set(Object.keys(vocab.characters))};
const problems = checkScenes(data, known);
for (const p of problems) console.log(`FAIL ${p}`);
const count = n => data.scenes.filter(s => Object.keys(s.parts).length === n).length;
// Built-in scenes are kept short for filming; an owner's may run to two minutes. A part is a role, which whoever stages
// the show casts: its label is short enough for a card, and its character, if any, only a hint.
for (const s of data.scenes) for (const p of Object.values(s.parts)) if ([...p.label].length > 16) problems.push(s.id), console.log(`FAIL ${s.id}: role "${p.label}" is long for a card`);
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
// Casting is only a suggestion: a part goes to the board already showing its role's character, then the rest to the
// other boards left to right, then to drawn buddies; parts left over are played by people (null).
const dnd = {parts: {A: {label: 'a', character: 'wizard'}, B: {label: 'b', character: 'huntsman'}, C: {label: 'c', character: 'alley_cat'}, D: {label: 'd', character: 'kawaii_pet'}},
  lines: data.scenes.find(s => s.id === 'dnd').lines};
const castCheck = (buddies, want, what) => { const got = JSON.stringify(suggestCast(dnd, buddies)); if (got !== JSON.stringify(want)) problems.push(what), console.log(`FAIL casting ${what}: ${got}`); };
castCheck([{character: 'buddy_duck'}, {character: 'huntsman'}, {character: 'wizard'}, {character: 'buddy_duck'}], {A: 2, B: 1, C: 0, D: 3}, 'by character first');
castCheck([{character: 'buddy_duck'}, {drawn: true}, {character: 'buddy_duck'}, {character: 'buddy_duck'}], {A: 0, B: 2, C: 3, D: 1}, 'boards before drawn');
castCheck([{character: 'wizard'}, {character: 'buddy_duck'}], {A: 0, B: 1, C: null, D: null}, 'people fill the rest');
// The timeline sends no character unless the show dresses its buddies, and then only the role's.
const plain = [...cues(dnd, {A: 0, B: 1, C: 2, D: 3}, () => false)].flatMap(c => Object.values(c.send));
if (plain.some(m => 'character' in m)) problems.push('plain'), console.log('FAIL an undressed show sent a character');
const dressed = [...cues(dnd, {A: 0, B: 1, C: 2, D: 3}, () => false, p => dnd.parts[p].character)].flatMap(c => Object.entries(c.send));
if (dressed.some(([p, m]) => m.character !== dnd.parts[p].character)) problems.push('dressed'), console.log("FAIL a dressed buddy didn't wear its role");
// A person has a place in the line up too: with the person (B) standing at the left end, the buddies look left at them.
const duo = {parts: {A: {label: 'Dad'}, B: {label: 'Kid'}, C: {label: 'Mom'}}, lines: [{who: 'B', say: 'Hi'}, {who: 'A', say: 'Hi', to: 'C'}]};
const [, toKid, toMom] = [...cues(duo, {B: 0, A: 1, C: 2}, () => false)].slice(2);
if (!(toKid.send.A.gaze.x < 0 && toKid.send.C.gaze.x < 0)) problems.push('person gaze'), console.log("FAIL buddies don't look at the person talking");
if (!(toMom.send.A.gaze.x > 0)) problems.push('gaze'), console.log("FAIL a line said to someone doesn't look at them");
console.log(`conversations: ${data.scenes.length} scenes (${count(2)} for two, ${count(3)} for three, ${count(4)} for four), ${problems.length} failures`);
process.exit(problems.length ? 1 : 0);
