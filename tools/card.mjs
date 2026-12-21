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
    drawFace(c.getContext('2d'), size, R, targetsFor(state, .8, R), 1.3, {sky: null}); return c.toDataURL('image/webp', .92); };
  // Grey, with the darkest tones pushed to black and the lightest to white, so a printer's dots don't muddy them.
  window.grey = (c, dark, light) => { const x = c.getContext('2d'), d = x.getImageData(0, 0, c.width, c.height), p = d.data;
    for (let i = 0; i < p.length; i += 4) { const y = .299 * p[i] + .587 * p[i + 1] + .114 * p[i + 2];
      p[i] = p[i + 1] = p[i + 2] = Math.max(0, Math.min(255, (y - dark) / (light - dark) * 255)); }
    x.putImageData(d, 0, 0); return c.toDataURL('image/png'); };
  window.drawBW = (id, state, size) => { const c = document.createElement('canvas'); c.width = c.height = size; const R = PRESETS[id];
    drawFace(c.getContext('2d'), size, R, targetsFor(state, .8, R), 1.3, {sky: null}); return grey(c, 50, 225); };
  window.greyBW = async src => { const i = new Image(); i.src = src; await i.decode(); const c = document.createElement('canvas');
    c.width = i.width; c.height = i.height; c.getContext('2d').drawImage(i, 0, 0); return grey(c, 110, 215); };`});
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
    await folded(html, folder + 'card-square-bw.pdf');
    await folded(html, folder + 'card-square-color.pdf', true);
    await flat(html, folder + 'card-flat-color.pdf');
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

// The square card for a black and white printer, on one side of one letter sheet: back and front side by side, folded
// between them with the print outside, so it opens like a greeting card and is blank inside for a note. Two to a sheet.
// Everything is black on white, because a laser prints grey and cream as dots; only the faces keep some greys.
// With colour, for a home colour printer: the faces, the marks and the teal keep their colours, still on white paper.
async function folded(html, pdf, colour = false) {
  const {head, front, back} = await panels(html, colour);
  const card = `<div class="card">${back}${front}</div>`;
  const out = `<!DOCTYPE html><html lang="en"><head>${head}<style>
