// Draws the faces, QR codes and font into docs/card/card.html and sticker.html, and prints each as a PDF beside it.
// Usage: node tools/card.mjs. Needs a C compiler and Chrome, as the tests do.
// The QR codes come from the device's own QR library, here on the computer; nothing is sent anywhere. Then each QR
// code is read back from a picture of the printed page, with OpenCV if Python has it, and the run fails if one is wrong.
import {execFileSync} from 'node:child_process';
import {existsSync, mkdirSync, readFileSync, readdirSync, writeFileSync} from 'node:fs';
import {chromium} from 'playwright-core';
import {recipes, saved} from '../test/vocabulary_from_lab.mjs';

const root = new URL('..', import.meta.url).pathname, folder = root + 'docs/card/';
mkdirSync(root + 'build/card', {recursive: true});
execFileSync('cc', ['-O2', '-I', root + 'lib/qr', root + 'tools/card_qr.c', root + 'lib/qr/qrcodegen.c', '-o', root + 'build/card_qr']);

const QUIET = 4;  // modules of white around a code, as the standard asks
function qr(text, attrs) {
  const rows = execFileSync(root + 'build/card_qr', [text]).toString().trim().split('\n'), n = rows.length + 2 * QUIET;
  const path = rows.flatMap((row, y) => [...row].map((m, x) => m === '1' ? `M${x + QUIET} ${y + QUIET}h1v1h-1z` : '')).join('');
  return `<svg data-qr="${text}"${attrs} viewBox="0 0 ${n} ${n}" shape-rendering="crispEdges"><rect width="${n}" height="${n}" fill="#fff"/><path d="${path}" fill="#000"/></svg>`;
}

const browser = await chromium.launch({channel: 'chrome'});
const page = await browser.newPage();
const face = readFileSync(root + 'web/face.js', 'utf8').replace(/export \{[^}]*\};/, '');
await page.addScriptTag({content: `${face};loadVocabulary(${JSON.stringify(saved())},${JSON.stringify(recipes(saved()))});
  window.draw = (id, state, size) => { const c = document.createElement('canvas'); c.width = c.height = size; const R = PRESETS[id];
    drawFace(c.getContext('2d'), size, R, targetsFor(state, .8, R), 1.3, {sky: null}); return c.toDataURL('image/webp', .92); };`});
const font = readFileSync(root + 'web/fonts/lab.woff2').toString('base64');

const expected = [];
for (const name of ['card', 'card-square', 'sticker']) {
  let html = readFileSync(folder + name + '.html', 'utf8');
  html = html.replace(/\n?<style data-font>.*?<\/style>/s, '').replace('</head>', `<style data-font>@font-face{font-family:"Chakra Petch";font-weight:700;src:url(data:font/woff2;base64,${font}) format("woff2")}</style>\n</head>`);
  html = html.replace(/<svg data-qr="([^"]*)"([^>]*?)(?: viewBox="[^"]*")?(?: shape-rendering="[^"]*")?>.*?<\/svg>/gs, (_, text, attrs) => {
    expected.push(text);
    return qr(text, attrs);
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
  if (name === 'card-square') {
    await sheet(html, folder + 'card-square-sheet.pdf');
    await gift(html);
  }
}

