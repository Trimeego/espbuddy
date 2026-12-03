// Uses the Character Lab in Chrome against a running device. Usage: node test/lab.mjs
// Requests go through curl, because macOS keeps other programs off the local network until someone allows them.
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {chromium} from 'playwright-core';

const run = promisify(execFile), URL = 'http://espbuddy.local/';
const browser = await chromium.launch({channel: 'chrome'});
let failures = 0, reachable = true;
const check = (ok, text) => { if (!ok) failures++; console.log(ok ? 'ok  ' : 'FAIL', text); };
const sleep = ms => new Promise(done => setTimeout(done, ms));
const curl = async (url, body) => {
  const {stdout} = await run('curl', ['-sS', '-m', '10', '--compressed', '-w', '\n%{http_code} %{content_type}', url, ...(body ? ['--json', body] : [])], {maxBuffer: 1e7});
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
    if (request.method() === 'POST') page.sent.push({at: Date.now(), ...request.postDataJSON()});
    await curl(request.url(), request.postData()).then(reply => route.fulfill(reply), e => { console.log(e.message); return route.abort(); }).catch(() => {});
  });
  await page.goto(URL);
  await page.waitForSelector('main:not([hidden])');
  return page;
}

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
check(await page.getAttribute('#live', 'aria-pressed') === 'false' && /Doorbell/.test(await status()), 'turns off when another caller takes over: ' + await status());
check((await state()).character === 'cyclops', 'leaves the other caller on the display');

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
await browser.close();
await express({character: 'classic_bot', state: 'happy'});
console.log(failures, 'failures');
process.exit(failures ? 1 : 0);
