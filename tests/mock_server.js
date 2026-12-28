// Serves the web page with a simulated ESP32 and amp, to try the page without hardware.
//
//   node tests/mock_server.js [port]        then open http://localhost:8851
//
// The settings password is "cambridge-audio", the one for firmware updates "update", and the WiFi network "HomeNet" accepts
// any password except "wrongpass". Situations can be set up with /_ctl, for example:
//   /_ctl?reset=unknown     the amp hasn't reported anything yet
//   /_ctl?noReply=1         the amp stopped answering
//   /_ctl?offline=1         the ESP32 doesn't answer
//   /_ctl?stall=1           the next status reply stops half way
//   /_ctl?delay=900         slow replies to commands
//   /_ctl?volume=10         changed at the amp
// It returns the state and the requests received; clear=1 empties that list.
const http = require('http'), fs = require('fs'), path = require('path');

const PORT = +process.argv[2] || 8851;
const LIMIT = 60, DEFAULT_PASSWORD = 'cambridge-audio', UPDATE_PASSWORD = 'update';
let started = Date.now(), built = 'Jan  1 2026 10:00:00';

function page() {
  const text = fs.readFileSync(path.join(__dirname, '..', 'webpage.h'), 'utf8');
  return text.slice(text.indexOf('R"rawliteral(') + 13, text.lastIndexOf(')rawliteral"'));
}

let amp, log, seq, requests, ramp, rampEnds, holdId, lastRx;
const control = { offline: 0, stall: 0, delay: 0 };
const balanced = {}, directOf = {};  // per input
const wifi = {
  connected: false, connecting: false, ssid: '', ip: '', host: 'azur851a', ap: true, apOld: false, apSsid: 'CA851A',
  apDefault: true, unsaved: false, trial: '', trialSsid: '', trialError: '',
};
let password = DEFAULT_PASSWORD, scanStarted = 0;

function reset(known) {
  const value = v => known ? v : -1;
  amp = {
    power: value(1), mute: value(0), volume: value(30), ramp: 0, balance: value(8), bass: value(15), treble: value(15),
    input: value(1), inputBalanced: value(0), tape: value(0), lcd: value(2), speakers: value(0), headphones: value(0),
    abus: -1, direct: value(0), noReply: 0, storeError: 0, sw: known ? '1.2' : '', proto: known ? '1.0' : '',
    names: ['CD', 'Streamer', 'Phono', 'TV', 'Input 5', 'Input 6', 'Input 7', 'Tape Mon'],
  };
  log = []; seq = 0; requests = []; ramp = 0; lastRx = known ? Date.now() : 0;
}
reset(true);

function addLog(tx, line) {
  log.push({ t: Date.now() - started, x: tx, l: line, n: ++seq });
  if (log.length > 40) log.shift();
  if (!tx) lastRx = Date.now();
}
function setVolume(v) {
  amp.volume = Math.max(0, Math.min(LIMIT, v));
  addLog(1, '#1,13,' + amp.volume); addLog(0, '#4,13,' + amp.volume);
}
setInterval(() => {
  if (ramp && Date.now() > rampEnds) ramp = 0;
  if (ramp) setVolume(amp.volume + ramp);
}, 150);

