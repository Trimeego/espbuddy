// Stages shows on the Conversations page (web/talk.js) in Chrome on a phone-sized touch screen, against three
// pretend boards: casting by drag and by tap, a person standing in, the line up, remembering, and playing, plain and
// dressed. Each board must get back exactly what it showed, and an undressed show must send no character.
// Needs no device. Usage: node test/conversations_page.mjs [folder for pictures]
import {readFileSync, mkdirSync} from 'node:fs';
import {extname} from 'node:path';
import {chromium} from 'playwright-core';
import {saved, recipes} from './vocabulary_from_lab.mjs';
const root = new URL('../', import.meta.url), shots = process.argv[2];
if (shots) mkdirSync(shots, {recursive: true});
const picture = (name, full = true) => shots ? page.screenshot({path: `${shots}/${name}.png`, fullPage: full}) : null;
const vocab = saved(), chars = recipes(vocab);
// Three pretend boards: each keeps its state and records every message sent to it.
const boards = {'stage.test': {character: 'buddy_duck', state: 'happy', requested_state: 'happy', intensity: 0.6},
  'wiz.test': {character: 'buddy_duck', state: 'neutral', requested_state: 'neutral', intensity: 0.7}, 'hunter.test': {character: 'buddy_duck', state: 'curious', requested_state: 'curious', intensity: 0.5}};
