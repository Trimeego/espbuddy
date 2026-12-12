// Uses the app in a browser against a running device. Usage: [APP_TESTS=games,places] [APP_LOCAL=1] node test/app.mjs [chromium|firefox|webkit]
// Requests go through curl, because macOS keeps other programs off the local network until someone allows them.
// APP_LOCAL=1 serves the app from build/ (python3 tools/build_web.py) instead of the device's own, to test it before flashing.
// The place search is answered here, from a saved Open-Meteo reply, so the test needs no internet.
// Leaves the device as it was: settings, the face showing, and only characters whose id starts with app_test.
import {execFile} from 'node:child_process';
import {mkdirSync, readFileSync} from 'node:fs';
import {promisify} from 'node:util';
import * as playwright from 'playwright-core';

const run = promisify(execFile), HOST = 'http://espbuddy.local/', URL = HOST + (process.env.APP_PATH ?? '');
const kind = process.argv[2] ?? 'chromium', browser = await playwright[kind].launch(kind === 'chromium' ? {channel: 'chrome'} : {});
let failures = 0;
const check = (ok, text) => { if (!ok) failures++; console.log(ok ? 'ok  ' : 'FAIL', text); };
const sleep = ms => new Promise(done => setTimeout(done, ms));
const curl = async (url, body, method = body ? 'POST' : 'GET', headers = {}) => {
  const extra = ['if-match', 'if-none-match', 'authorization'].flatMap(h => headers[h] ? ['-H', `${h}: ${headers[h]}`] : []);
  const {stdout} = await run('curl', ['-sS', '-m', '10', '--compressed', '-w', '\n%{http_code} %{content_type}', '-X', method, ...extra, url, ...(body ? ['--json', body] : [])], {maxBuffer: 1e7});
  const end = stdout.lastIndexOf('\n'), [, status, contentType] = stdout.slice(end + 1).match(/(\d+) ?(.*)/);
  return {status: +status, contentType, body: stdout.slice(0, end)};
};
const get = async path => JSON.parse((await curl(HOST + 'api/' + path)).body);
const express = message => curl(HOST + 'api/express', JSON.stringify(message));
const searched = [];  // the names the app asked the place search for
const PLACES = {results: [
  {name: 'Paris', latitude: 48.85341, longitude: 2.3488, timezone: 'Europe/Paris', country_code: 'FR', admin1: 'Île-de-France', postcodes: ['75001']},
  {name: 'Paris', latitude: 33.66094, longitude: -95.55551, timezone: 'America/Chicago', country_code: 'US', admin1: 'Texas'},
  // Chrome knows this zone only as Asia/Calcutta; the device knows both.
  {name: 'Kolkata', latitude: 22.56263, longitude: 88.36304, timezone: 'Asia/Kolkata', country_code: 'IN', admin1: 'West Bengal'},
  // A zone the device does not know: the place is saved without it.
  {name: 'Nowhere', latitude: 10, longitude: 10, timezone: 'Mars/Olympus', country_code: 'XX', admin1: 'Test'}]};

const BUILT = {'/': ['build/app.html', 'text/html'], '/ideas.json': ['build/ideas.json', 'application/json']};
// `fake` answers some requests itself, by path, as a board with other features would.
async function open(viewport, fake = {}, hash = '') {
  const context = await browser.newContext({viewport, deviceScaleFactor: 1, hasTouch: viewport.width < 600});
  const page = await context.newPage();
  page.sent = [];
  page.polls = 0;
  page.on('pageerror', e => check(false, 'page error: ' + e.message));
  // 401, 412 and 422 come from the test's own wrong password, stale save and unknown time zone.
  page.on('console', m => { if (m.type() === 'error' && !/401|412|422|Precondition|Unauthorized|Unprocessable/.test(m.text())) check(false, 'console: ' + m.text()); });
  await page.route('**', async route => {
    const request = route.request(), url = request.url();
    if (url.startsWith('https://geocoding-api.open-meteo.com/')) { searched.push(new globalThis.URL(url).searchParams.get('name')); return route.fulfill({json: PLACES}); }
    if (!url.startsWith(HOST)) { check(false, 'outside request: ' + url); return route.abort(); }
    if (url.endsWith('/api/state')) page.polls++;
    if (request.method() !== 'GET') page.sent.push({path: new globalThis.URL(url).pathname, method: request.method(), body: request.postDataJSON?.() ?? null});
    await curl(url, request.postData(), request.method(), request.headers()).then(reply => route.fulfill(reply), () => route.abort()).catch(() => {});
  });
  // Routes added later are asked first.
  for (const [path, json] of Object.entries(fake)) await page.route(HOST + path.slice(1), route => {
    if (route.request().method() !== 'GET') page.sent.push({path, method: route.request().method(), body: route.request().postDataJSON()});
    return route.fulfill({json});
  });
  if (process.env.APP_LOCAL) for (const [path, [file, contentType]] of Object.entries(BUILT))
    await page.route(HOST + path.slice(1), route => route.fulfill({contentType, body: readFileSync(new globalThis.URL('../' + file, import.meta.url))}));
  await page.goto(URL + hash);
  await page.waitForFunction(() => window.appReady, null, {timeout: 20000});
  return page;
}
const go = async (page, hash) => { await page.evaluate(h => { location.hash = h; }, hash); await sleep(400); };
const last = (page, path) => [...page.sent].reverse().find(s => s.path.endsWith(path));
const text = (page, selector) => page.textContent(selector);

