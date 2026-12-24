// Tests the script of the web page, with a minimal stand-in for the browser, a clock
// that is moved by hand and a server that answers when told to.
const fs = require('fs'), path = require('path'), vm = require('vm');

const source = fs.readFileSync(path.join(__dirname, '..', 'webpage.h'), 'utf8');
const script = source.slice(source.indexOf('<script>') + 8, source.lastIndexOf('</script>'));

let checks = 0, failures = 0;
function check(what, ok) { checks++; if (!ok) { failures++; console.log('FAILED: ' + what); } }

class Element {
  constructor(tag = 'div') {
    Object.assign(this, { tag, children: [], dataset: {}, style: {}, text: '', html: '', disabled: false, hidden: false, clientWidth: 316, listeners: {} });
    const names = this.names = new Set();
    this.classList = { toggle: (n, on = !names.has(n)) => { names[on ? 'add' : 'delete'](n); }, contains: n => names.has(n) };
    this.raw = '';
  }
  // A single-line text field drops line breaks; a slider gives its value as text.
  get value() { return this.raw; } set value(v) { this.raw = String(v).replace(/[\r\n]/g, ''); }
  get textContent() { return this.text; } set textContent(t) { this.text = String(t); this.children = []; }
  setAttribute() {} setPointerCapture() {} focus() {} after() {}
  append(...e) { this.children.push(...e); } appendChild(e) { this.children.push(e); }
  querySelectorAll(tag) { return this.children.filter(e => e.tag === tag); }
  addEventListener(name, f) { (this.listeners[name] ||= []).push(f); }
  fire(name, event = {}) {
    const e = { preventDefault() {}, isPrimary: true, button: 0, pointerId: 1, detail: 1, clientX: 0, ...event };
    (this.listeners[name] || []).forEach(f => f(e));
    return this['on' + name]?.(e);
  }
}

// One open page. answer(url, fields) returns [status, text], or a promise of it.
class Page {
  constructor(answer) {
    this.now = 1e9; this.timers = []; this.commands = []; this.timerId = 0; this.elements = {}; this.wifi = { ssid: 'Home', apSsid: 'CA851A', connected: true, ap: false, trial: '', trialError: '', ip: '1.2.3.4', host: 'azur851a' };
    this.state = { volume: 50, volTarget: 50, volLimit: 60, ramp: 0, power: 1, mute: 0, tape: 0, direct: 0, input: 1, names: [], rxAge: 1, seq: 0, log: [], error: 0 };
    const page = this, now = () => this.now, later = repeat => (f, ms = 0) => { this.timers.push({ id: ++this.timerId, at: this.now + ms, f, repeat: repeat && ms }); return this.timerId; };
    const clear = id => { this.timers = this.timers.filter(t => t.id !== id); };
    const get = id => this.elements[id] ||= new Element();
    this.document = Object.assign(new Element(), { getElementById: get, createElement: t => new Element(t), querySelectorAll: () => [], body: new Element(), hidden: false, activeElement: null });
    this.window = new Element();
    class FakeDate extends Date { static now() { return now(); } }
    this.context = vm.createContext({
      document: this.document, Date: FakeDate, AbortController, URLSearchParams, console, confirm: () => true, location: { host: 'x' },
      setTimeout: later(false), setInterval: later(true), clearTimeout: clear, clearInterval: clear,
      addEventListener: (n, f) => this.window.addEventListener(n, f),
      fetch: (url, options = {}) => new Promise((resolve, reject) => {
        options.signal?.addEventListener('abort', () => reject(new Error('aborted')));
        const fields = Object.fromEntries(options.body || []);
        if (options.method === 'POST') page.commands.push(url === '/api/cmd' ? fields : { url, ...fields });
        const reply = ([status, text]) => resolve({ ok: status === 200, status, text: async () => text });
        const own = answer?.call(page, url, fields);
        if (own) Promise.resolve(own).then(reply, reject);
        else if (url.startsWith('/api/state')) reply([200, JSON.stringify(this.state)]);
        else if (url === '/api/wifi') reply([200, JSON.stringify(this.wifi)]);
        else reply([200, 'OK']);
      }),
    });
    get('volS').value = 0; get('volS').max = 96; get('volS').disabled = true;
    vm.runInContext(script, this.context);
  }
  $(id) { return this.document.getElementById(id); }
  async settle() { for (let i = 0; i < 8; i++) await new Promise(r => setImmediate(r)); }
  async run(ms) {
    const end = this.now + ms;
    await this.settle();
    for (;;) {
      const next = this.timers.filter(t => t.at <= end).sort((a, b) => a.at - b.at)[0];
      if (!next) break;
      this.now = Math.max(this.now, next.at);
      if (next.repeat) next.at += next.repeat; else this.timers = this.timers.filter(t => t !== next);
      next.f(); await this.settle();
    }
    this.now = end;
  }
  sent(...names) { return this.commands.filter(c => names.includes(c.c)); }
  drag(id, to) { this.$(id).fire('pointermove', { clientX: to }); }
}
// Replies to commands are held back until release() is called.
function heldBack(reply = () => [200, 'OK']) {
  const waiting = [];
  const answer = (url, fields) => url === '/api/cmd' ? new Promise(r => waiting.push(() => r(reply(fields)))) : null;
  return { answer, release: () => waiting.shift()?.() };
}