const start = JSON.parse(JSON.stringify(boards)), got = Object.fromEntries(Object.keys(boards).map(k => [k, []]));
const browser = await chromium.launch({channel: 'chrome'});
const ctx = await browser.newContext({viewport: {width: 400, height: 860}, hasTouch: true, isMobile: true, deviceScaleFactor: 2});
const page = await ctx.newPage();
const errors = []; page.on('pageerror', e => errors.push(e.message)); page.on('console', m => m.type() === 'error' && errors.push(m.text()));
await page.route(/https?:\/\/(stage|wiz|hunter)\.test\/.*/, async r => {
  const u = new URL(r.request().url()), b = boards[u.host];
  const cors = {'Access-Control-Allow-Origin': '*', 'Access-Control-Allow-Headers': '*'};
  if (r.request().method() === 'OPTIONS') return r.fulfill({status: 204, headers: cors});
  if (u.pathname === '/api/state') return r.fulfill({json: b, headers: cors});
  if (u.pathname === '/api/express') { const m = JSON.parse(r.request().postData()); got[u.host].push(m);
    if (m.state) Object.assign(b, {state: m.state, requested_state: m.state, intensity: m.intensity ?? 0.7}); if (m.character) b.character = m.character; return r.fulfill({json: {ok: true}, headers: cors}); }
  if (u.pathname === '/vocab.json') return r.fulfill({json: [vocab, chars]});
  if (u.pathname === '/conversations.json') return r.fulfill({path: new URL('web/conversations.json', root).pathname});
  const file = u.pathname === '/' ? 'test/conversations_page.html' : u.pathname.slice(1);
  try { return r.fulfill({body: readFileSync(new URL(file, root)), contentType: {'.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.ttf': 'font/ttf', '.woff2': 'font/woff2'}[extname(file)] ?? 'application/octet-stream'}); }
  catch { return r.fulfill({status: 404}); }
});
await page.goto('http://stage.test/');
await page.waitForSelector('button[data-do=talkstage][data-v=road_trip]:not([disabled])', {timeout: 15000});
await page.waitForTimeout(300);
await picture('1-scripts', false);
await page.click('button[data-do=talkstage][data-v=road_trip]');
await page.waitForSelector('.tk-role'); await page.waitForTimeout(300);
const cdp = await ctx.newCDPSession(page);
const center = async sel => { const b = await page.locator(sel).first().boundingBox(); return {x: b.x + b.width / 2, y: b.y + b.height / 2}; };
async function touchDrag(from, to, dx = 0) {
  await page.locator(from).first().scrollIntoViewIfNeeded();
  const a = await center(from), H = 860;
  let b = await center(to);
  const move = async (x, y) => cdp.send('Input.dispatchTouchEvent', {type: 'touchMove', touchPoints: [{x, y}]});
  await cdp.send('Input.dispatchTouchEvent', {type: 'touchStart', touchPoints: [a]});
  // Out of sight: hold the finger at the edge until the page scrolls it into view, as a person would.
  if (b.y < 40 || b.y > H - 40) {
    const ey = b.y < 40 ? 30 : H - 30;
    for (let i = 1; i <= 6; i++) await move(a.x, a.y + (ey - a.y) * i / 6);
    for (let n = 0; n < 200 && ((b = await center(to)).y < 80 || b.y > H - 80); n++) { await move(a.x, ey + (n % 2)); await page.waitForTimeout(30); }
    a.y = ey;
  }
  for (let i = 1; i <= 12; i++) await move(a.x + (b.x - a.x) * i / 12, a.y + (b.y - a.y) * i / 12);
  for (let n = 0; n < 3; n++) { await page.waitForTimeout(80); b = await center(to); await move(b.x + dx, b.y); }
  await cdp.send('Input.dispatchTouchEvent', {type: 'touchEnd', touchPoints: []});
  await page.waitForTimeout(500);
}
const show = () => page.evaluate(() => JSON.parse(localStorage['talk.show.road_trip'] ?? 'null'));
const results = {};
let s;
await picture('2-cast');
await touchDrag('.tk-role[data-v=C] [data-drag=buddy]', '.tk-bench');
s = await show(); results.dragOffstage = s.cast.C === null;
const was = s.cast;
await touchDrag('.tk-role[data-v=B] [data-drag=buddy]', '.tk-role[data-v=A]');
s = await show(); results.swap = s.cast.A === was.B && s.cast.B === was.A;
await page.locator('.tk-bench [data-drag=buddy]').first().tap(); await page.waitForTimeout(200);
results.picked = await page.locator('.tk-bench .tk-pick').count() === 1;
await page.locator('.tk-role[data-v=C]').tap({position: {x: 12, y: 12}}); await page.waitForTimeout(300);
s = await show(); results.tapPlace = !!s.cast.C;
await page.locator('button[data-do=talkfree][data-v=C]').tap(); await page.waitForTimeout(300);
s = await show(); results.personInstead = s.cast.C === null;
await touchDrag('.tk-slot[data-v=C] [data-drag=slot]', `.tk-slot[data-v=${s.order[0]}]`);
s = await show(); results.reorder = s.order[0] === 'C';
// Kept on this phone: leave and come back.
await page.locator('button[data-do=talkclose]').tap(); await page.click('button[data-do=talkstage][data-v=road_trip]'); await page.waitForTimeout(200);
results.remembered = JSON.stringify(await show()) === JSON.stringify(s);
await page.locator('.tk-line').scrollIntoViewIfNeeded();
await picture('3-staged');
// Play with the kid left to a person.
for (const k in got) got[k].length = 0;
await page.locator('button[data-do=talkplay]').tap();
const prompts = new Set(); let shot = 0;
await page.waitForSelector('button[data-do=talkstop]');
while (await page.$('button[data-do=talkstop]')) {
  const t = (await page.locator('.tk-prompt').innerText().catch(() => '')).replace(/\s+/g, ' ');
  if (t) prompts.add(t);
  if (/say it now/.test(t) && !shot++) await picture('4-person-line');
  await page.waitForTimeout(300);
}
const host = {espbuddy: 'stage.test', 'wiz-buddy': 'wiz.test', 'hunter-buddy': 'hunter.test'};
const sent = Object.entries(got).filter(([, l]) => l.length).map(([h]) => h);
results.onlyCastSent = sent.length === 2 && !sent.includes(host[s.cast.C ?? 'none'] ?? '') && Object.values(s.cast).filter(Boolean).every(n => sent.includes(host[n]));
results.noCharacter = Object.values(got).flat().every(m => !('character' in m));
results.restored = Object.keys(boards).every(k => ['character', 'requested_state', 'intensity'].every(f => boards[k][f] === start[k][f]));
results.personPrompted = [...prompts].some(p => /say it now/.test(p)) && [...prompts].some(p => /Up next/.test(p)) && [...prompts].some(p => /Starting in/.test(p));
// Four roles fit the phone's width: the first dragged to the last place, the other way along the line.
await page.locator('button[data-do=talkclose]').tap(); await page.click('button[data-do=talkstage][data-v=family_dinner]'); await page.waitForTimeout(200);
results.fourFit = await page.evaluate(() => { const l = document.querySelector('.tk-line'), slots = [...l.querySelectorAll('.tk-slot')]; return slots.length === 4 && new Set(slots.map(e => e.offsetTop)).size === 1 && l.scrollWidth <= l.clientWidth; });
const fd = (await page.evaluate(() => [...document.querySelectorAll('.tk-slot')].map(e => e.dataset.v)));
// A new show starts from where the buddies stood last time (the road trip put wiz-buddy before espbuddy), not the
// order they were found in: the dinner's first role goes to wiz-buddy.
results.deskOrder = (await page.locator('.tk-role[data-v=A] [data-drag=buddy]').getAttribute('data-v')) === 'wiz-buddy';
await touchDrag(`.tk-slot[data-v=${fd[0]}] [data-drag=slot]`, `.tk-slot[data-v=${fd[3]}]`, 20);
results.fourReorder = JSON.stringify((await page.evaluate(() => JSON.parse(localStorage['talk.show.family_dinner']))).order) === JSON.stringify([...fd.slice(1), fd[0]]);
await picture('5-four');
// Dressed: bad_joke's roles suit classic_bot and stoic_veteran; they wear them for the scene, then their own again.
await page.locator('button[data-do=talkclose]').tap(); await page.click('button[data-do=talkstage][data-v=bad_joke]'); await page.waitForTimeout(200);
await page.locator('input[data-do=talkdress]').check();
for (const k in got) got[k].length = 0;
await page.locator('button[data-do=talkplay]').tap();
await page.waitForSelector('button[data-do=talkstop]');
await page.waitForFunction(() => !document.querySelector('button[data-do=talkstop]'), null, {timeout: 120000});
const wore = Object.fromEntries(Object.entries(got).filter(([, l]) => l.length).map(([h, l]) => [h, [...new Set(l.map(m => m.character))]]));
results.dressedWore = Object.values(wore).some(c => c.includes('classic_bot')) && Object.values(wore).some(c => c.includes('stoic_veteran'));
results.dressRestored = Object.keys(boards).every(k => boards[k].character === start[k].character && boards[k].intensity === start[k].intensity);
for (const [k, ok] of Object.entries(results)) console.log(ok ? 'ok  ' : 'FAIL', k);
for (const e of errors) console.log('FAIL page error:', e);
await browser.close();
process.exit(Object.values(results).every(Boolean) && !errors.length ? 0 : 1);