async function places(page, width) {
  for (const hash of ['#/home', '#/characters', '#/characters/buddy_duck', '#/characters/buddy_duck/edit', '#/play', '#/play/demo', '#/play/focus', '#/ideas',
    '#/settings', '#/settings/buddy', '#/settings/screen', '#/settings/weather', '#/settings/sky', '#/settings/games', '#/settings/safety', '#/settings/developers', '#/settings/about', '#/settings/maker']) {
    await go(page, hash);
    const bad = await page.evaluate(() => ({wide: document.documentElement.scrollWidth > innerWidth + 1,
      small: [...document.querySelectorAll('button,a,input,select,summary')].filter(e => { const r = e.getBoundingClientRect(); return r.width && r.height && r.height < 44 && !e.closest('p,small,.pill,.ends,label.switch') && e.type !== 'range' && !e.matches('.skip'); }).map(e => e.outerHTML.slice(0, 50))}));
    check(!bad.wide && !bad.small.length, `${hash} at ${width} px fits, with big enough targets ${bad.small.join(' ')}`);
    mkdirSync('build/app', {recursive: true});
    await page.screenshot({path: `build/app/${hash.slice(2).replaceAll('/', '-')}-${width}.png`});
  }
}

async function home(page) {
  await express({state: 'thinking', caption: 'Running the tests', caller: 'Test Agent'});
  await go(page, '#/home'); await sleep(2500);
  check((await text(page, '#status h1')).includes('Test Agent is using the display'), 'names the program using the display: ' + await text(page, '#status h1'));
  check(await page.isVisible('#busy'), 'warns before taking the display');
  await page.click('[data-do=feel][data-v=happy]'); await sleep(800);
  const feel = last(page, '/api/express').body;
  check(feel.state === 'happy' && feel.caller === 'ESP Buddy app' && feel.duration_ms === 60000, 'a feeling lasts a minute, as the app: ' + JSON.stringify(feel));
  check((await text(page, '#status h1')).includes('feels happy'), 'says the feeling is showing: ' + await text(page, '#status h1'));
  await page.click('details.req summary');
  check((await text(page, '#homereq pre')).includes('"state":"happy"'), 'shows the request');
  await page.click('[data-do=trick][data-v=wink]'); await sleep(500);
  check(JSON.stringify(last(page, '/api/express').body) === '{"gesture":"wink"}', 'a trick changes nothing else');
  await page.fill('[name=caption]', 'Hi there'); await page.click('[data-form=say] button'); await sleep(600);
  check((await get('state')).caption === 'Hi there', 'words go under the face');
  await page.click('[data-do=wear][data-v=alley_cat]'); await sleep(800);
  check((await get('state')).character === 'alley_cat', 'changes the character');
  await page.click('#status [data-do=rest]'); await sleep(2500);
  check(/resting|watching/.test(await text(page, '#status h1')), 'rests: ' + await text(page, '#status h1'));
  // A timed face that ended leaves `caller` behind; the display is free again.
  await express({state: 'sad', caller: 'Test Agent', duration_ms: 1000}); await sleep(3500);
  check(/resting|watching/.test(await text(page, '#status h1')), 'free again when a timed face ends: ' + await text(page, '#status h1'));
  // Polling stops while the page is hidden.
  await page.evaluate(() => { Object.defineProperty(document, 'hidden', {configurable: true, get: () => true}); document.dispatchEvent(new Event('visibilitychange')); });
  const before = page.polls; await sleep(5000);
  check(page.polls === before, `no polling while hidden (${page.polls - before} requests)`);
  await page.evaluate(() => { delete document.hidden; document.dispatchEvent(new Event('visibilitychange')); });
}

