// Shared by the setup and settings pages.
const $ = s => document.querySelector(s);
const sleep = ms => new Promise(done => setTimeout(done, ms));

// Calls the device, and throws an Error with a message for people.
async function api(path, body, method = body ? 'POST' : 'GET', password) {
  let r;
  try {
    r = await fetch('/api/' + path, {
      method, signal: AbortSignal.timeout(8000), body: body && JSON.stringify(body),
      headers: {...(body && {'Content-Type': 'application/json'}), ...(password && {Authorization: 'Bearer ' + btoaUtf8(password)})},
    });
  } catch (e) { throw new Error("Can't reach the device."); }
  const reply = r.status === 204 ? null : await r.json();
  if (!r.ok) throw new Error(reply.error.message);
  return reply;
}
// Headers only carry plain letters.
const btoaUtf8 = text => btoa(String.fromCharCode(...new TextEncoder().encode(text)));

async function listNetworks(select, current) {
  select.innerHTML = '<option value="">Looking for networks…</option>';
  let found = [];
  for (let i = 0; i < 5 && !found.length; i++) try { found = (await api('wifi/networks', undefined, 'POST')).networks; } catch (e) { await sleep(1500); }
  select.replaceChildren(...found.map(n => new Option(n.name + (n.open ? ' (no password)' : ''), n.name)), new Option('Another network…', ''));
  if (found.some(n => n.name === current)) select.value = current;
  select.onchange?.();
}

// Waits for the result of changing Wi-Fi. Resolves to a message, and throws if it failed.
async function joined(name) {
  for (let i = 0; i < 60; i++) {
    await sleep(1000);
    let s;
    try { s = await api('wifi'); } catch (e) { continue; }
    if (s.problem) throw new Error(s.problem + '.');
    if (!s.joining && s.network === name) return `Connected to ${name}.`;
  }
  throw new Error('Look at the display to see whether it worked.');
}

// Sends firmware. fetch cannot report progress.
const upload = (file, password, progress) => new Promise((done, failed) => {
  const r = new XMLHttpRequest();
  r.open('POST', '/api/update');
  if (password) r.setRequestHeader('Authorization', 'Bearer ' + btoaUtf8(password));
  r.upload.onprogress = e => progress(Math.floor(100 * e.loaded / e.total));
  r.onerror = () => failed(new Error('The connection was lost. Nothing was changed.'));
  r.onload = () => {
    let reply;
    try { reply = JSON.parse(r.responseText); } catch (e) { return failed(new Error('The device did not answer properly.')); }
    r.status === 200 ? done(reply) : failed(new Error(reply.error.message));
  };
  r.send(file);
});

// Waits until new firmware has proved itself or the device has gone back.
async function updated() {
  await sleep(4000);
  for (let i = 0; i < 60; i++) {
    try {
      const info = await api('info');
      if (!info.on_trial) return info;
    } catch (e) { /* restarting */ }
    await sleep(2000);
  }
  throw new Error('The device has not come back. Look at its display.');
}
