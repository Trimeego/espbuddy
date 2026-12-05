// A small server for the app prototype. It needs nothing installed but Node and curl.
//
//   node web/prototype/serve.mjs                    mock data only
//   node web/prototype/serve.mjs espbuddy.local     also passes /api on to a real device
//   node web/prototype/serve.mjs --write-mock       rewrites mock.js from vocabulary/vocabulary.json
//
// Then open http://localhost:8480/prototype/
//
// Why a server: the device refuses requests that come from another website's page, so a page opened from disk or from
// localhost cannot talk to it directly. This passes requests on the way a program would send them. It uses curl, as
// the tests do, because macOS keeps new programs off the local network until someone allows them.
import {execFile} from 'node:child_process';
import {createServer} from 'node:http';
import {readFile, writeFile} from 'node:fs/promises';
import {extname, join, normalize} from 'node:path';
import {fileURLToPath} from 'node:url';

const here = fileURLToPath(new URL('.', import.meta.url)), web = join(here, '..');
const args = process.argv.slice(2), port = +(args[args.indexOf('--port') + 1] || 8480) || 8480;
let device = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--port') ?? '';

if (args.includes('--write-mock')) {
  const v = JSON.parse(await readFile(join(web, '../vocabulary/vocabulary.json'), 'utf8'));
  const {characters, ...catalog} = v;
  const map = (o, f) => Object.fromEntries(Object.entries(o).map(([k, x]) => [k, f(x, k)]));
  // Whole recipes, as GET /api/characters?full=1 returns them.
  const whole = (id, c, built_in) => ({schema: 1, id, name: c.name, blurb: c.blurb ?? '', built_in, etag: id,
    ...map(v.defaults, (d, section) => ({...d, ...c[section]}))});
  const list = Object.entries(characters).map(([id, c]) => whole(id, c, true));
  // Two saved ones, so the prototype has something of the family's own.
  list.push(whole('night_owl', {name: 'Night Owl', blurb: 'Made by Dad. Ring eyes, up late.',
    parts: {eye: 'ring', pupil: 'dot', brow: 'tapered_blade', mouth: 'tiny'}, layout: {eyeScale: 1.2},
    palette: {bg: '#10131f', eye: '#ffcc00', feature: '#ffcc00'}, personality: {energy: 0.4}}, false));
  list.push(whole('captain_pickle', {name: 'Captain Pickle', blurb: 'Made by Maya, age 10.',
    parts: {eye: 'soft_circle', pupil: 'iris', brow: 'pill', mouth: 'cat', cheeks: 'dots', highlight: 'on'},
    layout: {eyeScale: 1.15, spacing: 92}, palette: {bg: '#d9f2b4', eye: '#ffffff', pupil: '#17320f', iris: '#3f8f2a', feature: '#17320f', blush: '#ff8fa3'},
    personality: {energy: 1.2, expressiveness: 1.2}}, false));
  const text = '// Made by `node web/prototype/serve.mjs --write-mock` from vocabulary/vocabulary.json. Do not edit by hand.\n'
    + `window.MOCK=${JSON.stringify({catalog, characters: list})};\n`;
  await writeFile(join(here, 'mock.js'), text);
  // face.js as a plain script, for when the page is opened from disk and the browser refuses modules.
  const face = (await readFile(join(web, 'face.js'), 'utf8')).replace(/^export \{(.*)\};$/m, 'window.FACE={get NEUTRAL(){return NEUTRAL},get ST(){return ST},get GESTURES(){return GESTURES},loadVocabulary,drawFace,drawCaption,targetsFor,applyMotion,applyGesture,TAU,clamp};');
  await writeFile(join(here, 'face.classic.js'), '// A copy of ../face.js made by `node web/prototype/serve.mjs --write-mock`. Do not edit by hand.\n(()=>{\n' + face + '\n})();\n');
  console.log(`mock.js written, ${text.length} bytes, ${list.length} characters`);
  process.exit(0);
}

const TYPES = {'.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css',
  '.woff2': 'font/woff2', '.ttf': 'font/ttf', '.png': 'image/png', '.json': 'application/json', '.webp': 'image/webp', '.md': 'text/plain; charset=utf-8'};
const json = (res, status, body) => { res.writeHead(status, {'Content-Type': 'application/json'}); res.end(JSON.stringify(body)); };
const read = req => new Promise(done => { const parts = []; req.on('data', d => parts.push(d)); req.on('end', () => done(Buffer.concat(parts))); });

// Sends one request to the device, without the browser's Origin header.
function pass(req, res, body) {
  const headers = ['content-type', 'authorization', 'if-match', 'if-none-match'].flatMap(h => req.headers[h] ? ['-H', `${h}: ${req.headers[h]}`] : []);
  const child = execFile('curl', ['-sS', '-m', '10', '-X', req.method, ...headers, ...(body.length ? ['--data-binary', '@-'] : []),
    '-w', '\n%{http_code} %{content_type}', `http://${device}${req.url}`], {encoding: 'buffer', maxBuffer: 2e7}, (error, out) => {
    if (error) return json(res, 502, {error: {code: 'unreachable', message: `Can't reach ${device}.`}});
    const end = out.lastIndexOf(10), [, status, type] = out.subarray(end + 1).toString().match(/(\d+) ?(.*)/);
    res.writeHead(+status, type ? {'Content-Type': type} : {});
    res.end(out.subarray(0, end));
  });
  if (body.length) child.stdin.end(body);
}

createServer(async (req, res) => {
  const path = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  // The device refuses other websites' pages, and so must this: it passes requests on without their Origin.
  const mine = [`localhost:${port}`, `127.0.0.1:${port}`], origin = req.headers.origin;
  if (!mine.includes(req.headers.host) || (req.method !== 'GET' && origin && !mine.some(h => origin === 'http://' + h))) return json(res, 403, {error: {code: 'forbidden', message: 'Not from this page.'}});
  if (path === '/_device') {
    // Only a plain host name or address, because it ends up in a curl command.
    if (req.method === 'POST') { const host = JSON.parse(await read(req) || '{}').host ?? ''; if (/^[a-z0-9.\-:]*$/i.test(host)) device = host; }
    return json(res, 200, {host: device});
  }
  if (path.startsWith('/api/')) return device ? pass(req, res, await read(req)) : json(res, 404, {error: {code: 'no_device', message: 'No device was given.'}});
  if (path === '/') { res.writeHead(302, {Location: '/prototype/'}); return res.end(); }
  // The guide and API pages live in docs/. The device serves them at /guide and /api.
  const root = path.startsWith('/docs/') ? join(web, '..') : web;
  const file = normalize(join(root, path.endsWith('/') ? path + 'index.html' : path));
  if (!file.startsWith(root)) return json(res, 403, {});
  try {
    const data = await readFile(file);
    res.writeHead(200, {'Content-Type': TYPES[extname(file)] ?? 'application/octet-stream', 'Cache-Control': 'no-store'});
    res.end(data);
  } catch (e) { json(res, 404, {error: {code: 'not_found', message: 'Not found.'}}); }
}).listen(port, '127.0.0.1', () => console.log(device ? `Prototype at http://localhost:${port}/prototype/?live talking to ${device}` : `Prototype at http://localhost:${port}/prototype/ with made-up data`));
