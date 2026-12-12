// Stand-in buddies, drawn with the Lab's face code (web/face.js) and animated as the Lab animates its face: features
// ease toward the expression's targets at the character's snappiness, eyes blink, gestures play once, the mouth
// babbles while it speaks, and the caption sits under the face. tools/stage.mjs calls stage.setup(), then
// stage.express(i, message) with the same messages a board's POST /api/express gets.
import {loadVocabulary, NEUTRAL, ST, ALIAS, GESTURES, PRESETS, clone, drawFace, drawCaption, targetsFor, applyMotion, applyGesture, TAU, clamp} from '/web/face.js';

const dpr = Math.min(2, devicePixelRatio || 1), row = document.getElementById('row');
let buddies = [];

function buddy(character) {
  const cv = document.createElement('canvas');
  row.append(cv);
  const b = {cv, ctx: cv.getContext('2d'), rec: clone(PRESETS[character] ?? Object.values(PRESETS)[0]), state: 'neutral', intensity: .7,
    gaze: null, caption: '', talkUntil: 0, gestures: [], cur: {...NEUTRAL}, last: performance.now() / 1000,
    blinkAt: -1, nextBlink: 1 + Math.random() * 3, tv: 0, ctv: 0, talkAt: 0, sx: 0, sy: 0, csx: 0, csy: 0, sacAt: 0};
  b.tgt = targetsFor(b.state, b.intensity, b.rec);
  return b;
}

// What a board does with a message, as docs/api.md has it: one with a state replaces the whole expression, one without
// changes only what it names.
function express(b, m) {
  const t = performance.now() / 1000;
  if (m.character && PRESETS[m.character]) b.rec = clone(PRESETS[m.character]);
  if (m.state) {
    const a = ALIAS[m.state] ?? {state: 'neutral'};
    Object.assign(b, {state: a.state, intensity: m.intensity ?? a.intensity ?? .7, gaze: null, caption: '', talkUntil: 0});
  } else if (m.intensity != null) b.intensity = m.intensity;
  if (m.gaze) b.gaze = m.gaze === 'auto' ? null : m.gaze;
  if ('caption' in m) b.caption = m.caption ?? '';
  if (m.speak) b.talkUntil = m.speak.mode === 'babble' ? t + (m.speak.duration_ms ?? 6e5) / 1000 : 0;
  if (m.gesture && GESTURES[m.gesture]) b.gestures.push({g: m.gesture, start: t, dur: GESTURES[m.gesture] / 1000});
  b.tgt = targetsFor(b.state, b.intensity, b.rec);
}

function frame(b, t) {
  const dt = Math.min(.05, Math.max(0, t - b.last)), pers = b.rec.personality, T = b.tgt, S = ST[b.state];
  b.last = t;
  const a = 1 - Math.exp(-dt * (3 + pers.snappiness * 16));
  for (const k in NEUTRAL) {
    const g = b.gaze && (k === 'gazeX' || k === 'gazeY') ? (k === 'gazeX' ? b.gaze.x : b.gaze.y) : T[k];
    b.cur[k] += (g - b.cur[k]) * a;
  }
  const P = {...b.cur, _glyph: T._glyph, _fx: T._fx, _antenna: T._antenna, _orbit: T._orbit, _runes: T._runes, blink: 0, winkL: 0};
  applyMotion(P, S.m, T._eff, pers.energy, t);
  P.headY += Math.sin(t * .35 * TAU) * 2.5; P.browY += Math.sin(t * .35 * TAU) * 1.5;
  if (!S.noBlink && pers.blinkRate > 0) {
    if (t > b.nextBlink) { b.blinkAt = t; b.nextBlink = t + (3 + Math.random() * 2.5) / pers.blinkRate; if (Math.random() < .15) b.nextBlink = t + .35; }
    const bp = (t - b.blinkAt) / .13; if (bp >= 0 && bp <= 1) P.blink = Math.sin(bp * Math.PI);
  }
  if (!b.gaze && pers.restless > 0) {  // small glances about, as the Lab's idle face makes
    if (t > b.sacAt) { b.sx = (Math.random() - .5) * .3; b.sy = (Math.random() - .5) * .2; b.sacAt = t + (1.2 + Math.random() * 2.3) / (.3 + pers.restless); }
    b.csx += (b.sx - b.csx) * Math.min(1, dt * 18); b.csy += (b.sy - b.csy) * Math.min(1, dt * 18);
    P.gazeX += b.csx * pers.restless; P.gazeY += b.csy * pers.restless;
  }
  for (let i = b.gestures.length - 1; i >= 0; i--) { const g = b.gestures[i], p = (t - g.start) / g.dur; if (p >= 1) { b.gestures.splice(i, 1); continue; } if (p >= 0) applyGesture(P, g.g, p); }
  if (t < b.talkUntil) {
    if (t > b.talkAt) { b.tv = Math.random() < .18 ? 0 : .15 + Math.random() * .6; b.talkAt = t + .07 + Math.random() * .08; }
    b.ctv += (b.tv - b.ctv) * Math.min(1, dt * 25); P.mouthOpen += b.ctv;
  } else b.ctv = 0;
  P.gazeX = clamp(P.gazeX, -1, 1); P.gazeY = clamp(P.gazeY, -1, 1); P.lidTop = clamp(P.lidTop, 0, 1); P.mouthOpen = clamp(P.mouthOpen, 0, 1);
  const size = Math.round(b.cv.clientWidth * dpr) || 480;
  if (b.cv.width !== size) { b.cv.width = size; b.cv.height = size; }
  drawFace(b.ctx, size, b.rec, P, t, {});
  drawCaption(b.ctx, size, b.rec, b.caption);
}

function loop(ms) { for (const b of buddies) frame(b, ms / 1000); requestAnimationFrame(loop); }

window.stage = {
  // `vocabulary` as in vocabulary/vocabulary.json, `characters` the whole recipes by id; one tile per character given.
  setup(vocabulary, characters, cast) {
    loadVocabulary(vocabulary, characters);
    row.replaceChildren(); buddies = cast.map(buddy);
    document.documentElement.style.setProperty('--n', cast.length);
    return document.fonts.ready.then(() => true);
  },
  express(i, message) { if (buddies[i]) express(buddies[i], message); },
};
requestAnimationFrame(loop);