async function settings(page) {
  await go(page, '#/settings/screen');
  await page.selectOption('[data-set=idle_minutes]', '30'); await sleep(800);
  check((await get('settings')).idle_minutes === 30, 'changes when it falls asleep');
  await page.check('[data-set=repeats_wake]'); await sleep(800);
  check((await get('settings')).repeats_wake === true, 'repeated messages wake it');
  await page.uncheck('[data-set=repeats_wake]'); await sleep(800);
  check((await get('settings')).repeats_wake === false, 'repeated messages change nothing again');
  await page.selectOption('[data-set=orientation]', '90'); await sleep(800);
  check((await get('settings')).orientation === 90, 'turns the display');
  await go(page, '#/settings/life');
  await page.check('[data-set=buddy_mode]'); await sleep(800);
  await page.fill('[data-set=bedtime]', '22:15'); await page.dispatchEvent('[data-set=bedtime]', 'change'); await sleep(800);
  let b = await get('settings');
  check(b.buddy_mode && b.bedtime === 22 * 60 + 15, 'turns on buddy mode and sets bedtime: ' + b.bedtime);
  const st = await get('state');
  check('buddy' in st && (st.buddy !== null) === !!b.time_zone, 'the device reports its part of the day: ' + st.buddy);
  await page.uncheck('[data-set=buddy_mode]'); await sleep(800);
  check(!(await get('settings')).buddy_mode && (await get('state')).buddy === null, 'turns it off again');
  await go(page, '#/settings/buddy');
  await page.click('.scroll [data-do=startup][data-v=cyclops]'); await sleep(800);
  check((await get('settings')).default_character === 'cyclops', 'changes the startup character');
  await go(page, '#/settings/weather');
  await page.fill('[name=place]', 'paris'); await page.click('[data-form=place] button'); await sleep(500);
  check((await page.$$('[data-do=place]')).length === 4, 'lists the places found');
  searched.length = 0;
  await page.fill('[name=place]', 'Saint Paris'); await page.click('[data-form=place] button'); await sleep(500);
  check(searched.includes('Saint Paris') && searched.includes('St. Paris'), 'searches the St. spelling too: ' + searched.join(' / '));
  check((await page.$$('[data-do=place]')).length === 4, 'lists each place once');
  await page.fill('[name=place]', '75001'); await page.click('[data-form=place] button'); await sleep(500);
  check(/France/.test(await page.textContent('[data-do=place][data-v="0"]')) || /FR/.test(await page.textContent('[data-do=place][data-v="0"]')), 'lists the place with the zip code typed first');
  await page.fill('[name=place]', 'Saint Paris'); await page.click('[data-form=place] button'); await sleep(500);
  check(/Texas/.test(await page.textContent('[data-do=place][data-v="0"]')), 'lists places in the browser\'s country first');
  await page.click('[data-do=place][data-v="0"]'); await sleep(1000);
  const s = await get('settings');
  check(s.weather_place === 'Paris, Texas, US' && s.weather_lat === 33.6609 && s.weather === true, 'saves the place: ' + s.weather_place);
  if ('time_zone' in s) {
    check(s.time_zone === 'America/Chicago', 'saves the place\'s time zone: ' + s.time_zone);
    const pick = async i => { await page.fill('[name=place]', 'paris'); await page.click('[data-form=place] button'); await sleep(500); await page.click(`[data-do=place][data-v="${i}"]`); await sleep(1000); return get('settings'); };
    let t = await pick(2);
    check(t.weather_place.startsWith('Kolkata') && t.time_zone === 'Asia/Kolkata', 'saves a zone the browser knows by another name: ' + t.time_zone);
    t = await pick(3);
    check(t.weather_place.startsWith('Nowhere') && t.time_zone === 'Asia/Kolkata', 'saves a place whose zone the device does not know: ' + t.weather_place + ' ' + t.time_zone);
    check(/new to the device/.test(await page.textContent('#toast')), 'says the zone was not saved');
    t = await pick(0);
    check(t.weather_place === 'Paris, Texas, US' && t.time_zone === 'America/Chicago', 'back to Paris, Texas');
    await page.selectOption('[data-set=time_zone]', 'America/Denver'); await sleep(800);
    check((await get('settings')).time_zone === 'America/Denver', 'changes the time zone by hand');
  } else check(false, 'the device has a time_zone setting');
  await page.selectOption('[data-set=weather_units]', 'c'); await sleep(800);
  check((await get('settings')).weather_units === 'c' && await page.inputValue('[data-set=weather_hot]') === '29.4', 'switches units, and shows converted limits');
  await page.click('[data-do=tryweather][data-v=snow]'); await sleep(800);
  check((await get('weather')).conditions?.[0] === 'snow', 'tries the snow');
  await page.click('[data-do=tryweather][data-v=live]'); await sleep(500);
  await go(page, '#/settings/safety');
  await page.click('[data-form=reset] button'); await sleep(300);
  check((await text(page, '#toast')).includes('Type'), 'asks for the name before erasing');
  const wrong = await page.evaluate(async () => (await fetch('/api/password', {method: 'PUT', headers: {Authorization: 'Bearer ' + btoa('not it')}, body: '{}'})).status);
  check(wrong === 401 || wrong === 403 || wrong === 422, 'protected requests need the password: ' + wrong);
  // Updates, on the main Settings page: the switch saves; Check now asks the device (Install isn't pressed: it would
  // restart it).
  await go(page, '#/settings');
  check(await page.isVisible('#updates .pill'), 'shows the running version');
  await page.uncheck('[data-set=auto_update]'); await sleep(800);
  check((await get('settings')).auto_update === false && (await get('update')).automatic === false, 'turns automatic updates off');
  await page.check('[data-set=auto_update]'); await sleep(800);
  check((await get('settings')).auto_update === true, 'and on again');
  await page.click('[data-do=updcheck]'); await sleep(9000);
  check(/Up to date|is ready|no release|Checked/i.test(await page.textContent('#updates')), 'checks for updates: ' + (await page.textContent('#updates p:nth-of-type(1)')));
  // The maker page is hidden behind 7 taps on the version. Its buttons are not pressed: each would cut the device off.
  await go(page, '#/settings/about');
  for (let i = 0; i < 7; i++) await page.click('[data-do=maker]');
  await sleep(400);
  check(await page.evaluate(() => location.hash) === '#/settings/maker', 'seven taps on the version open the maker page');
  check(await page.isVisible('[data-do=firstrun][data-v=ship]') && await page.isVisible('[data-do=wipe]'), 'offers the first run, shipping and a full reset');
  check(await page.isVisible('#manifest'), 'offers a test release address');
  for (const path of ['first-run', 'doze']) {
    const status = await page.evaluate(async p => (await fetch('/api/' + p, {method: 'POST', headers: {Authorization: 'Bearer ' + btoa('not it')}})).status, path);
    check(status === 401 || status === 403, `${path} needs the password: ${status}`);
  }
}