// Four square cards to a letter sheet, front then back, for a print shop: colour, double-sided, flipped on the long
// edge. The cards touch, in an 8 inch block centred on the sheet, so the back lands behind the front even when it's
// flipped, and a cut a little off still shows the card's own colour. Crop marks in the margin show the six cuts.
async function sheet(html, pdf) {
  const [, head] = html.match(/<head>([\s\S]*?)<\/head>/), sides = [...html.matchAll(/<section class="page[\s\S]*?<\/section>/g)].map(m => m[0]);
  const at = [.25, 4.25, 8.25], down = [1.5, 5.5, 9.5], len = .2, gap = .06;
  const marks = [...at.flatMap(x => [`<i style="left:${x}in;top:${down[0] - gap - len}in;height:${len}in"></i>`, `<i style="left:${x}in;top:${down[2] + gap}in;height:${len}in"></i>`]),
    ...down.flatMap(y => [`<i style="top:${y}in;left:${at[0] - gap - len}in;width:${len}in"></i>`, `<i style="top:${y}in;left:${at[2] + gap}in;width:${len}in"></i>`])].join('');
  const block = side => `<div class="sheet"><div class="block">${side.repeat(4)}</div>${marks}</div>`;
  const page = `<!DOCTYPE html><html lang="en"><head>${head.replace('@page{size:4in 4in;margin:0}', '')}<style>
@page{size:8.5in 11in;margin:0} html{background:none} .sheet{position:relative;width:8.5in;height:11in;page-break-after:always;background:#fff}
.block{position:absolute;left:.25in;top:1.5in;width:8in;height:8in;display:grid;grid-template-columns:4in 4in;background:#f3f1ea}
.block .page{margin:0;page-break-after:auto}
.sheet i{position:absolute;display:block;background:#000;min-width:.5pt;min-height:.5pt}
</style></head><body>${sides.map(block).join('')}</body></html>`;
  writeFileSync(root + 'build/card/sheet.html', page);
  const print = await browser.newPage();
  await print.goto('file://' + root + 'build/card/sheet.html');
  await print.evaluate(() => document.fonts.ready);
  await print.pdf({path: pdf, preferCSSPageSize: true, printBackground: true});
  await print.close();
  console.log(`${pdf.slice(root.length)}: four cards a side, on letter, with crop marks`);
}

// Gift copies of the square card, with the giver's own marks small in the front's corners, at the top in one and at
// the bottom in the other: docs/card/private/left.* and right.* (PNG or SVG). That folder stays out of git, and so do
// the cards made from it.
async function gift(html) {
  const mine = root + 'docs/card/private/', files = existsSync(mine) ? readdirSync(mine) : [];
  const mark = side => files.find(f => new RegExp(`^${side}\\.(png|svg)$`).test(f));
  if (!mark('left') && !mark('right')) return;
  const img = side => {
    const f = mark(side);
    if (!f) return '';
    const type = f.endsWith('.svg') ? 'image/svg+xml' : 'image/png';
    return `<img class="corner ${side}" alt="" src="data:${type};base64,${readFileSync(mine + f).toString('base64')}">`;
  };
  for (const [name, edge] of [['card-square-gift', 'top'], ['card-square-gift-bottom', 'bottom']]) {
    const page = html.replace('</style>', `.front{position:relative}
.corner{position:absolute;${edge}:.14in;height:.3in;width:auto;opacity:.8}
.corner.left{left:.2in}
.corner.right{right:.17in}
</style>`).replace('<section class="page front">', `<section class="page front">${img('left')}${img('right')}`);
    writeFileSync(mine + name + '.html', page);
    const print = await browser.newPage();
    await print.goto('file://' + mine + name + '.html');
    await print.evaluate(() => document.fonts.ready);
    await print.pdf({path: mine + name + '.pdf', preferCSSPageSize: true, printBackground: true});
    await print.close();
    console.log(`docs/card/private/${name}.pdf: the square card with your own marks at the ${edge}`);
    await sheet(page, mine + name + '-sheet.pdf');
  }
}

// Reads each QR code back, from a picture of the printed card at 300 dots an inch.
const reader = await browser.newPage({deviceScaleFactor: 300 / 96});
const read = [];
for (const name of ['card', 'card-square', 'sticker']) {
await reader.goto('file://' + folder + name + '.html');
await reader.emulateMedia({media: 'print'});
for (const code of await reader.$$('svg[data-qr]:not([data-qr=""])')) {
  await code.screenshot({path: root + 'build/card/qr.png'});
  try { read.push(execFileSync('python3', ['-c', 'import cv2,sys; print(cv2.QRCodeDetector().detectAndDecode(cv2.imread(sys.argv[1]))[0])', root + 'build/card/qr.png'], {stdio: ['ignore', 'pipe', 'ignore']}).toString().trim()); }
  catch (e) { console.log('Read the QR codes with a phone: checking them here needs Python with OpenCV (pip install opencv-python).'); process.exit(0); }
}
}
await browser.close();
const wrong = expected.filter((text, i) => read[i] !== text);
console.log(wrong.length ? `QR codes that read wrong: ${wrong.join(', ')} (read ${read.join(', ')})` : `Every QR code reads back: ${read.join(', ')}`);
process.exit(wrong.length ? 1 : 0);
