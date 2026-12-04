// Opens a page from another website in Chrome, which tries to change a running device. Usage: node test/other_sites.mjs
// It only aims at a character of its own, api_test_owl, and at the face showing, which it puts back.
// Chrome reaches the device through nc, because macOS keeps other programs off the local network until someone allows them.
import http from 'node:http';
import net from 'node:net';
import {execFileSync, spawn} from 'node:child_process';
import {chromium} from 'playwright-core';

const curl = (path, ...more) => JSON.parse(execFileSync('curl', ['-s', '-m', '10', ...more, 'http://espbuddy.local/api/' + path]).toString() || 'null');
const listen = server => new Promise(done => server.listen(0, '127.0.0.1', () => done(server.address().port)));
const device = await listen(net.createServer(c => {
  const n = spawn('nc', ['espbuddy.local', '80']);
  c.pipe(n.stdin); n.stdout.pipe(c);
  for (const s of [c, n, n.stdin, n.stdout]) s.on('error', () => {});
  c.on('close', () => n.kill());
}));
const site = await listen(http.createServer((q, r) => r.setHeader('Content-Type', 'text/html').end('<h1>Another website</h1>')));
// rebound.test is another website whose name suddenly points to the device.
const rules = `MAP espbuddy.local:80 127.0.0.1:${device},MAP rebound.test:80 127.0.0.1:${device},MAP other.test:80 127.0.0.1:${site}`;
// Chrome's own protection is off, so that the device has to refuse.
const browser = await chromium.launch({channel: 'chrome', args: ['--host-resolver-rules=' + rules, '--disable-features=LocalNetworkAccessChecks,BlockInsecurePrivateNetworkRequests,PrivateNetworkAccessSendPreflights']});
const shown = curl('state');
curl('characters/api_test_owl', '-X', 'PUT', '--json', '{"name":"Owl"}');
const characters = JSON.stringify(curl('characters')), before = curl('state');
let failures = 0;
const check = (ok, text) => { failures += !ok; console.log(ok ? 'ok  ' : 'FAIL', text); };
const unchanged = async text => {
  await new Promise(done => setTimeout(done, 1500));
  const s = curl('state');
  check(!['character', 'state', 'caption', 'caller', 'demo'].some(k => s[k] !== before[k]) && s.last_message_ms >= before.last_message_ms && JSON.stringify(curl('characters')) === characters, text);
};
try {
  const page = await browser.newPage();
  await page.goto('http://other.test/');
  console.log((await page.evaluate(async () => {
    const D = 'http://espbuddy.local/api/', bad = '{"state":"angry","caption":"hacked"}', out = [];
    const go = async (name, work) => { try { const r = await work(); out.push(`${name}: ${r?.type ?? r}`); } catch (e) { out.push(`${name}: blocked`); } };
    await go('plain post', () => fetch(D + 'express', {method: 'POST', mode: 'no-cors', body: bad}));
    await go('json post', () => fetch(D + 'express', {method: 'POST', headers: {'Content-Type': 'application/json'}, body: bad}));
    await go('demo', () => fetch(D + 'demo', {method: 'POST', mode: 'no-cors'}));
    await go('networks', () => fetch(D + 'wifi/networks', {method: 'POST', mode: 'no-cors'}));
    await go('delete', () => fetch(D + 'characters/api_test_owl', {method: 'DELETE'}));
    await go('save', () => fetch(D + 'characters/api_test_owl', {method: 'PUT', body: '{"name":"x"}'}));
    await go('beacon', () => navigator.sendBeacon(D + 'express', bad));
    await go('read', async () => (await fetch(D + 'state')).text());
    return out;
  })).join(', '));
  await unchanged('requests from another website change nothing');

  await page.evaluate(() => new Promise(done => {
    const frame = document.createElement('iframe');
    frame.sandbox = 'allow-scripts';  // sends "Origin: null"
    frame.srcdoc = `<script>fetch('http://espbuddy.local/api/express',{method:'POST',mode:'no-cors',body:'{"state":"angry"}'})<\/script>`;
    document.body.append(frame);
    setTimeout(done, 1000);
  }));
  await unchanged('nor from a page without an origin');

  await page.setContent(`<form method=post enctype=text/plain action="http://espbuddy.local/api/express"><input name='{"state":"angry","caption":"' value='"}'></form>`);
  await Promise.all([page.waitForNavigation(), page.evaluate(() => document.forms[0].submit())]);
  check((await page.content()).includes('forbidden'), 'a form is refused');
  await unchanged('and changes nothing');

  const r = await page.goto('http://rebound.test/');
  check(r.status() === 403, 'a name that is made to point to the device is refused');
  const told = await page.evaluate(() => fetch('/api/express', {method: 'POST', body: '{"state":"angry"}'}).then(r => r.status));
  check(told === 403, 'and so are its requests');
  await unchanged('and nothing changes');

  // The same request works from the device's own page, so the refusals above mean something.
  await page.goto('http://espbuddy.local/settings');
  const own = await page.evaluate(() => fetch('/api/express', {method: 'POST', body: '{"gesture":"blink"}'}).then(r => r.status));
  check(own === 200, "the device's own page is allowed");
} finally {
  await browser.close();
  curl('characters/api_test_owl', '-X', 'DELETE');
  curl('express', '--json', JSON.stringify(Object.fromEntries(['character', 'state', 'intensity', 'caption', 'caller'].map(k => [k, shown[k]]))));
}
console.log(failures, 'failures');
process.exit(failures ? 1 : 0);