const MINE = 'app_test';
const mine = async () => (await get('characters')).characters.map(c => c.id).filter(id => id.startsWith(MINE));
const removeMine = async () => { for (const id of await mine()) await curl(`${HOST}api/characters/${id}`, null, 'DELETE'); };
async function characters(page) {
  await go(page, '#/characters/alley_cat');
  await page.click('text=Make my own from this'); await sleep(400);
  await page.click('[data-do=part][data-p=eye][data-v=ring]');
  await page.click('[data-do=tab][data-v=colors]'); await page.click('[data-do=theme][data-v=Mint]');
  await page.click('[data-do=tab][data-v=sky]'); await page.check('[data-do=sky]');
  await page.fill('[data-draft=name]', 'App Test Owl');
  await page.click('[data-do=save]'); await sleep(1200);
  check(page.url().endsWith('#/characters/app_test_owl'), 'saves a copy and opens it: ' + page.url());
  const saved = await get('characters/app_test_owl');
  check(saved.parts?.eye === 'ring' && saved.parts.sun === 'rays' && saved.palette.bg === '#d9f2b4', 'saves what was chosen');
  // Someone else changes it; saving the stale copy is refused.
  await page.click('text=Edit'); await sleep(300);
  await curl(HOST + 'api/characters/app_test_owl', JSON.stringify({name: 'Changed Elsewhere'}), 'PUT');
  await page.fill('[data-draft=name]', 'App Test Owl 2'); await page.click('[data-do=save]'); await sleep(1200);
  check((await text(page, '#toast')).includes('Someone else changed'), 'does not overwrite someone else\'s change');
  check((await get('characters/app_test_owl')).name === 'Changed Elsewhere', 'keeps their version');
  await go(page, '#/characters/app_test_owl');
  await page.click('[data-do=askdelete]'); await sleep(300);
  check(await page.isVisible('#sheet [data-do=delete]'), 'asks before deleting');
  await page.click('#sheet [data-do=delete]'); await sleep(1000);
  check(!(await mine()).length && page.url().endsWith('#/characters'), 'deletes it');
  const lab = await curl(HOST + 'lab');
  check(lab.status === 200 && lab.body.includes('Character Lab'), 'the Character Lab is at /lab');
}

