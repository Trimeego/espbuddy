// Draws the faces, QR codes and font into docs/card/card.html and sticker.html, and prints each as a PDF beside it.
// Usage: node tools/card.mjs [--team <address of the team channel>]. Needs a C compiler and Chrome, as the tests do.
// The QR codes come from the device's own QR library, here on the computer; nothing is sent anywhere. Then each QR
// code is read back from a picture of the printed page, with OpenCV if Python has it, and the run fails if one is wrong.
import {execFileSync} from 'node:child_process';
import {mkdirSync, readFileSync, writeFileSync} from 'node:fs';
import {chromium} from 'playwright-core';
import {recipes, saved} from '../test/vocabulary_from_lab.mjs';

const root = new URL('..', import.meta.url).pathname, folder = root + 'docs/card/';
const at = process.argv.indexOf('--team'), team = at > 0 ? process.argv[at + 1] : null;
mkdirSync(root + 'build/card', {recursive: true});
execFileSync('cc', ['-O2', '-I', root + 'lib/qr', root + 'tools/card_qr.c', root + 'lib/qr/qrcodegen.c', '-o', root + 'build/card_qr']);

const QUIET = 4;  // modules of white around a code, as the standard asks
function qr(text, attrs) {
  const rows = execFileSync(root + 'build/card_qr', [text]).toString().trim().split('\n'), n = rows.length + 2 * QUIET;
  const path = rows.flatMap((row, y) => [...row].map((m, x) => m === '1' ? `M${x + QUIET} ${y + QUIET}h1v1h-1z` : '')).join('');
  return `<svg data-qr="${text}"${attrs} viewBox="0 0 ${n} ${n}" shape-rendering="crispEdges"><rect width="${n}" height="${n}" fill="#fff"/><path d="${path}" fill="#000"/></svg>`;
}
const placeholder = attrs => `<svg data-qr=""${attrs} viewBox="0 0 100 100"><rect x="2" y="2" width="96" height="96" rx="6" fill="#fff" stroke="#7d8288" stroke-width="2" stroke-dasharray="6 4"/>`
  + `<text x="50" y="40" text-anchor="middle" font-size="10" fill="#555b62" font-family="system-ui,sans-serif"><tspan x="50">Your team</tspan><tspan x="50" dy="13">channel's QR code</tspan><tspan x="50" dy="13">goes here</tspan></text></svg>`;

const browser = await chromium.launch({channel: 'chrome'});
const page = await browser.newPage();
const face = readFileSync(root + 'web/face.js', 'utf8').replace(/export \{[^}]*\};/, '');
await page.addScriptTag({content: `${face};loadVocabulary(${JSON.stringify(saved())},${JSON.stringify(recipes(saved()))});
  window.draw = (id, state, size) => { const c = document.createElement('canvas'); c.width = c.height = size; const R = PRESETS[id];
    drawFace(c.getContext('2d'), size, R, targetsFor(state, .8, R), 1.3, {sky: null}); return c.toDataURL('image/webp', .92); };`});
const font = readFileSync(root + 'web/fonts/lab.woff2').toString('base64');

const expected = [];
for (const name of ['card', 'sticker']) {
  let html = readFileSync(folder + name + '.html', 'utf8');
  html = html.replace(/\n?<style data-font>.*?<\/style>/s, '').replace('</head>', `<style data-font>@font-face{font-family:"Chakra Petch";font-weight:700;src:url(data:font/woff2;base64,${font}) format("woff2")}</style>\n</head>`);
  html = html.replace(/<svg data-qr="([^"]*)"([^>]*?)(?: viewBox="[^"]*")?(?: shape-rendering="[^"]*")?>.*?<\/svg>/gs, (_, text, attrs) => {
    const what = text || (attrs.includes('data-team') && team) || '';
    if (what) expected.push(what);
    return what ? qr(what, attrs) : placeholder(attrs);
  });
  const faces = [...html.matchAll(/<img data-face="([^"]+)"/g)].map(m => m[1]);
  for (const f of new Set(faces)) {
    const [id, state] = f.split(' '), src = await page.evaluate(([id, state, size]) => window.draw(id, state, size), [id, state, f === faces[0] ? 480 : 192]);
    html = html.replaceAll(new RegExp(`<img data-face="${f}"( src="[^"]*")?`, 'g'), `<img data-face="${f}" src="${src}"`);
  }
  writeFileSync(folder + name + '.html', html);
  const print = await browser.newPage();
  await print.goto('file://' + folder + name + '.html');
  await print.evaluate(() => document.fonts.ready);
  await print.pdf({path: folder + name + '.pdf', preferCSSPageSize: true, printBackground: true});
  await print.emulateMedia({media: 'print'});
  const sides = await print.$$('.page, .label');
  for (const [i, side] of sides.entries()) await side.screenshot({path: `${root}build/card/${name}-${i + 1}.png`, scale: 'device'});
  await print.close();
  console.log(`docs/card/${name}.html and ${name}.pdf: ${sides.length} side${sides.length > 1 ? 's' : ''}`);
}

// Reads each QR code back, from a picture of the printed card at 300 dots an inch.
const reader = await browser.newPage({deviceScaleFactor: 300 / 96});
await reader.goto('file://' + folder + 'card.html');
await reader.emulateMedia({media: 'print'});
const read = [];
for (const code of await reader.$$('svg[data-qr]:not([data-qr=""])')) {
  await code.screenshot({path: root + 'build/card/qr.png'});
  try { read.push(execFileSync('python3', ['-c', 'import cv2,sys; print(cv2.QRCodeDetector().detectAndDecode(cv2.imread(sys.argv[1]))[0])', root + 'build/card/qr.png'], {stdio: ['ignore', 'pipe', 'ignore']}).toString().trim()); }
  catch (e) { console.log('Read the QR codes with a phone: checking them here needs Python with OpenCV (pip install opencv-python).'); process.exit(0); }
}
await browser.close();
const wrong = expected.filter((text, i) => read[i] !== text);
console.log(wrong.length ? `QR codes that read wrong: ${wrong.join(', ')} (read ${read.join(', ')})` : `Every QR code reads back: ${read.join(', ')}`);
process.exit(wrong.length ? 1 : 0);
