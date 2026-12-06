// Uses the Character Lab in a browser against a running device. Usage: node test/lab.mjs [chromium|firefox|webkit]
// The last two need: npx playwright-core install firefox webkit. WebKit is what Safari is built on.
// Requests go through curl, because macOS keeps other programs off the local network until someone allows them.
import {execFile} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {promisify} from 'node:util';
import * as playwright from 'playwright-core';

const run = promisify(execFile), URL = 'http://espbuddy.local/', LAB = URL + 'lab';
const kind = process.argv[2] ?? 'chromium', browser = await playwright[kind].launch(kind === 'chromium' ? {channel: 'chrome'} : {});
let failures = 0, reachable = true;
const check = (ok, text) => { if (!ok) failures++; console.log(ok ? 'ok  ' : 'FAIL', text); };
const sleep = ms => new Promise(done => setTimeout(done, ms));
const curl = async (url, body, method = body ? 'POST' : 'GET', headers = {}) => {
  const conditions = ['if-match', 'if-none-match'].flatMap(h => headers[h] ? ['-H', `${h}: ${headers[h]}`] : []);
  const {stdout} = await run('curl', ['-sS', '-m', '10', '--compressed', '-w', '\n%{http_code} %{content_type}', '-X', method, ...conditions, url, ...(body ? ['--json', body] : [])], {maxBuffer: 1e7});
  const end = stdout.lastIndexOf('\n'), [, status, contentType] = stdout.slice(end + 1).match(/(\d+) (.*)/);
  return {status: +status, contentType, body: stdout.slice(0, end)};
};
const state = async () => JSON.parse((await curl(URL + 'api/state')).body);
const express = message => curl(URL + 'api/express', JSON.stringify(message));

async function open(viewport) {
  const context = await browser.newContext({viewport, deviceScaleFactor: 2, hasTouch: viewport.width < 600});
  const page = await context.newPage();
  page.sent = [];
  page.on('pageerror', e => check(false, 'page error: ' + e.message));
  await page.route('**', async route => {
    const request = route.request();
    if (!request.url().startsWith(URL)) { check(false, 'outside request: ' + request.url()); return route.abort(); }
    if (!reachable) return route.abort();
    if (request.url().endsWith('/express')) page.sent.push({at: Date.now(), ...request.postDataJSON()});
    await curl(request.url(), request.postData(), request.method(), request.headers()).then(reply => route.fulfill(reply), e => { console.log(e.message); return route.abort(); }).catch(() => {});
  });
  await page.goto(LAB);
  await page.waitForSelector('main:not([hidden])');
  return page;
}

// Leaves the device as it was: touches only characters whose id starts like this, then puts back the settings
// and the face that was showing.
const MINE = 'lab_test_owl';
const mine = async () => JSON.parse((await curl(URL + 'api/characters')).body).characters.map(c => c.id).filter(id => id.startsWith(MINE));
const removeMine = async () => { for (const id of await mine()) await curl(`${URL}api/characters/${id}`, null, 'DELETE'); };

