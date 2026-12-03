// Compares the device renderer's pictures (from render_scenes) with the Lab's own drawing in Chrome.
// Usage: node tools/compare_faces.mjs <folder> <seconds>
// Writes one sheet per picture: Lab, device, and the difference in white.
import {readFileSync, writeFileSync} from 'node:fs';
import {chromium} from 'playwright-core';
import {SCENES} from './gen_scenes.mjs';

const [folder, seconds] = process.argv.slice(2);
const FAR = 40;  // a color channel this far off (of 255) counts as a wrong pixel
// Edge smoothing differs by about one pixel, so a wrong pixel alone is fine. A 3 by 3 block of them means a
// shape is missing, misplaced or the wrong size.

const code = readFileSync(new URL('../web/face.js', import.meta.url), 'utf8').replace(/export \{[^}]*\};/, '');
const browser = await chromium.launch({channel: 'chrome'});
const page = await browser.newPage();
await page.addScriptTag({content: code + ';window.lab={PRESETS,targetsFor,drawFace}'});

let failed = false;
for (const [id, state] of SCENES) for (const moved of [false, true]) {
  const name = `${id}_${state}${moved ? '_moved' : ''}`;
  const raw = readFileSync(`${folder}/${name}.raw`).toString('base64');
  const r = await page.evaluate(({id, state, moved, t, raw, FAR}) => {
    const S = 480, recipe = lab.PRESETS[id], pose = lab.targetsFor(state, 1, recipe);
    if (moved) Object.assign(pose, {headRot: 15, blink: .5, gazeX: .6});
    const sheet = Object.assign(document.createElement('canvas'), {width: S * 3, height: S});
    const c = Object.assign(document.createElement('canvas'), {width: S, height: S}).getContext('2d', {willReadFrequently: true});
    lab.drawFace(c, S, recipe, pose, t);
    const want = c.getImageData(0, 0, S, S), got = new ImageData(S, S), diff = new ImageData(S, S);
    const bytes = Uint8Array.from(atob(raw), ch => ch.charCodeAt(0)), px = new Uint16Array(bytes.buffer);
    const wrong = new Uint8Array(S * S);
    let far = 0, blocks = 0, worst = 0, sum = 0;
    for (let i = 0; i < S * S; i++) {
      const v = px[i], five = n => n << 3 | n >> 2, six = n => n << 2 | n >> 4;
      const g = [five(v >> 11), six(v >> 5 & 63), five(v & 31)], w = want.data.subarray(i * 4, i * 4 + 3);
      const panel = [five(w[0] >> 3), six(w[1] >> 2), five(w[2] >> 3)];  // the Lab's color as the panel can show it
      const d = Math.max(...g.map((n, k) => Math.abs(n - panel[k])));
      if (d > FAR) { far++; wrong[i] = 1; }
      worst = Math.max(worst, d); sum += d;
      got.data.set([...g, 255], i * 4); want.data.set([...panel, 255], i * 4); diff.data.set([d * 3, d * 3, d * 3, 255], i * 4);
    }
    for (let y = 1; y < S - 1; y++) for (let x = 1; x < S - 1; x++) {
      let n = 0;
      for (let k = 0; k < 9; k++) n += wrong[(y + (k / 3 | 0) - 1) * S + x + k % 3 - 1];
      if (n === 9) blocks++;
    }
    const s = sheet.getContext('2d');
    [want, got, diff].forEach((image, k) => s.putImageData(image, k * S, 0));
    return {far, blocks, worst, mean: sum / S / S, png: sheet.toDataURL().split(',')[1]};
  }, {id, state, moved, t: +seconds, raw, FAR});
  writeFileSync(`${folder}/${name}.png`, Buffer.from(r.png, 'base64'));
  const ok = r.blocks === 0;
  failed ||= !ok;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${name.padEnd(32)} wrong blocks ${String(r.blocks).padStart(4)}  pixels ${String(r.far).padStart(4)}  worst ${r.worst}  mean ${r.mean.toFixed(3)}`);
}
await browser.close();
process.exitCode = failed ? 1 : 0;