// Follow on the display: off at first, then what the designer looks at, tries and changes shows on the display,
// until a program takes over. The setting is kept in the browser and shared with the Lab.
async function follow(page) {
  await express({character: 'alley_cat', state: 'neutral', caller: 'App Test Agent'}); await sleep(300);
  await go(page, '#/characters/cyclops'); await sleep(800);
  check(!(await page.isChecked('[data-do=follow]')), 'follow is off at first');
  check((await get('state')).character === 'alley_cat', 'looking at a character leaves the display alone');
  await page.check('[data-do=follow]'); await sleep(900);
  let s = await get('state');
  check(s.character === 'cyclops' && s.caller === 'ESP Buddy app', 'follow shows the character on the display: ' + s.character);
  await page.click('[data-do=try][data-v=happy]'); await sleep(900);
  check((await get('state')).requested_state === 'happy', 'follow shows the feeling tried');
  await go(page, '#/characters/kawaii_pet'); await sleep(900);
  check((await get('state')).character === 'kawaii_pet', 'follow moves with the page');
  await page.reload(); await page.waitForFunction(() => window.appReady); await sleep(600);
  check(await page.isChecked('[data-do=follow]'), 'follow is remembered');
  await go(page, '#/characters/kawaii_pet/edit'); await sleep(400);
  await page.click('[data-do=try][data-v=surprised]'); await sleep(900);
  s = await get('state');
  check(s.character === 'kawaii_pet' && s.requested_state === 'surprised', 'follow shows the feeling tried while editing');
  await page.click('[data-do=tab][data-v=sky]'); await page.check('[data-do=sky]'); await sleep(300);
  await page.click('[data-do=trysky][data-v=rain]'); await sleep(900);
  const w = await get('weather');
  check(w.manual_ms > 0 && w.conditions.includes('rain'), 'follow tries the sky on the display: ' + w.conditions);
  await curl(HOST + 'api/weather', null, 'DELETE');
  await express({state: 'curious', caller: 'App Test Agent'}); await sleep(7000);
  s = await get('state');
  check(await page.isChecked('[data-do=follow]') && s.caller === 'ESP Buddy app' && s.waiting === 'App Test Agent', 'a program waits while follow holds the display');
  await page.uncheck('[data-do=follow]'); await sleep(900);
  s = await get('state');
  check(s.caller === 'App Test Agent' && s.requested_state === 'curious' && s.held_by === null, 'turning follow off shows what waited');
  check((await page.evaluate(() => localStorage['espbuddy-follow'])) === '0', 'and the Lab sees it off');
  await go(page, '#/characters/cyclops'); await sleep(900);
  check((await get('state')).caller === 'App Test Agent', 'with follow off, the program keeps the display');
  check(await page.isVisible('a[href="/lab#cyclops"]'), 'every character opens in the Character Lab');
  await go(page, '#/'); await sleep(600);
  await page.click('[data-do=sleepnow]'); await sleep(1500);
  check((await get('state')).eyes_closed && await page.isVisible('[data-do=wake]'), 'Put to sleep closes its eyes');
  await page.click('[data-do=wake]'); await sleep(1500);
  check(!(await get('state')).eyes_closed && await page.isVisible('[data-do=sleepnow]'), 'Wake up opens them');
}