// Returns [status, text]
function command(p) {
  const c = p.get('c'), v = parseInt(p.get('v'));
  requests.push(p.toString());
  if (['power', 'mute', 'tape', 'direct', 'lcd', 'speakers', 'bass', 'treble', 'balance'].includes(c)) {
    if (amp.noReply) return [200, 'OK'];
    amp[c] = v; if (c === 'direct') directOf[amp.input] = v; addLog(1, c + ' ' + v); addLog(0, c + ' ' + v);
  } else if (c === 'volume') {
    if (p.has('was') && (amp.noReply || amp.volume < 0 || amp.ramp || amp.volume !== +p.get('was')))
      return [409, 'The volume was just changed, try again.'];
    setVolume(v);
  } else if (c === 'volstep') { if (!amp.noReply) setVolume((amp.volume < 0 ? 20 : amp.volume) + v); }
  else if (c === 'volup' || c === 'voldown') { ramp = c === 'volup' ? 1 : -1; rampEnds = Date.now() + 700; holdId = p.get('id'); }
  else if (c === 'volhold') { if (ramp && holdId === p.get('id')) rampEnds = Date.now() + 700; }
  else if (c === 'volstop') { if (!p.has('id') || holdId === p.get('id')) ramp = 0; }
  else if (c === 'input') {
    amp.input = v; amp.inputBalanced = v > 2 ? 0 : p.has('b') ? +p.get('b') : balanced[v] || 0;
    balanced[v] = amp.inputBalanced; amp.direct = directOf[v] ?? -1; addLog(0, '#4,0' + v);
  } else if (c === 'inputup' || c === 'inputdown') {
    amp.input = (Math.max(amp.input, 1) - 1 + (c === 'inputup' ? 1 : 6)) % 7 + 1; amp.inputBalanced = 0; amp.direct = directOf[amp.input] ?? -1; addLog(0, '#4,0' + amp.input);
  } else if (c === 'name') {
    const n = (p.get('n') || '').trim();
    if (!n || n.length > 8 || /[^\x20-\x7e]|[,#]/.test(n)) return [400, "Name must be 1-8 plain characters (no ',' or '#')."];
    amp.names[p.get('i') - 1] = n;
  } else if (c === 'versions') addLog(0, '#3,01,1.2');
  else if (c === 'raw') addLog(1, p.get('s'));
  else return [400, 'Unknown command'];
  return [200, 'OK'];
}

function settings(route, p) {
  requests.push(route);
  if (p.get('key') !== password) return [401, p.get('key') ? 'Wrong password.' : 'This needs the CA851A password.'];
  if (route === '/api/wifi/unlock') return [200, 'OK'];
  if (route === '/api/wifi/scan') {
    if (p.get('start') === '1') scanStarted = Date.now();
    const scanning = Date.now() - scanStarted < 3000;
    const networks = scanning ? [] : [{ s: 'HomeNet', r: -48, e: 1 }, { s: 'Caf\u00e9 <b>"x"</b>', r: -70, e: 0 }, { s: 'A-very-long-network-name-32-char', r: -85, e: 1 }];
    return [200, JSON.stringify({ scanning, failed: false, networks })];
  }
  if (route === '/api/wifi/connect') {
    const pass = p.get('pass');
    if (pass && pass.length < 8) return [400, 'A WiFi password has 8 to 63 characters.'];
    Object.assign(wifi, { trial: 'running', trialSsid: p.get('ssid'), trialError: '', connecting: true });
    setTimeout(() => {
      wifi.connecting = false;
      if (pass === 'wrongpass') Object.assign(wifi, { trial: 'failed', trialError: 'Could not join. Check the password. The network must use WPA2 or newer.' });
      else Object.assign(wifi, { trial: 'ok', connected: true, ssid: wifi.trialSsid, ip: '192.168.1.50' });
    }, 2500);
    return [200, 'OK'];
  }
  if (route === '/api/wifi/ap') {
    if (p.get('pass').length < 8) return [400, 'The password must have 8 to 63 plain characters.'];
    password = p.get('pass'); wifi.apDefault = password === DEFAULT_PASSWORD; wifi.apOld = wifi.connected;
    return [200, 'OK'];
  }
  password = DEFAULT_PASSWORD;
  Object.assign(wifi, { connected: false, ssid: '', ip: '', ap: true, apDefault: true, trial: '' });
  return [200, 'OK'];
}

function state(since) {
  return JSON.stringify({
    ...amp, volume: amp.noReply ? -1 : amp.volume, volTarget: amp.noReply || amp.ramp ? -1 : amp.volume,
    error: 0, errorText: '', errorAge: -1, rxAge: lastRx ? Date.now() - lastRx : -1, volLimit: LIMIT, rssi: -55, update: 1, built,
    uptime: Math.floor((Date.now() - started) / 1000), seq, log: log.filter(l => l.n > since),
  });
}

// Receives a firmware file, not faster than a real ESP32 would.
function update(q, send) {
  let size = 0;
  const parts = [];
  q.on('data', d => { parts.push(d); size += d.length; q.pause(); setTimeout(() => q.resume(), d.length / 200); });
  q.on('end', () => {
    requests.push(q.url + ' ' + size);
    if (!q.headers['x-azur851a']) return send([403, 'Use the web page of the ESP32 for this.']);
    if (decodeURIComponent(q.headers['x-update-key'] || '') !== UPDATE_PASSWORD) return send([401, 'Wrong password.']);
    send([200, 'OK']);
    if (q.url !== '/api/update') return;
    const date = Buffer.concat(parts).toString('latin1').match(/[A-Z][a-z]{2} [ \d]\d 20\d\d \d\d:\d\d:\d\d/);
    if (date) built = date[0];
    control.offline = 1; setTimeout(() => { control.offline = 0; started = Date.now(); }, 5000);  // restarts
  });
}

http.createServer((q, r) => {
  const url = new URL(q.url, 'http://x');
  if (url.pathname.startsWith('/api/update') && !control.offline)
    return update(q, ([code, text]) => { r.writeHead(code, { 'content-type': 'text/plain' }); r.end(text); });
  let body = '';
  q.on('data', d => body += d);
  q.on('end', () => {
    const p = new URLSearchParams(body), send = ([code, text]) => { r.writeHead(code, { 'content-type': 'text/plain' }); r.end(text); };
    if (url.pathname === '/_ctl') {
      if (url.searchParams.has('reset')) reset(url.searchParams.get('reset') === 'known');
      for (const [k, v] of url.searchParams) { if (k in control) control[k] = +v; else if (k in amp) amp[k] = +v; }
      send([200, JSON.stringify({ amp, wifi, requests })]);
      if (url.searchParams.has('clear')) requests = [];
    } else if (url.pathname === '/') {
      r.setHeader('content-type', 'text/html'); r.end(page());
    } else if (control.offline) q.socket.destroy();
    else if (url.pathname === '/api/state') {
      const text = state(+url.searchParams.get('since') || 0);
      if (control.stall) { control.stall = 0; r.writeHead(200, { 'content-length': text.length }); r.write(text.slice(0, 50)); return; }
      send([200, text]);
    } else if (url.pathname === '/api/cmd') setTimeout(() => send(command(p)), control.delay);
    else if (url.pathname === '/api/wifi') send([200, JSON.stringify(wifi)]);
    else if (q.method === 'POST' && (url.pathname.startsWith('/api/wifi/') || url.pathname === '/api/factory-reset'))
      send(q.headers['x-azur851a'] ? settings(url.pathname, p) : [403, 'Missing X-Azur851A header']);
    else send([404, 'Not found']);
  });
}).listen(PORT, '127.0.0.1', () => console.log('Open http://localhost:' + PORT));