async function test() {
  const page = await open({width: 1280, height: 900});
  const status = () => page.textContent('#status');
  const slide = (selector, value) => page.$eval(selector, (e, v) => { e.value = v; e.dispatchEvent(new Event('input', {bubbles: true})); }, value);
  check(!await page.evaluate(() => isSecureContext), 'runs without HTTPS, as on the device');
  await page.waitForSelector('#show:not([disabled])');

  // Show on device, with unsaved edits and a caption.
  await page.selectOption('#preset', 'alley_cat');
  await page.click('[data-sc=curious]');
  await page.fill('#caption', "It's me");
  await slide('[data-lay=eyeX]', 20);
  check(await page.textContent('#modified') === 'modified', 'says the character is modified');
  await page.click('#show');
  await page.waitForFunction(() => document.querySelector('#show').textContent === 'Shown');
  let s = await state();
  check(s.character === 'alley_cat' && s.state === 'curious' && s.caption === "It's me", 'shows on the device');
  check(JSON.stringify(page.sent.at(-1).overrides) === '{"layout":{"eyeX":20}}', 'sends only the change');

  // Copy as curl gives a command that works.
  await page.evaluate(() => document.addEventListener('copy', () => window.copied = document.activeElement.value));
  await page.click('#copycurl');
  const command = await page.evaluate(() => window.copied);
  const copied = await run('sh', ['-c', command.replace('curl', 'curl -sS')]);
  check(JSON.parse(copied.stdout).warnings.length === 0 && JSON.parse(copied.stdout).caption === "It's me", 'copied command works: ' + command);

  // Live follow.
  await page.click('#live');
  await sleep(600);
  const from = page.sent.length;
  for (let i = 0; i < 60; i++) { await slide('[data-lay=eyeX]', i - 30); await sleep(16); }
  await sleep(600);
  const sends = page.sent.slice(from), gaps = sends.slice(1).map((m, i) => m.at - sends[i].at);
  check(sends.length > 3 && Math.min(...gaps) >= 95 && sends.at(-1).overrides.layout.eyeX === 29, `follows edits: ${sends.length} messages in a second, ending on the newest`);
  await slide('[data-lay=eyeX]', 0);
  await sleep(500);
  check(!page.sent.at(-1).overrides, 'undoing an edit undoes it on the device');
  await page.click('[data-g=wink]');
  await sleep(500);
  check(page.sent.filter(m => m.gesture).length === 1, 'plays a gesture once');
  await sleep(2500);
  check(await page.getAttribute('#live', 'aria-pressed') === 'true', 'stays on while nobody else changes the display');
  await express({character: 'cyclops', state: 'happy', caller: 'Doorbell'});
  await sleep(3000);
  let held = await state();
  check(await page.getAttribute('#live', 'aria-pressed') === 'true' && held.character !== 'cyclops' && held.waiting === 'Doorbell' && /Doorbell is waiting/.test(await status()),
    'holds the display while another caller waits: ' + await status());
  await sleep(9000);
  check((await state()).held_by?.startsWith('Character Lab'), 'keeps the hold past its first 15 seconds');
  await page.click('#live');
  await sleep(800);
  held = await state();
  check(held.character === 'cyclops' && held.caller === 'Doorbell' && held.held_by === null, 'turning it off shows what waited');

  // Lost connection, reload and unsaved edits.
  await slide('[data-lay=eyeX]', 12);
  reachable = false;
  await page.waitForSelector('#show[disabled]');
  check(/kept/.test(await status()), 'says so when the device is gone: ' + await status());
  reachable = true;
  await page.waitForSelector('#show:not([disabled])');
  await page.reload();
  await page.waitForSelector('main:not([hidden])');
  check(await page.inputValue('#preset') === 'alley_cat' && await page.inputValue('[data-lay=eyeX]') === '12' && await page.inputValue('#caption') === "It's me", 'edits survive a reload');
  await page.click('[data-pr=cyclops]');
  await page.click('#ask button[value=""]');
  check(await page.inputValue('#preset') === 'alley_cat', 'asks before discarding edits');
  await page.click('[data-pr=cyclops]');
  await page.click('#ask button[value=yes]');
  await page.waitForFunction(() => document.querySelector('#preset').value === 'cyclops');
  check(await page.textContent('#modified') === '', 'loads the other character');

  // The life of a saved character.
  const character = async id => JSON.parse((await curl(`${URL}api/characters/${id}`)).body);
  const said = text => page.waitForFunction(t => document.querySelector('#status').textContent.includes(t), text);
  const name = async text => { await page.fill('#ask input', text); await page.press('#ask input', 'Enter'); };
  check(await page.isHidden('#save') && await page.isHidden('#delete'), 'built-in characters cannot be saved over or deleted');
  await slide('[data-lay=eyeScale]', 1.15);
  await slide('[data-per=energy]', .35);
  await page.click('#saveas');
  await name('Lab Test Öwl');
  await said('Its id is lab_test_owl');
  check((await character('lab_test_owl')).layout.eyeScale === 1.15 && await page.textContent('#modified') === '', 'saves a copy under a readable id');
  await page.click('#default');
  await said('starts');
  await slide('[data-lay=eyeX]', 7);
  await page.click('#save');
  await said('Saved');
  check((await character('lab_test_owl')).layout.eyeX === 7, 'saves changes');
  await curl(URL + 'api/characters/lab_test_owl', '{"name":"Other"}', 'PUT');
  await slide('[data-lay=eyeX]', 9);
  await page.click('#save');
  await page.click('#ask button[value=""]');
  check((await character('lab_test_owl')).name === 'Other', 'does not overwrite someone else\'s change without asking');
  await page.click('#save');
  await page.click('#ask button[value=yes]');
  await page.waitForFunction(() => document.querySelector('#modified').textContent === '');
  await page.click('#rename');
  await name('Lab Test Owl <img src onerror=hacked=1>');
  await page.waitForFunction(() => document.querySelector('#preset').selectedOptions[0].text.includes('<img'));
  check(await page.evaluate(() => !window.hacked && !document.querySelector('main img')), 'shows names as plain text');
  await page.click('#delete');
  await said('Deleted');
  check((await curl(URL + 'api/characters/lab_test_owl')).status === 404 && await page.inputValue('#preset') === 'classic_bot', 'deletes');
  await page.click('#undo');
  await said('is back');
  const settings = JSON.parse((await curl(URL + 'api/settings')).body);
  check((await character('lab_test_owl')).layout.eyeX === 9 && settings.default_character === 'lab_test_owl', 'undo brings back the character, still the default');
  const [file] = await Promise.all([page.waitForEvent('download'), page.click('#exportall')]);
  const exported = JSON.parse(readFileSync(await file.path(), 'utf8'));
  exported.characters = exported.characters.filter(c => c.id.startsWith(MINE));
  const give = data => page.setInputFiles('#file', {name: 'x.json', mimeType: 'application/json', buffer: Buffer.from(JSON.stringify(data))});
  const before = JSON.stringify(await character('lab_test_owl'));
  await curl(URL + 'api/characters/lab_test_owl', null, 'DELETE');
  await page.reload();
  await page.waitForSelector('main:not([hidden])');
  await give(exported);
  await said('Imported');
  check(JSON.stringify(await character('lab_test_owl')) === before, 'export and import give the same character');
  exported.characters[0].layout.eyeX = 1;
  await give(exported);
  await page.waitForSelector('#ask[open]');
  check(await page.evaluate(() => document.activeElement.tagName) === 'P', 'asks about a taken id, with nothing preselected');
  await page.screenshot({path: 'build/lab-import.png'});
  await page.click('#ask button[value=both]');
  await said('Imported 1');
  await give({hello: 1});
  await said('does not hold');
  const list = await mine();
  check(list.length === 2, 'keeps both: ' + list);
  await removeMine();
  await page.reload();
  await page.waitForSelector('main:not([hidden])');

  await page.selectOption('#preset', 'alley_cat');
  await page.evaluate(() => window.scrollTo({top: 0, behavior: 'instant'}));
  await sleep(1500);
  await page.screenshot({path: 'build/lab-desktop.png'});
  await page.evaluate(() => window.scrollTo({top: 900, behavior: 'instant'}));
  await sleep(500);
  check(await page.$eval('.device', e => e.getBoundingClientRect().top) === 0, 'keeps the device bar in view');
  await page.screenshot({path: 'build/lab-desktop-scrolled.png'});

  const phone = await open({width: 390, height: 844});
  await phone.selectOption('#preset', 'kawaii_pet');
  await sleep(800);
  await phone.screenshot({path: 'build/lab-phone.png'});
  await phone.evaluate(() => window.scrollTo(0, 700));
  await sleep(300);
  await phone.screenshot({path: 'build/lab-phone-scrolled.png'});
  check(await phone.evaluate(() => document.documentElement.scrollWidth <= innerWidth), 'fits a phone');
}

await removeMine();  // left by a run that was stopped
const before = (await curl(URL + 'api/settings')).body, {character: shown, state: face, intensity, caption, caller} = await state();
try {
  await test();
} catch (e) {
  check(false, e.stack);
} finally {
  await browser.close();
  await express({character: shown, state: face, intensity, caption, caller});
  await curl(URL + 'api/settings', before, 'PATCH');
  await removeMine();
}
console.log(failures, 'failures');
process.exit(failures ? 1 : 0);