async function play(page) {
  await go(page, '#/play/demo');
  await page.click('[data-do=reel][data-v="Rapid fire"]'); await sleep(1000);
  check((await get('state')).demo === true, 'plays a ready-made reel');
  await page.click('[data-do=stopshow] >> nth=0'); await sleep(800);
  check((await get('state')).demo === false, 'stops it');
  await go(page, '#/play/focus');
  await page.click('[data-do=minutes][data-v="10"]'); await page.click('[data-do=focus]'); await sleep(800);
  const f = last(page, '/api/focus').body, s = await get('state');
  check(f.minutes === 10 && s.state === 'focused' && s.focus?.phase === 'focusing' && s.focus.seconds === 600, 'starts a 10-minute focus timer');
  check((await text(page, '#toast')).startsWith('Focus for 10 minutes'), `says so, not the reply: ${await text(page, '#toast')}`);
  const refused = await express({state: 'sad', caller: 'App Test Agent'});
  check(refused.status === 423 && JSON.parse(refused.body).error.code === 'focus' && (await get('state')).state === 'focused', `programs can't change the face meanwhile`);
  await page.click('[data-do=rest]'); await sleep(500);
  check((await get('state')).focus === null, 'Stop ends it');
  // The pretend shelf: weather now, and the sky's rehearsals, moved here from Settings.
  await go(page, '#/play');
  await page.click('[data-do=ideaweather][data-v=rain]'); await sleep(1000);
  // The character the app put on, or the one showing: another program on the Wi-Fi may change it meanwhile.
  check((await get('weather')).conditions?.[0] === 'rain' && /weather/.test(last(page, '/api/express')?.body.character ?? (await get('state')).character), 'pretends rain, on a character with a sky');
  await page.click('details.req summary');
  check((await text(page, '#playreq pre')).includes('/api/weather'), 'shows the request');
  if ('sky' in (await get('settings'))) {
    await page.click('#view [data-do=rehearse][data-v=meteors]'); await sleep(800);
    check(last(page, '/api/sky/rehearse').body?.what === 'meteors' && (await get('state')).happening?.id === 'sky:rehearsal:event', 'pretends a meteor shower');
    await page.click('#view [data-do=stoprehearsal]'); await sleep(800);
    check(!(await get('state')).happening?.showing, 'Stop ends it');
  }
  await curl(HOST + 'api/weather', null, 'DELETE');
}

// The Ideas page: its tab and the welcome card's way in, every audience, cards only for what the board has, a try of
// each kind (requests in turn, the app's own buttons, the dice and charades) and how to make one real.
async function ideas(page) {
  const info = await get('info');
  await go(page, '#/home');
  check(await page.isVisible('.tabs a[href="#/ideas"]'), 'Ideas is a tab');
  check(!(await page.$('.checks a[href="#/ideas"]')) === (await page.evaluate(() => localStorage.welcome === 'hidden')), 'the welcome card leads to Ideas');
  await go(page, '#/ideas'); await sleep(800);
  const groups = await page.$$eval('#view h2', hs => hs.map(h => h.textContent));
  check(['You, at work', 'Your kids', 'Your friends', 'Around the house'].every(g => groups.includes(g)), 'groups ideas by audience: ' + groups.join(', '));
  check(!!(await page.$('[data-do=idea][data-v=sounds]')) === !!info.features.sound, `sounds only on a board with a speaker (sound: ${info.features.sound})`);
  await page.click('[data-do=idea][data-v=doorbell]'); await sleep(800);
  const ring = last(page, '/api/express').body, s = await get('state');
  check(ring.caption === "Someone's at the door" && ring.caller === 'ESP Buddy app' && ring.duration_ms > 0 && s.caption === ring.caption, 'tries the doorbell on the display');
  await page.click('details.req summary >> nth=3');
  check((await text(page, '#ideasreq3 pre')).includes("Someone'\\''s at the door"), 'shows the request');
  await page.click('[data-do=idea][data-v=joke]'); await sleep(5000);
  // The sent requests, not the device's state: another program on the Wi-Fi may send a face meanwhile.
  const sent = page.sent.slice(-2).map(s => s.body.caption);
  check(sent.join(' / ') === 'What do ducks watch on TV? / Duck-umentaries!', 'a try with a pause sends both steps: ' + sent.join(' / '));
  await page.click('[data-do=idea][data-v=charades]'); await sleep(1200);
  const guess = last(page, '/api/express').body;
  check(guess.duration_ms === 30000 && await page.isVisible('text=Show the answer'), 'charades makes a face and keeps the answer folded away: ' + guess.state);
  await page.click('[data-do=idea][data-v=dice]'); await sleep(800);
  const roll = last(page, '/api/express').body.caption;
  check(/^d20: \d+$/.test(roll ?? ''), 'rolls a die: ' + roll);
  await page.click('[data-do=idea][data-v=party]'); await sleep(1000);
  check((await get('state')).demo === true, 'plays the party reel');
  await page.click('[data-do=idea][data-v=party] >> nth=1'); await sleep(800);
  check((await get('state')).demo === false, 'and stops it');
  await page.click('.idea:has([data-v=agent]) details summary');
  check((await text(page, '#c-agent')).includes(`claude mcp add --transport http --scope user buddy http://${info.name}.local/mcp`), 'shows how to connect an agent, at its own address');
  await page.click('[data-do=idea][data-v=design]'); await sleep(500);
  check(await page.evaluate(() => location.hash) === '#/characters/new', 'goes to make a character');
  await go(page, '#/ideas'); await sleep(300);
  if ((await get('settings')).buddy_mode === false) {
    await page.click('[data-do=idea][data-v=pet]'); await sleep(1000);
    check((await get('settings')).buddy_mode === true && /Buddy mode is on/.test(await text(page, '#toast')), 'petting turns buddy mode on, and says it stays on');
  }
  await page.click('[data-do=idea][data-v=focus]'); await sleep(800);
  check((await get('state')).focus?.seconds === 60, 'tries a minute of focus');
  await curl(HOST + 'api/focus', null, 'DELETE'); await sleep(500);
  // Opened straight at #/ideas, as the card's QR code does.
  const cold = await open({width: 390, height: 844}, {}, '#/ideas'); await sleep(1000);
  check((await cold.$$('[data-do=idea]')).length > 10, 'opens straight at the Ideas page');
  await cold.context().close();
  // On a board with a speaker, the sounds card shows, and plays.
  const loud = await open({width: 390, height: 844}, {'/api/info': {...info, features: {...info.features, sound: true}}, '/api/sound': {}});
  await go(loud, '#/ideas'); await sleep(800);
  await loud.click('[data-do=idea][data-v=sounds]');  await sleep(300);
  check(JSON.stringify(last(loud, '/api/sound')?.body) === '{"sound":"purr"}', 'a board with a speaker purrs');
  await loud.context().close();
}