@page{size:8.5in 11in;margin:0} html{background:none} body,.mute{color:#000} ${colour ? '' : '.tagline,.where b.title{color:#000} ol li::before{background:#000}'}
.sheet{position:relative;width:8.5in;height:11in;background:#fff}
.block{position:absolute;left:.25in;top:1.5in;width:8in;height:8in;border:.5pt solid #000}
.card{display:flex;width:8in;height:4in;margin:-.5pt 0 0 -.5pt} .card+.card{margin-top:0;border-top:.5pt solid #000}
.page,.card .page{margin:0;background:none;page-break-after:auto;flex:none}
.bezel{box-shadow:none;background:#000} .corner{opacity:1}
.cast{gap:.08in} .cast img{width:.48in;height:.48in;background:#000;padding:.02in}
.small{font-size:8pt} .where .small{font-size:7.6pt} .where{hyphens:none} .where b{white-space:nowrap} .back ol{font-size:8.7pt}
.foot{gap:.06in} .code{width:.92in;font-size:6.8pt} .code svg{width:.92in;height:.92in}
.fold{position:absolute;left:4.25in;width:0;height:.3in;border-left:1pt dashed #000}
.tip{position:absolute;left:0;width:100%;text-align:center;font-size:9pt}
</style></head><body><div class="sheet">
<p class="tip" style="top:.75in">Print one side at actual size (100%). Fold at the dashed marks with the print outside, then cut on the lines.</p>
<i class="fold" style="top:1.12in"></i><i class="fold" style="top:9.58in"></i>
<div class="block">${card}${card}</div></div></body></html>`;
  const name = await printed(out, pdf);
  if (name === 'card-square-bw') expected.push(...[...out.matchAll(/<svg data-qr="([^"]+)"/g)].map(m => m[1]));
  console.log(`${pdf.slice(root.length)}: two folded cards on one side of a letter sheet, ${colour ? 'a few colours on white' : 'black and white'}`);
}

// The square card's two sides, with the faces drawn again, larger, and in greys unless it's for a colour printer.
async function panels(html, colour) {
  const [, head] = html.match(/<head>([\s\S]*?)<\/head>/);
  let [front, back] = [...html.matchAll(/<section class="page[\s\S]*?<\/section>/g)].map(m => m[0]);
  for (const f of new Set([...front.matchAll(/<img data-face="([^"]+)"/g)].map(m => m[1]))) {
    const src = await page.evaluate(([id, state, colour]) => window[colour ? 'draw' : 'drawBW'](id, state, 720), [...f.split(' '), colour]);
    front = front.replaceAll(new RegExp(`<img data-face="${f}" src="[^"]*"`, 'g'), `<img data-face="${f}" src="${src}"`);
  }
  if (!colour) for (const [, src] of front.matchAll(/<img class="corner [^>]*src="(data:image\/png[^"]*)"/g)) front = front.replace(src, await page.evaluate(src => window.greyBW(src), src));
  back = back.replaceAll('Wi-Fi', '<span style="white-space:nowrap">Wi-Fi</span>');
  return {head: head.replace('@page{size:4in 4in;margin:0}', ''), front, back};
}

async function printed(out, pdf) {
  const name = pdf.split('/').pop().replace('.pdf', ''), file = `${root}build/card/${name}.html`;
  writeFileSync(file, out);
  const print = await browser.newPage();
  await print.goto('file://' + file);
  await print.evaluate(() => document.fonts.ready);
  await print.pdf({path: pdf, preferCSSPageSize: true, printBackground: true});
  await print.close();
  return name;
}

// The card without a fold, to lay on top in the box: 4 by 8 inches, reading from top to bottom, with the giver's marks in
// the bottom corners. Two side by side on one side of a letter sheet, in colour on white paper.
async function flat(html, pdf) {
  const {head, front, back} = await panels(html, true);
  const marks = [...front.matchAll(/<img class="corner [^>]*>/g)].map(m => m[0]).join('');
  const card = `<div class="flat">${front.replace(/<img class="corner [^>]*>/g, '')}${back}${marks}</div>`;
  const out = `<!DOCTYPE html><html lang="en"><head>${head}<style>
@page{size:8.5in 11in;margin:0} html{background:none} body,.mute{color:#000}
.sheet{position:relative;width:8.5in;height:11in;background:#fff}
.tip{position:absolute;left:0;top:.95in;width:100%;text-align:center;font-size:9pt}
.block{position:absolute;left:.25in;top:1.5in;width:8in;height:8in;outline:.5pt solid #000;display:flex}
.flat{position:relative;width:4in;height:8in;padding:.24in .24in ${marks ? '.6in' : '.24in'};display:flex;flex-direction:column} .flat+.flat{border-left:.5pt solid #000}
.page{width:auto;height:auto;margin:0;padding:0;background:none;page-break-after:auto;overflow:visible}
.front{position:static;gap:.1in} .front h1{font-size:23pt} .bezel{width:1.62in;box-shadow:none;background:#000}
.cast{gap:.08in} .cast img{width:.48in;height:.48in;background:#000;padding:.02in} .plug{font-size:11pt} .front .small{font-size:8.5pt;margin-top:-.05in}
.back{flex:1;margin-top:.15in;padding-top:.15in;border-top:1pt solid #0b7565} .back ol{font-size:8.7pt}
.foot{gap:.06in} .where{hyphens:none} .where b{white-space:nowrap} .where .small{font-size:7.6pt}
.code{width:.92in;font-size:6.8pt} .code svg{width:.92in;height:.92in}
.corner{top:auto;bottom:.17in;height:.32in;opacity:1} .corner.left{left:.24in} .corner.right{right:.24in}
</style></head><body><div class="sheet"><p class="tip">Print one side at actual size (100%), then cut on the lines.</p>
<div class="block">${card}${card}</div></div></body></html>`;
  const name = await printed(out, pdf);
  if (name === 'card-flat-color') expected.push(...[...out.matchAll(/<svg data-qr="([^"]+)"/g)].map(m => m[1]));
  console.log(`${pdf.slice(root.length)}: two flat 4 by 8 inch cards on one side of a letter sheet`);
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
    await folded(page, mine + name + '-bw.pdf');
    await folded(page, mine + name + '-color.pdf', true);
    if (edge === 'bottom') await flat(page, mine + 'card-flat-gift-color.pdf');
  }
}

// Reads each QR code back, from a picture of the printed card at 300 dots an inch.
const reader = await browser.newPage({deviceScaleFactor: 300 / 96});
const read = [];
for (const name of ['card', 'card-square', 'card-square-bw', 'card-flat-color', 'sticker']) {
await reader.goto('file://' + (/-bw$|-color$/.test(name) ? root + 'build/card/' : folder) + name + '.html');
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
