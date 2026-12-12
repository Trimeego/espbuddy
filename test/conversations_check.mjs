// Checks every scene in web/conversations.json against the vocabulary, by the same rules the app applies to an
// uploaded file (checkScenes in web/talk.js).
import {readFileSync} from 'node:fs';
import {castParts, checkScenes, cues} from '../web/talk.js';
const root = new URL('..', import.meta.url);
const vocab = JSON.parse(readFileSync(new URL('vocabulary/vocabulary.json', root)));
const data = JSON.parse(readFileSync(new URL('web/conversations.json', root)));
const known = {states: new Set(Object.keys(vocab.states)), gestures: new Set(Object.keys(vocab.gestures)), characters: new Set(Object.keys(vocab.characters))};
const problems = checkScenes(data, known);
for (const p of problems) console.log(`FAIL ${p}`);
const count = n => data.scenes.filter(s => Object.keys(s.parts).length === n).length;
// Built-in scenes are kept short for filming; an owner's may run to two minutes. They name no characters: anyone can
// play any part, as the buddy it is.
for (const s of data.scenes) if (Object.values(s.parts).some(p => p.character)) problems.push(s.id), console.log(`FAIL ${s.id}: a built-in part names a character`);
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
// Casting: a board stays the character it is. A part goes to the board already its character, the rest to the other
// boards left to right, then to drawn buddies; and no message to a board puts another character on it.
const dnd = {parts: {A: {character: 'wizard'}, B: {character: 'huntsman'}, C: {character: 'alley_cat'}, D: {character: 'kawaii_pet'}},
  lines: data.scenes.find(s => s.id === 'dnd').lines};
const castCheck = (buddies, want, what) => { const got = JSON.stringify(castParts(dnd, buddies)); if (got !== JSON.stringify(want)) problems.push(what), console.log(`FAIL casting ${what}: ${got}`); };
castCheck([{character: 'buddy_duck'}, {character: 'huntsman'}, {character: 'wizard'}, {character: 'buddy_duck'}], {A: 2, B: 1, C: 0, D: 3}, 'by character first');
castCheck([{character: 'buddy_duck'}, {drawn: true}, {character: 'buddy_duck'}, {character: 'buddy_duck'}], {A: 0, B: 2, C: 3, D: 1}, 'boards before drawn');
castCheck([{character: 'wizard'}, {character: 'buddy_duck'}], null, 'too few');
const slot = castParts(dnd, [{character: 'buddy_duck'}, {character: 'buddy_duck'}, {drawn: true}, {drawn: true}]);
const dressed = [...cues(dnd, slot, () => false, p => slot[p] >= 2 ? dnd.parts[p].character : null)].flatMap(c => Object.entries(c.send));
if (dressed.some(([p, m]) => slot[p] < 2 && m.character)) problems.push('dressed'), console.log('FAIL a board was sent a character');
if (!dressed.some(([p, m]) => slot[p] >= 2 && m.character === dnd.parts[p].character)) problems.push('drawn'), console.log("FAIL a drawn buddy didn't wear its part");
console.log(`conversations: ${data.scenes.length} scenes (${count(2)} for two, ${count(3)} for three, ${count(4)} for four), ${problems.length} failures`);
process.exit(problems.length ? 1 : 0);