// The sky: turned on over the place the settings test chose, which way the screen faces, which passes, and a rehearsal
// that the status on Home names. Waits for the rehearsal to end, because it shows over programs' faces.
async function sky(page) {
  if (!('sky' in (await get('settings')))) return check(false, 'the device has a sky setting');
  await go(page, '#/settings');
  check(/Off/.test(await page.textContent('a[href="#/settings/sky"]')), 'the settings list the sky, off');
  await go(page, '#/settings/sky');
  await page.check('[data-set=sky]'); await sleep(1500);
  check((await get('settings')).sky === true && await page.isVisible('#tonight'), 'turns the sky on, and shows what is coming');
  check(/Paris, Texas/.test(await page.textContent('main')), 'names the place it watches over');
  await page.click('[data-do=facing][data-v=NW]'); await sleep(900);
  check((await get('settings')).sky_facing === 'NW' && await page.getAttribute('[data-do=facing][data-v=NW]', 'aria-pressed') === 'true', 'says which way the screen faces');
  await page.selectOption('[data-set=sky_min_height]', '40'); await sleep(900);
  check((await get('settings')).sky_min_height === 40, 'chooses which passes');
  await page.check('[data-set=sky_wake]'); await sleep(900);
  check((await get('settings')).sky_wake === true, 'wakes for passes');
  await go(page, '#/settings/sky'); await sleep(1500);
  check(/Meteor showers and eclipses/.test(await page.textContent('#tonight')) && /meteor shower/.test(await page.textContent('#tonight')), 'lists the coming meteor showers and eclipses');
  await page.click('[data-do=rehearse]:not([data-v])'); await sleep(800);
  const sent = last(page, '/api/sky/rehearse').body;
  check(sent?.facing === 'NW' && (await get('state')).happening?.id === 'sky:rehearsal', 'rehearses facing the way chosen: ' + JSON.stringify(sent));
  await go(page, '#/home'); await sleep(12000);
  check((await text(page, '#status h1')) === 'The space station is passing over' && (await text(page, '#status .pill')) === 'Sky', 'Home says the station is passing: ' + await text(page, '#status h1'));
  for (let i = 0; i < 50 && (await get('state')).happening; i++) await sleep(2000);
  check(!(await get('state')).happening, 'the rehearsal ends');
  await go(page, '#/settings/sky');
  await page.click('[data-do=rehearse][data-v=moon]'); await sleep(800);
  check(last(page, '/api/sky/rehearse').body?.what === 'moon' && (await get('state')).happening?.id === 'sky:rehearsal:event', 'rehearses an eclipse of the moon');
  await go(page, '#/home'); await sleep(12000);
  check(/^Total eclipse of the moon: /.test(await text(page, '#status h1')) && (await text(page, '#status .pill')) === 'Sky', 'Home names the eclipse: ' + await text(page, '#status h1'));
  for (let i = 0; i < 50 && (await get('state')).happening; i++) await sleep(2000);
}

