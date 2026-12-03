// Compares the device renderer's pictures (from render_scenes) with the Lab's own drawing in Chrome.
// Usage: node tools/compare_faces.mjs <folder> <seconds>
// Writes one sheet per picture: Lab, device, and the difference in white.
import {readFileSync, writeFileSync} from 'node:fs';
import {chromium} from 'playwright-core';
import {SCENES} from './gen_scenes.mjs';

const [folder, seconds] = process.argv.slice(2);
const FAR = 40;  // a color channel this far off (of 255) counts as a wrong pixel
const LIMIT = 250;  // wrong pixels allowed per picture, of 230,400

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
    let far = 0, worst = 0, sum = 0;
    for (let i = 0; i < S * S; i++) {
      const v = px[i], five = n => n << 3 | n >> 2, six = n => n << 2 | n >> 4;
      const g = [five(v >> 11), six(v >> 5 & 63), five(v & 31)], w = want.data.subarray(i * 4, i * 4 + 3);
      const panel = [five(w[0] >> 3), six(w[1] >> 2), five(w[2] >> 3)];  // the Lab's color as the panel can show it
      const d = Math.max(...g.map((n, k) => Math.abs(n - panel[k])));
      if (d > FAR) far++;
      worst = Math.max(worst, d); sum += d;
      got.data.set([...g, 255], i * 4); want.data.set([...panel, 255], i * 4); diff.data.set([d * 3, d * 3, d * 3, 255], i * 4);
    }
    const s = sheet.getContext('2d');
    [want, got, diff].forEach((image, k) => s.putImageData(image, k * S, 0));
    return {far, worst, mean: sum / S / S, png: sheet.toDataURL().split(',')[1]};
  }, {id, state, moved, t: +seconds, raw, FAR});
  writeFileSync(`${folder}/${name}.png`, Buffer.from(r.png, 'base64'));
  const ok = r.far <= LIMIT;
  failed ||= !ok;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${name.padEnd(32)} wrong pixels ${String(r.far).padStart(5)}  worst ${r.worst}  mean ${r.mean.toFixed(3)}`);
}
await browser.close();
process.exitCode = failed ? 1 : 0;
