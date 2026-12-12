// Plays a Conversations scene on the buddies on the network, the way Play > Conversations in the app does, from a
// headless Chrome: node tools/play_scene.mjs <scene id> [buddy address]. The scene ids are in web/conversations.json,
// or the owner's own; the buddy is espbuddy.local unless named. The cast and line up are the ones last set for that
// scene in this Chrome profile, or the app's suggestion: stage it in the app when it matters who plays which role.
import {chromium} from 'playwright-core';

const [id, host = 'espbuddy.local'] = process.argv.slice(2);
if (!id) {
  console.log('Usage: node tools/play_scene.mjs <scene id> [buddy address]');
  process.exit(2);
}
const browser = await chromium.launch({channel: 'chrome'});
const page = await browser.newPage();
const errors = [];
page.on('pageerror', e => errors.push(e.message));
await page.goto(`http://${host}/#/play/talk`);
const stage = `button[data-do=talkstage][data-v="${id}"]:not([disabled])`, play = 'button[data-do=talkplay]:not([disabled])';
try {
  await page.waitForSelector(stage, {timeout: 30000});
  await page.click(stage);
  await page.waitForSelector(play, {timeout: 5000});
} catch {
  console.log(`No scene "${id}" to stage, or no buddy awake to play it: is it one of web/conversations.json's?`);
  await browser.close();
  process.exit(1);
}
await page.click(play);
const began = Date.now();
await page.waitForSelector('button[data-do=talkstop]', {timeout: 10000}).catch(() => {});
await page.waitForFunction(() => !document.querySelector('button[data-do=talkstop]'), null, {timeout: 180000});
console.log(`${id}: played for ${Math.round((Date.now() - began) / 1000)} s${errors.length ? `; page errors: ${errors.join('; ')}` : ''}`);
await browser.close();
process.exit(errors.length ? 1 : 0);