// Game day: a league's teams come from ESPN through the device; following one, the TV's delay, spoiler-free and
// waking; removing it. The rehearsal isn't played: it lingers ten minutes over programs' faces.
async function games(page) {
  if (!('games_teams' in (await get('settings')))) return check(false, 'the device has game day settings');
  const had = (await get('settings')).games_teams;
  await go(page, '#/settings');
  check(await page.isVisible('a[href="#/settings/games"]'), 'the settings list game day');
  await go(page, '#/settings/games'); await sleep(800);
  if (had.length === 3) { await page.click('[data-do=dropteam][data-v="0"]'); await sleep(3500); }
  await page.selectOption('#league', 'hockey/nhl');
  await page.waitForSelector('#team', {timeout: 20000}).catch(() => {});
  const names = await page.$$eval('#team option', os => os.map(o => o.textContent));
  check(names.length >= 30 && names.includes('New York Islanders'), `lists the NHL's teams from ESPN (${names.length})`);
  if (!names.includes('New York Islanders') || (await get('settings')).games_teams.some(t => t.team === '12' && t.league === 'hockey/nhl')) return;
  await page.selectOption('#team', '12'); await page.click('[data-do=addteam]'); await sleep(4000);
  const teams = (await get('settings')).games_teams, i = teams.findIndex(t => t.league === 'hockey/nhl' && t.team === '12');
  check(i >= 0 && last(page, '/api/settings').body?.games_teams?.length === teams.length, 'follows the Islanders');
  check(/Islanders/.test(await text(page, 'main')) && /(vs|at) |No game coming up/.test(await text(page, 'main')), 'shows the team and its next game: ' + (await text(page, '.passes')).trim().slice(0, 80));
  await page.selectOption('[data-set=games_delay]', '45'); await sleep(900);
  check((await get('settings')).games_delay === 45, 'sets the TV delay');
  await page.check('[data-set=games_spoilers]'); await sleep(900);
  check((await get('settings')).games_spoilers === true, 'turns spoiler-free on');
  await page.uncheck('[data-set=games_wake]'); await sleep(900);
  check((await get('settings')).games_wake === false, 'stops waking for games');
  check(await page.isVisible('[data-do=rehearsegame][data-v=away]'), 'offers a rehearsal from either side');
  await go(page, '#/home'); await sleep(2500);
  check(/Game day/.test(await text(page, 'main')) && /Islanders/.test(await text(page, 'main')), 'Home has a game day card');
  await go(page, '#/settings/games'); await sleep(500);
  await page.click(`[data-do=dropteam][data-v="${i}"]`); await sleep(3500);
  check(!(await get('settings')).games_teams.some(t => t.team === '12' && t.league === 'hockey/nhl'), 'removes the team');
}

await removeMine();
const before = await get('settings'), shown = await get('state');
const restore = {...before};
try {
  // APP_TESTS=games,places runs only those, as when a program keeps sending faces and the others can't hold the display.
  const only = process.env.APP_TESTS?.split(','), want = name => !only || only.includes(name);
  const page = await open({width: 390, height: 844});
  for (const [name, test] of Object.entries({home, settings, characters, follow, play, ideas, sky, games})) if (want(name)) await test(page);
  if (want('places')) {
    await places(page, 390);
    await places(await open({width: 1280, height: 860}), 1280);
  }
  if ('source' in shown) {
    await express({state: 'happy', caller: 'Test Agent'});
    check((await get('state')).source === 'message', 'state says a message is showing');
  }
} catch (e) {
  check(false, e.stack);
} finally {
  await browser.close();
  await curl(HOST + 'api/demo', null, 'DELETE');
  await curl(HOST + 'api/weather', null, 'DELETE');
  await express({character: shown.character, state: shown.state, intensity: shown.intensity, caption: shown.caption, caller: shown.caller});
  // Units first, so the limits that follow are read in the old units.
  await curl(HOST + 'api/settings', JSON.stringify({weather_units: restore.weather_units}), 'PATCH');
  await curl(HOST + 'api/settings', JSON.stringify(restore), 'PATCH');
  await removeMine();
}
const after = await get('settings');
check(JSON.stringify(after) === JSON.stringify(before), 'leaves the settings as they were');
console.log(failures, 'failures');
process.exit(failures ? 1 : 0);