const tests = {
  async 'a refused drag is cancelled completely'() {
    const { answer, release } = heldBack(f => f.c === 'volume' && f.was === '50' ? [409, 'changed'] : [200, 'OK']);
    const p = new Page(answer); await p.run(2000);
    p.$('volS').fire('pointerdown', { clientX: 150 });
    p.drag('volS', -50); await p.settle();                  // 50 -> 10, on its way
    p.drag('volS', 125);                                    // back to 45, waiting
    check('two changes', p.commands.length === 1 && p.commands[0].v === '10');
    release(); await p.settle(); release(); p.drag('volS', 140); await p.run(1000);
    check('nothing after the refusal', p.sent('volume').length === 1);
    check('shows the reported level again', p.$('vol').textContent === '50');
  },
  async 'a drag says which level it started from'() {
    const p = new Page(); await p.run(2000);
    p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); await p.settle(); p.drag('volS', 140); await p.settle();
    p.$('volS').fire('pointerup'); await p.run(100);
    check('chain of levels', JSON.stringify(p.sent('volume')) === '[{"c":"volume","v":"49","was":"50"},{"c":"volume","v":"48","was":"49"}]');
  },
  async 'a drag starts from the level on its way, not from the last report'() {
    const p = new Page(); p.state.volume = 50; p.state.volTarget = 40; await p.run(2000);
    check('shows it', p.$('vol').textContent === '40' && p.$('volS').value === '40');
    p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); await p.settle();
    check('was', p.sent('volume')[0].was === '40' && p.sent('volume')[0].v === '39');
  },
  async 'no dragging while the level is uncertain'() {
    const p = new Page(); check('at the start', p.$('volS').disabled); await p.run(2000); check('certain', !p.$('volS').disabled);
    p.$('volS').fire('pointerdown', { clientX: 150 }); p.state.volTarget = -1; await p.run(2000);
    p.drag('volS', 200); await p.run(100); check('disabled', p.$('volS').disabled); check('nothing sent', !p.commands.length);
  },
  async 'every hold has its own number'() {
    const p = new Page(); await p.run(2000);
    for (let i = 0; i < 2; i++) { p.$('volUp').fire('pointerdown'); await p.run(900); p.$('volUp').fire('pointerup'); await p.run(1000); }
    const ids = p.sent('volup').map(c => c.id);
    check('two holds', ids.length === 2 && ids[0] > 0 && ids[0] !== ids[1]);
    check('used throughout', p.sent('volhold', 'volstop').every(c => ids.includes(c.id)) && p.sent('volstop').map(c => c.id).join() === ids.join());
  },
  async 'a hold that was released before it was sent never starts'() {
    const { answer, release } = heldBack(); const p = new Page(answer); await p.run(2000);
    p.$('mute').fire('click'); await p.settle(); p.$('volUp').fire('pointerdown'); await p.run(500); p.$('volUp').fire('pointerup');
    release(); await p.run(500); check('not sent', !p.sent('volup').length);
  },
  async 'a tap is one step, and leaving the page ends a hold'() {
    const p = new Page(); await p.run(2000);
    p.$('volDn').fire('pointerdown'); await p.run(100); p.$('volDn').fire('pointerup'); p.$('volDn').fire('click'); await p.run(500);
    check('one step', JSON.stringify(p.commands) === '[{"c":"volstep","v":"-1"}]');
    p.$('volDn').fire('pointerdown'); await p.run(600); p.window.fire('blur'); await p.run(1000);
    check('stopped', p.commands[p.commands.length - 1].c === 'volstop');
  },
  async 'nothing is sent late after contact was lost, except a stop'() {
    let offline = false;
    const p = new Page(() => offline ? new Promise(() => {}) : null); await p.run(2000);
    p.$('volUp').fire('pointerdown'); await p.run(400); offline = true; await p.run(300); p.$('volUp').fire('pointerup');
    p.$('mute').fire('click'); p.$('inUp').fire('click'); await p.run(1000); offline = false; await p.run(5000);
    check('not sent', !p.sent('mute', 'inputup').length); check('stop sent', p.sent('volstop').length >= 1);
    check('polling goes on', !p.$('volS').disabled);
  },
  async 'a second tap switches back'() {
    const { answer, release } = heldBack(); const p = new Page(answer); await p.run(2000);
    p.$('mute').fire('click'); p.$('mute').fire('click'); release(); await p.settle(); release(); await p.settle();
    check('on, then off', p.sent('mute').map(c => c.v).join() === '1,0');
  },
  async 'taps don\'t pile up on a slow connection, and mute goes first'() {
    const p = new Page(url => url === '/api/cmd' ? new Promise(r => p.context.setTimeout(() => r([200, 'OK']), 900)) : null); await p.run(2000);
    for (let i = 0; i < 6; i++) { p.$('volUp').fire('pointerdown'); await p.run(60); p.$('volUp').fire('pointerup'); await p.run(60); }
    p.$('mute').fire('click'); await p.run(8000);
    const c = p.commands.map(x => x.c);
    check('mute second', c[1] === 'mute' && p.commands[1].v === '1');
    check('old taps dropped', c.filter(x => x === 'volstep').length <= 2);
  },
  async 'unmuting keeps its place after a volume change'() {
    const { answer, release } = heldBack(); const p = new Page(answer); p.state.mute = 1; await p.run(2000);
    p.$('inUp').fire('click'); await p.settle(); p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', -50); p.$('mute').fire('click');
    for (let i = 0; i < 4; i++) { release(); await p.settle(); }
    check('order', p.commands.map(c => c.c + (c.v || '')).join() === 'inputup,volume10,mute0');
  },
  async 'only the last mute counts'() {
    const { answer, release } = heldBack(); const p = new Page(answer); p.state.mute = 1; await p.run(2000);
    p.$('inUp').fire('click'); await p.settle(); p.$('volDn').fire('pointerdown'); p.$('volDn').fire('pointerup'); p.$('mute').fire('click'); p.$('mute').fire('click');
    for (let i = 0; i < 4; i++) { release(); await p.settle(); }
    check('order', p.commands.map(c => c.c + (c.v || '')).join() === 'inputup,mute1,volstep-1');
  },
  async 'an expired tap does not cancel a new one, nor across another change'() {
    const { answer, release } = heldBack(); let p = new Page(answer); await p.run(2000); const tap = b => { p.$(b).fire('pointerdown'); p.$(b).fire('pointerup'); };
    p.$('inUp').fire('click'); await p.settle(); tap('volUp'); await p.run(1100); tap('volDn'); release(); await p.settle(); release(); await p.settle();
    check('minus', p.sent('volstep').map(c => c.v).join() === '-1');
    const h = heldBack(); p = new Page(h.answer); await p.run(2000); p.$('inUp').fire('click'); await p.settle(); tap('volUp');
    p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); p.$('volS').fire('pointerup'); tap('volDn');
    for (let i = 0; i < 5; i++) { h.release(); await p.settle(); }
    check('all three', p.commands.map(c => c.c).join() === 'inputup,volstep,volume,volstep');
  },
  async 'balanced waits for several quick changes of input'() {
    const p = new Page(); await p.run(2000); p.$('inUp').fire('click'); p.$('inUp').fire('click'); p.state.input = 2; await p.run(1000); check('not yet', p.$('bal').disabled);
    p.state.input = 3; await p.run(3000); check('input 3 has none', p.$('bal').disabled); p.$('inUp').fire('click'); p.state.input = 1; await p.run(3500); check('done', !p.$('bal').disabled);
  },
  async 'waiting volume changes are dropped when the page is hidden'() {
    const { answer, release } = heldBack(); const p = new Page(answer); await p.run(2000);
    p.$('inUp').fire('click'); await p.settle(); p.$('volUp').fire('pointerdown'); p.$('volUp').fire('pointerup');
    p.document.hidden = true; p.document.fire('visibilitychange'); release(); await p.run(500); check('dropped', p.commands.length === 1);
  },
  async 'plus and minus cancel each other while waiting'() {
    const { answer, release } = heldBack(); const p = new Page(answer); await p.run(2000); p.$('inUp').fire('click'); await p.settle();
    for (const b of ['volUp', 'volUp', 'volDn']) { p.$(b).fire('pointerdown'); p.$(b).fire('pointerup'); }
    release(); await p.settle(); release(); await p.run(100); check('one left', p.sent('volstep').map(c => c.v).join() === '1');
  },
  async 'a waiting drag is dropped when the level becomes uncertain'() {
    const { answer, release } = heldBack(); const p = new Page(answer); await p.run(2000); p.$('mute').fire('click'); await p.settle();
    p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 200); p.state.volTarget = -1; await p.run(1100);
    p.state.volTarget = 50; release(); await p.run(1500); check('dropped', !p.sent('volume').length);
  },
  async 'balanced is about the input that was just chosen'() {
    const p = new Page(); await p.run(2000); check('enabled', !p.$('bal').disabled);
    p.$('inputs').children[1].fire('click'); p.$('bal').fire('click'); await p.run(1500); check('waits', p.$('bal').disabled && p.sent('input').length === 1);
    p.state.input = 2; await p.run(1100); p.$('bal').fire('click'); p.$('bal').fire('click'); await p.run(100);
    check('input 2, once', JSON.stringify(p.sent('input')[1]) === '{"c":"input","v":"2","b":"1"}' && p.sent('input').length === 2);
    await p.run(4000); check('not for ever', !p.$('bal').disabled);
  },
  async 'no message about a connection that is gone'() {
    const p = new Page(); Object.assign(p.wifi, { trial: 'ok', trialSsid: 'Home', connected: false, ip: '', ap: true }); p.$('wifiC').open = true; await p.run(2500);
    check('nothing', p.$('wMsg').textContent === '');
    Object.assign(p.wifi, { trial: 'running' }); await p.run(2500); Object.assign(p.wifi, { trial: 'ok', connected: true, ip: '1.2.3.4' }); await p.run(2500);
    check('connected', p.$('wMsg').textContent.startsWith('Connected to Home')); Object.assign(p.wifi, { trial: '', connected: false }); await p.run(2500);
    check('gone', p.$('wMsg').textContent === '');
  },
  async 'a network that was not saved is mentioned, also on a new page'() {
    const p = new Page(); await p.run(2500); check('hidden', p.$('wLost').hidden === true);
    const q = new Page(); Object.assign(q.wifi, { trial: 'ok', unsaved: true }); q.$('wifiC').open = true; await q.run(2500); check('shown', q.$('wLost').hidden === false);
  },
  async 'searching while the ESP32 is connecting'() {
    const p = new Page(url => url === '/api/wifi/scan' ? [200, '{"scanning":false,"failed":true,"busy":true,"networks":[]}'] : null); await p.run(2000);
    await p.$('wScan').fire('click'); check('says so', p.$('wList').textContent.includes('busy'));
  },
  async 'network names with line breaks survive the text field'() {
    const p = new Page(url => url === '/api/wifi/scan' ? [200, JSON.stringify({ networks: [{ s: 'My\nWiFi', r: -50, e: 1 }] })] : null); await p.run(2000);
    p.$('uKey').value = 'cambridge-audio'; await p.$('uF').fire('submit'); await p.$('wScan').fire('click');
    p.$('wList').children[0].fire('click'); p.$('wPass').value = 'password1'; await p.$('wF').fire('submit');
    p.$('wSsid').value = 'MyWiFi'; p.$('wSsid').fire('input'); await p.$('wF').fire('submit');
    check('both names', p.commands.filter(c => c.url === '/api/wifi/connect').map(c => c.ssid).join('|') === 'My\nWiFi|MyWiFi');
  },
};

(async () => {
  for (const [name, test] of Object.entries(tests)) {
    try { await test(); } catch (e) { checks++; failures++; console.log('FAILED: ' + name + ': ' + e.stack); }
  }
  console.log(`web page: ${checks} checks, ${failures} failed`);
  process.exit(failures ? 1 : 0);
})();
