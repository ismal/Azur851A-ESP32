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
  get textContent() { return this.text; } set textContent(t) { this.writes = (this.writes || 0) + 1; this.text = String(t); this.children = []; }
  setAttribute() {} getAttribute() {} setPointerCapture(id) { this.captured = id; } focus() {} blur() {} contains() { return false; }
  after(e) { e.below = this; } scrollIntoView() { this.scrolledTo = this.text; }
  getBoundingClientRect() { return { left: 0, right: 100, top: 0, bottom: 50 }; }
  append(...e) { this.children.push(...e); } appendChild(e) { this.children.push(e); }
  querySelectorAll(tag) { return this.children.filter(e => e.tag === tag); }
  addEventListener(name, f) { (this.listeners[name] ||= []).push(f); }
  fire(name, event = {}) {
    const e = { preventDefault() {}, isPrimary: true, button: 0, pointerId: 1, detail: 1, clientX: 0, clientY: 0, ...event };
    (this.listeners[name] || []).forEach(f => f(e));
    return this['on' + name]?.(e);
  }
}

// One open page. answer(url, fields) returns [status, text], or a promise of it.
class Page {
  constructor(answer, old = false) {  // old: a browser without pointer events
    this.now = 1e9; this.timers = []; this.commands = []; this.timerId = 0; this.elements = {}; this.wifi = { ssid: 'Home', apSsid: 'CA851A', connected: true, ap: false, trial: '', trialError: '', ip: '1.2.3.4', host: 'azur851a' };
    this.state = { volume: 50, volTarget: 50, volLimit: 60, ramp: 0, power: 1, mute: 0, tape: 0, direct: 0, input: 1, names: [], rxAge: 1, seq: 0, log: [], error: 0 };
    const page = this, now = () => this.now + (this.clock || 0), later = repeat => (f, ms = 0) => { this.timers.push({ id: ++this.timerId, at: this.now + ms, f, repeat: repeat && ms }); return this.timerId; };
    const clear = id => { this.timers = this.timers.filter(t => t.id !== id); };
    const made = [], get = id => made.find(e => e.id === id) || (this.elements[id] ||= new Element());  // also those that the script creates
    this.document = Object.assign(new Element(), { getElementById: get, createElement: t => { const e = new Element(t); if (made.length < 500) made.push(e); return e; }, querySelectorAll: () => [], body: new Element(), hidden: false, activeElement: null });
    this.window = new Element();
    class FakeDate extends Date { static now() { return now(); } }
    this.context = vm.createContext({
      document: this.document, Date: FakeDate, AbortController, URLSearchParams, console, confirm: () => true, location: { host: 'x', reload: () => { this.reloads = (this.reloads || 0) + 1; } }, Response, TextDecoder,
      // Uploads: this.upload(file, headers) returns [status, text], nothing if the connection is lost, or a promise of either.
      XMLHttpRequest: class {
        constructor() { this.upload = {}; this.headers = {}; }
        open(method, url) { this.url = method + ' ' + url; } setRequestHeader(k, v) { this.headers[k] = v; }
        async send(file) {
          this.upload.onprogress({ loaded: file.size / 2 });
          const reply = await page.upload(file, this.headers, this.url);
          if (!reply) return this.onerror();
          [this.status, this.responseText] = reply; this.onload();
        }
      }, window: { PointerEvent: old ? undefined : 1 }, innerWidth: 390,
      setTimeout: later(false), setInterval: later(true), clearTimeout: clear, clearInterval: clear,
      addEventListener: (n, f) => this.window.addEventListener(n, f),
      fetch: (url, options = {}) => new Promise((resolve, reject) => {
        options.signal?.addEventListener('abort', () => reject(new Error('aborted')));
        const fields = Object.fromEntries(options.body || []);
        (page.urls ||= []).push(url);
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
    check('shows the reported level again', p.$('vol').textContent === '\u221246');
  },
  async 'a drag says which level it started from'() {
    const p = new Page(); await p.run(2000);
    p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); await p.settle(); p.drag('volS', 140); await p.settle();
    p.$('volS').fire('pointerup'); await p.run(100);
    check('chain of levels', JSON.stringify(p.sent('volume')) === '[{"c":"volume","v":"49","was":"50"},{"c":"volume","v":"48","was":"49"}]');
  },
  async 'a drag starts from the level on its way, not from the last report'() {
    const p = new Page(); p.state.volume = 50; p.state.volTarget = 40; await p.run(2000);
    check('shows it', p.$('vol').textContent === '\u221256' && p.$('volS').value === '40');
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
    release(); await p.settle(); release(); await p.run(500); check('not sent', !p.sent('volup').length); check('one step instead', p.sent('volstep').map(c => c.v).join() === '1');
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
  async 'an unmute is cancelled together with the volume change before it'() {
    const drag = async p => { p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', -50); p.$('volS').fire('pointerup'); await p.settle(); };
    const list = p => p.commands.map(c => c.c + (c.v || '')).join();
    // Refused by the ESP32
    let h = heldBack(f => f.c === 'volume' ? [409, 'changed'] : [200, 'OK']), p = new Page(h.answer); p.state.mute = 1; await p.run(2000);
    await drag(p); p.$('mute').fire('click'); h.release(); await p.settle(); h.release(); await p.run(100); check('refused', list(p) === 'volume10'); check('says so', p.$('toast').textContent.includes('Not unmuted'));
    p.$('mute').fire('click'); h.release(); await p.settle(); check('can try again', list(p) === 'volume10,mute0');
    // The page was hidden, the level became uncertain, or it took too long
    for (const how of ['hidden', 'uncertain', 'late']) {
      h = heldBack(); p = new Page(h.answer); p.state.mute = 1; await p.run(2000); p.$('inUp').fire('click'); await p.settle();
      if (how === 'late') { p.$('volDn').fire('pointerdown'); p.$('volDn').fire('pointerup'); } else await drag(p);
      p.$('mute').fire('click');
      if (how === 'hidden') { p.document.hidden = true; p.document.fire('visibilitychange'); }
      if (how === 'uncertain') { p.state.volTarget = -1; await p.run(1100); }
      if (how === 'late') await p.run(1100);
      for (let i = 0; i < 4; i++) { h.release(); await p.settle(); } check(how, list(p) === 'inputup');
    }
    // A hold that was released too early to start
    h = heldBack(); p = new Page(h.answer); p.state.mute = 1; await p.run(2000); p.$('inUp').fire('click'); await p.settle();
    p.$('volDn').fire('pointerdown'); await p.run(500); p.$('mute').fire('click'); p.$('volDn').fire('pointerup'); for (let i = 0; i < 4; i++) { h.release(); await p.settle(); } check('hold', list(p) === 'inputup,volstep-1,mute0');
    h = heldBack(); p = new Page(h.answer); p.state.mute = 1; await p.run(2000); p.$('inUp').fire('click'); await p.settle();
    p.$('volDn').fire('pointerdown'); await p.run(500); p.$('mute').fire('click'); p.$('volDn').fire('pointercancel'); for (let i = 0; i < 4; i++) { h.release(); await p.settle(); } check('cancelled hold', list(p) === 'inputup');
    // Not when there was nothing before it
    h = heldBack(); p = new Page(h.answer); p.state.mute = 1; await p.run(2000); p.$('inUp').fire('click'); await p.settle(); p.$('mute').fire('click'); await drag(p);
    p.state.volTarget = -1; await p.run(1100); for (let i = 0; i < 4; i++) { h.release(); await p.settle(); } check('unmute was first', list(p) === 'inputup,mute0');
  },
  async 'a refused mute cancels what would make it louder'() {
    const list = p => p.commands.map(c => c.c + (c.v || '')).join();
    const act = { up: p => { p.$('volUp').fire('pointerdown'); p.$('volUp').fire('pointerup'); }, down: p => { p.$('volDn').fire('pointerdown'); p.$('volDn').fire('pointerup'); },
      drag: p => { p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 185); p.$('volS').fire('pointerup'); }, dragDown: p => { p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', -50); p.$('volS').fire('pointerup'); },
      hold: async p => { p.$('volUp').fire('pointerdown'); await p.run(500); } };
    for (const status of [503, 200]) for (const [what, sent] of [['up', 'volstep1'], ['drag', 'volume57'], ['hold', 'volup'], ['down', 'volstep-1'], ['dragDown', 'volume10']]) {
      const h = heldBack(f => f.c === 'mute' ? [status, 'x'] : [200, 'OK']), p = new Page(h.answer); await p.run(2000);
      p.$('mute').fire('click'); await p.settle(); await act[what](p); for (let i = 0; i < 4; i++) { h.release(); await p.settle(); }
      check(what + ' after ' + status, list(p) === 'mute1' + (status === 200 || sent.includes('-') || what === 'dragDown' ? ',' + sent : ''));
    }
  },
  async 'the balance only follows a deliberate drag'() {
    const p = new Page(); p.state.balance = 8; p.$('balS').max = 16; await p.run(2000);
    const s = p.$('balS'), finger = { pointerType: 'touch' }, move = (x, y) => s.fire('pointermove', { clientX: x, clientY: y, ...finger });
    s.fire('pointerdown', { clientX: 280, clientY: 0, ...finger }); s.value = 15; s.fire('input'); s.fire('pointerup', finger); await p.run(100); check('tap', !p.commands.length && s.value === '8');
    s.fire('pointerdown', { clientX: 280, clientY: 0, ...finger }); move(283, -20); move(290, -60); s.fire('pointercancel', finger); await p.run(100); check('scroll', !p.commands.length);
    s.fire('pointerdown', { clientX: 100, clientY: 0, ...finger }); move(110, 2); move(150, 3); await p.run(100); check('drag', p.sent('balance').map(c => c.v).join() === '10'); s.fire('pointerup', finger);
    await p.run(3000); s.value = 9; s.fire('input'); await p.run(100); check('keyboard', p.sent('balance').map(c => c.v).join() === '10,9');
    p.$('balC').fire('click'); await p.run(100); check('centre', p.sent('balance').map(c => c.v).join() === '10,9,8');
  },
  async 'keys move the volume in small steps, and not without end'() {
    const p = new Page(); p.state.volume = p.state.volTarget = 10; p.$('volS').max = 96; await p.run(2000); const s = p.$('volS');
    s.value = 60; s.fire('input'); await p.run(100); check('no jump', !p.commands.length && s.value === '10');
    for (let i = 0; i < 60; i++) { s.value = +s.value + 1; s.fire('input'); await p.run(30); } check('held', Math.max(...p.sent('volume').map(c => +c.v)) === 40);
    await p.run(500); s.value = +s.value + 1; s.fire('input'); await p.run(50); check('pressed again', s.value !== '40' || p.sent('volume').length > 0);
    let stopped = 0; const key = repeat => p.document.fire('keydown', { target: { tagName: 'BUTTON' }, key: 'Enter', repeat, preventDefault() { stopped++; } }); key(false); key(true); check('buttons do not repeat', stopped === 1);
  },
  async 'rotating the phone ends a drag'() {
    const p = new Page(); await p.run(2000); const s = p.$('volS'); s.fire('pointerdown', { clientX: 100 }); p.drag('volS', 110); await p.settle(); const n = p.sent('volume').length;
    p.context.innerWidth = 844; p.drag('volS', 420); p.drag('volS', 430); await p.run(100); check('nothing after it', n === 1 && p.sent('volume').length === 1);
    await p.run(1000); for (let v = 52; v < 60; v++) { s.value = v; s.fire('input'); } await p.run(100); check('nor later', p.sent('volume').length === 1); s.fire('pointerup');
    s.fire('pointerdown', { clientX: 100 }); p.drag('volS', 90); await p.run(100); check('a new drag works', p.sent('volume').length === 2);
  },
  async 'a cancelled drag does not start again under the finger'() {
    for (const why of ['refused', 'unknown']) {
      const p = new Page((url, f) => why === 'refused' && f.c === 'volume' && f.v === '48' ? [409, 'changed'] : null); await p.run(2000); const s = p.$('volS');
      s.fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); await p.settle(); if (why === 'refused') p.drag('volS', 140); else p.state.volTarget = -1;
      await p.run(1500); p.state.volume = p.state.volTarget = 45; await p.run(1500); const n = p.sent('volume').length;
      for (let v = 47; v < 60; v++) { s.value = v; s.fire('input'); await p.run(50); } check(why, p.sent('volume').length === n); check(why + ', shows the level', s.value === '45');
      s.fire('pointerup'); s.value = 47; s.fire('input'); await p.run(1000); check(why + ', let go', p.sent('volume').length === n);
      s.fire('keydown', { key: 'ArrowUp' }); s.value = 46; s.fire('input'); await p.run(100); check(why + ', keys work', p.sent('volume').length === n + 1);
      s.fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); await p.run(100); check(why + ', a new drag works', p.sent('volume').length === n + 2);
    }
  },
  async 'inputs and their names'() {
    const p = new Page(); p.state.names = ['CD', '<b>x</b>']; p.state.input = 2; await p.run(2000);
    check('names on the buttons', p.$('in1').textContent === 'CD' && p.$('in2').textContent === '<b>x</b>' && p.$('in3').textContent.length > 0);
    check('selected', p.$('in2').classList.contains('active') && !p.$('in1').classList.contains('active')); check('names to edit', p.$('nm1').value === 'CD' && p.$('nm3').value === '');
    p.$('in1').fire('click'); await p.run(100); check('chosen', p.sent('input').map(c => c.v).join() === '1');
    p.$('nm3').value = 'Radio'; p.$('nm3').fire('input'); await p.run(3000); check('not overwritten while editing', p.$('nm3').value === 'Radio');
  },
  async 'after an outage, Power switches on'() {
    const p = new Page(); await p.run(2000); Object.assign(p.state, { power: -1, mute: -1, noReply: true, volTarget: -1 }); await p.run(5000); p.state.noReply = false; await p.run(2000);
    p.$('power').fire('click'); p.$('mute').fire('click'); await p.run(100); check('on and muted', p.sent('power')[0].v === '1' && p.sent('mute')[0].v === '1');
  },
  async 'a tap during an outage does not turn the next one around'() {
    const p = new Page(); await p.run(2000); Object.assign(p.state, { power: -1, mute: -1, noReply: true }); await p.run(2000); const tap = () => { p.$('power').fire('click'); p.$('mute').fire('click'); };
    tap(); await p.run(5000); tap(); await p.run(5000); check('alternates while nothing is known', p.sent('mute').map(c => c.v).join() === '1,0');
    tap(); await p.run(3000); p.state.noReply = false; await p.run(3000); tap(); await p.run(100); check('on and muted', p.sent('power').at(-1).v === '1' && p.sent('mute').at(-1).v === '1');
  },
  async 'every wrong password gets a reaction'() {
    const p = new Page(url => url === '/api/wifi/unlock' ? [401, 'Wrong password.'] : null); await p.run(2500); const before = () => p.$('wMsg').writes || 0;
    for (const key of ['wrong1234', 'wrong5678']) { const n = before(); p.$('uKey').value = key; p.$('uF').fire('submit'); await p.run(100); check(key, before() > n && p.$('wMsg').textContent === 'Wrong password.'); }
  },
  async 'polling leaves texts that stay the same alone'() {
    const p = new Page(); p.state.names = ['CD']; await p.run(3000); const count = () => ['vol', 'power', 'in1', 'in5'].map(id => p.$(id).writes).join(); const n = count();
    await p.run(5000); check('untouched', count() === n); p.state.volume = p.state.volTarget = 41; await p.run(1500); check('changed', p.$('vol').textContent === '\u221255');
  },
  async 'a disabled slider does not miss the end of a press'() {
    const p = new Page(); p.state.volTarget = -1; await p.run(2000); const s = p.$('volS'); check('disabled', s.disabled);
    s.fire('pointerdown', { pointerId: 5 }); check('will hear the release', s.captured === 5);
    p.state.volTarget = 50; await p.run(2000); s.fire('keydown', { key: 'ArrowUp' }); s.value = 51; s.fire('input'); await p.run(100); check('keys work', p.sent('volume').length === 1);
  },
  async 'a tap on the slider with a second finger does nothing'() {
    const p = new Page(); await p.run(2000); const s = p.$('volS'), finger = { isPrimary: false, pointerId: 7, pointerType: 'touch' };
    s.fire('pointerdown', { clientX: 180, ...finger }); s.value = 58; s.fire('input'); s.fire('pointerup', finger); s.value = 58; s.fire('input'); await p.run(100); check('tap', !p.sent('volume').length);
  },
  async 'Home and End work for the balance, not for the volume'() {
    const p = new Page(); Object.assign(p.state, { balance: 8, volume: 30, volTarget: 30 }); p.$('balS').max = 16; await p.run(2000);
    for (const [id, v] of [['balS', 0], ['volS', 0]]) { const s = p.$(id); s.fire('keydown', { key: 'Home' }); s.value = v; s.fire('input'); await p.run(100); }
    check('balance', p.sent('balance').map(c => c.v).join() === '0'); check('volume', !p.sent('volume').length);
  },
  async 'a browser without pointer events can use the buttons'() {
    const p = new Page(null, true); await p.run(2000); p.$('volUp').fire('click'); p.$('volDn').fire('click'); await p.run(100); check('both', p.sent('volstep').map(c => c.v).join() === '1,-1');
  },
  async 'says that the limit is reached'() {
    const p = new Page(); Object.assign(p.state, { volume: 59, volTarget: 59 }); await p.run(2000); const tap = b => { p.$(b).fire('pointerdown'); p.$(b).fire('pointerup'); };
    tap('volUp'); check('not yet', !p.$('toast').textContent); p.state.volume = p.state.volTarget = 60; await p.run(1500); tap('volDn'); check('not for minus', !p.$('toast').textContent); tap('volUp'); check('not right after minus', !p.$('toast').textContent); await p.run(2500); tap('volUp'); check('says so', p.$('toast').textContent.includes('\u221236 dB'));
  },
  async 'the WiFi section says which password it wants'() {
    const p = new Page(); p.wifi.apDefault = true; p.$('wifiC').open = true; await p.run(2500); check('default', p.$('uHint').textContent.includes('still the default'));
    p.wifi.apDefault = false; await p.run(12000); check('changed', p.$('uHint').textContent.includes('no longer the default') && p.$('uHint').textContent.includes('BOOT'));
  },
  async 'WiFi setup tells what to do next, and nothing that is no longer true'() {
    const p = new Page(); Object.assign(p.wifi, { ssid: '', connected: false, ap: true, apDefault: true }); p.$('wifiC').open = true; await p.run(2500); check('no warning yet', p.$('wWarn').hidden);
    Object.assign(p.wifi, { trial: 'running', trialSsid: 'Home' }); await p.run(2500); check('advice', p.$('wMsg').textContent.includes('open http://azur851a.local'));
    Object.assign(p.wifi, { trial: 'ok', connected: true, ssid: 'Home' }); await p.run(2500); check('soon', p.$('wMsg').textContent.endsWith('CA851A switches off in a minute.')); check('warning', !p.$('wWarn').hidden);
    Object.assign(p.wifi, { apOld: true }); p.$('apPass').value = 'newpass123'; p.$('apF').fire('submit'); await p.run(1000); check('old password', p.$('wMsg').textContent.endsWith('in a minute.') && p.$('wMsg').textContent.startsWith('Password saved'));
    p.wifi.ap = false; await p.run(2500); check('old password gone', p.$('wMsg').textContent.startsWith('Password saved') && !p.$('wMsg').textContent.includes('minute'));
    p.wifi.ap = true; p.wifi.apOld = false; p.wifi.trial = 'running'; await p.run(2500); p.wifi.trial = 'ok'; await p.run(2500); p.wifi.ap = false; await p.run(2500); check('done', p.$('wMsg').textContent.startsWith('Connected to Home') && !p.$('wMsg').textContent.includes('minute'));
  },
  async 'a drag that is cut off says so'() {
    let lost = false; const p = new Page(url => lost && url.startsWith('/api/state') ? Promise.reject(new Error()) : null); await p.run(2000);
    p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); lost = true; await p.run(1100); check('message', p.$('toast').textContent.includes('Let go')); check('disabled', p.$('volS').disabled);
    p.drag('volS', 100); await p.run(100); check('nothing sent', p.sent('volume').length === 1);
  },
  async 'a drag right after a tap starts from the new level'() {
    const p = new Page((url, f) => { if (f.c === 'volstep') p.state.volume = p.state.volTarget = 49; return null; }); await p.run(2000);
    p.$('volDn').fire('pointerdown'); p.$('volDn').fire('pointerup'); await p.settle(); p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 145); await p.settle();
    check('was', p.sent('volume').map(c => c.was + '>' + c.v).join() === '49>47'.replace('47', '48'));
  },
  async 'a hold is kept going in time'() {
    const p = new Page(); await p.run(2000); p.$('volUp').fire('pointerdown'); await p.run(2350); check('at least every 350 ms', p.sent('volhold').length >= 6);
  },
  async 'mute also counts when the finger moves, but only once'() {
    const p = new Page(); await p.run(2000); const up = (x, y) => p.$('mute').fire('pointerup', { pointerType: 'touch', clientX: x, clientY: y });
    up(40, 30); p.$('mute').fire('click'); await p.run(100); check('once', p.sent('mute').map(c => c.v).join() === '1');
    await p.run(1000); up(300, 30); await p.run(100); check('slid off', p.sent('mute').length === 1);
  },
  async 'explains how to find out the volume'() {
    const p = new Page(); Object.assign(p.state, { volume: -1, volTarget: -1 }); await p.run(1500); check('hint', !p.$('volHint').hidden && p.$('volS').hidden);
    p.state.noReply = 1; await p.run(1100); check('not without an amp', p.$('volHint').hidden); p.state.noReply = 0; p.state.volume = p.state.volTarget = 20; await p.run(1100); check('gone', p.$('volHint').hidden && !p.$('volS').hidden);
  },
  async 'messages about WiFi appear below the button, and an old result does not replace them'() {
    const p = new Page(url => url === '/api/wifi/connect' && p.$('wPass').value.length < 8 ? [400, 'A WiFi password has 8 to 63 characters.'] : null);
    Object.assign(p.wifi, { trial: 'failed', trialSsid: 'Home', trialError: 'Could not join.', connected: false }); p.$('wifiC').open = true; await p.run(2500); check('not scrolled to', !p.$('wMsg').scrolledTo);
    p.$('wSsid').value = 'Home'; p.$('wPass').value = 'short'; await p.$('wF').fire('submit'); check('below', p.$('wMsg').below === p.$('wF')); check('scrolled to', p.$('wMsg').scrolledTo?.startsWith('A WiFi'));
    await p.run(5000); check('stays', p.$('wMsg').textContent.startsWith('A WiFi'));
    p.$('wPass').value = 'long enough'; p.wifi.trialError = 'Again.'; await p.$('wF').fire('submit'); await p.run(2500); check('new result', p.$('wMsg').textContent === 'Home: Again.');
  },
  async 'a search whose start got lost is started again'() {
    let n = 0; const p = new Page((url, f) => { if (url !== '/api/wifi/scan') return null; n++; return n === 1 ? Promise.reject(new Error()) : [200, JSON.stringify(n < 4 ? { scanning: true, networks: [] } : { networks: [{ s: 'Home', r: -50, e: 1 }] })]; });
    await p.run(2000); const done = p.$('wScan').fire('click'); await p.run(6000); await done;
    check('starts', p.commands.filter(c => c.url === '/api/wifi/scan').map(c => c.start || '-').join() === '1,1,-,-'); check('found', p.$('wList').children.length === 1);
  },
  async 'the address stays selectable, and a saved name is confirmed'() {
    const p = new Page(); p.$('wifiC').open = true; await p.run(2500); const before = p.$('info').children[0]; await p.run(3000); check('same element', before && p.$('info').children[0] === before);
    const row = p.$('names').children[1], [t, b] = row.children; t.value = 'DAB'; await b.fire('click'); check('saved', b.textContent === 'Saved'); await p.run(2100); check('and back', b.textContent === 'Save');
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
  async 'a new page after an update by another device'() {
    const p = new Page(); p.state.built = 'A'; await p.run(5000); check('not without one', !p.reloads); p.state.built = 'B'; await p.run(2500); check('reloads', p.reloads >= 1);
  },
  async 'tells how to find out the volume'() {
    const p = new Page(); Object.assign(p.state, { volume: -1, volTarget: -1 }); await p.run(2000); check('shown', !p.$('volHint').hidden);
    Object.assign(p.state, { volume: 30, volTarget: 30 }); await p.run(1100); check('hidden', p.$('volHint').hidden);
  },
  async 'direct is about the current input'() {
    const p = new Page(), d = p.$('direct'); p.state.direct = 1; await p.run(2000); check('known', p.$('dirH').textContent.startsWith('Bypasses'));
    d.fire('click'); p.$('inputs').children[2].fire('click'); await p.run(300); check('waits', d.disabled);
    Object.assign(p.state, { input: 3, direct: -1 }); await p.run(1200); check('unknown', !d.disabled && p.$('dirH').textContent.startsWith('Not known'));
    d.fire('click'); await p.run(100); check('from the new input', p.sent('direct').map(c => c.v).join() === '0,1');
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
  async 'left is never louder, however narrow the slider is'() {
    for (const width of [0, 10, 40, 316]) {
      const p = new Page(); await p.run(2000); p.$('volS').clientWidth = width;
      p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 140); await p.run(500);
      const v = p.sent('volume').map(c => +c.v); check('quieter at ' + width, v.length > 0 && v.every(x => x < 50 && x > 20));
    }
  },
  async 'the clock is set back'() {
    const p = new Page(); await p.run(2000); p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 140); p.$('volS').fire('pointerup');
    p.$('mute').fire('pointerup', { pointerType: 'touch', clientX: 40, clientY: 30 }); await p.run(300);
    p.clock = -3600000; Object.assign(p.state, { volume: 20, volTarget: 20, mute: 1 }); await p.run(4000);
    check('volume is shown', p.$('vol').textContent === '\u221276'); p.$('mute').fire('click'); await p.run(300);
    check('mute still works', p.sent('mute').map(c => c.v).join() === '1,0');
  },
  async 'the volume is shown in dB, like on the amp'() {
    for (const [level, shown] of [[0, '\u221296'], [16, '\u221280'], [60, '\u221236'], [95, '\u22121'], [96, '0'], [-1, '\u2013']]) {
      const p = new Page(); Object.assign(p.state, { volume: level, volTarget: level, volLimit: 96 }); let said; p.$('volS').setAttribute = (k, v) => { if (k === 'aria-valuetext') said = v; };
      await p.run(1500); check(level + ' is ' + shown, p.$('vol').textContent === shown && said === (level < 0 ? 'unknown' : shown + ' dB'));
    }
    const p = new Page(); Object.assign(p.state, { volume: 60, volTarget: 60 }); await p.run(1500); p.$('volUp').fire('click', { detail: 0 }); check('the limit too', p.$('toast').textContent.includes('(\u221236 dB)'));
    await p.run(2000); p.$('volS').fire('pointerdown', { clientX: 150 }); p.drag('volS', 140); check('while dragging', p.$('vol').textContent === '\u221238'); await p.run(500);
    check('but the amp gets its own number', p.sent('volume').some(c => c.v === '58' && c.was === '60'));
  },
  async 'firmware update'() {
    const BUILT = 'Dec 28 2026 17:00:00', PROGRAM = '\xE9' + 'x'.repeat(31) + '2T\xCD\xAB...Azur 851A ESP32 remote...' + BUILT;
    const file = text => new Blob([Buffer.from(text, 'latin1')]);
    // Returns the page after pressing Update. later: what happens after the file was sent.
    const update = async (text, upload, { answer, later, ms = 3000 } = {}) => {
      const p = new Page(answer); Object.assign(p.state, { uptime: 500, update: 1, built: 'Jan 1 2026 10:00:00' }); await p.run(1500); p.uploads = 0;
      p.upload = async (...a) => { p.uploads++; p.last = a; p.busy = p.$('fwGo').disabled; const r = await upload.apply(p, a); later?.(p); return r; };
      p.$('fwFile').files = text === null ? [] : [file(text)]; p.$('fwKey').value = 'p+ss \u00e9';
      p.$('fwF').fire('submit'); await p.run(ms); return p;
    };
    const says = (p, t) => p.$('fwMsg').textContent.includes(t), restarted = p => Object.assign(p.state, { uptime: 3, built: BUILT });
    let p = await update(PROGRAM, () => [200, 'OK'], { later: restarted, ms: 4000 });
    check('sent once', p.uploads === 1 && p.last[2] === 'POST /api/update'); check('password', p.last[1]['X-Update-Key'] === 'p%2Bss%20%C3%A9' && p.last[1]['X-Azur851A'] === '1');
    check('the whole file', (await p.last[0].text()) === await file(PROGRAM).text()); check('button waits', p.busy === true);
    check('done', says(p, 'Update done') && says(p, BUILT) && p.$('fwKey').value === '' && p.$('fwBar').hidden); check('not yet', !p.reloads); await p.run(5000); check('reloads once', p.reloads === 1);
    // Files that must not be sent
    for (const [text, reason] of [[null, 'Choose a file'], ['hello', 'not firmware'], [PROGRAM.replace('Azur', 'Other'), 'not firmware'], [PROGRAM.replace('2T', 'P\0'), 'USB'], ['', 'not firmware']]) {
      p = await update(text, () => [200, 'OK']); check('refused: ' + reason, p.uploads === 0 && says(p, reason) && !p.$('fwGo').disabled);
    }
    // Refused by the ESP32: before and after sending
    p = await update(PROGRAM, () => [200, 'OK'], { answer: url => url === '/api/update/check' ? [401, 'Wrong password.'] : null }); check('wrong password', p.uploads === 0 && says(p, 'Wrong password') && !p.$('fwGo').disabled);
    p = await update(PROGRAM, () => [400, 'The new firmware was refused']); check('refused', says(p, 'was refused') && !p.$('fwGo').disabled && p.$('fwBar').hidden);
    // The connection was lost: before the end, or only the answer
    p = await update(PROGRAM, () => null, { later: q => { q.state.uptime = 520; } }); check('lost', says(p, 'did not finish') && !p.$('fwGo').disabled);
    p = await update(PROGRAM, () => null, { later: restarted }); check('only the answer was lost', says(p, 'Update done'));
    p = await update(PROGRAM, () => [200, 'OK'], { later: q => { q.state.uptime = 3; } }); check('the old firmware came back', says(p, 'did not finish'));
    let gone = false; p = await update(PROGRAM, () => [200, 'OK'], { answer: () => gone ? Promise.reject(new Error()) : null, later: () => { gone = true; }, ms: 90000 }); check('stays away', says(p, 'answer') && !p.$('fwGo').disabled);
    // Meanwhile the ESP32 is left alone, and a tap isn't sent late
    let finish; p = await update(PROGRAM, () => new Promise(r => { finish = r; })); p.urls = []; p.$('mute').fire('click'); check('says so', p.$('toast').textContent.includes('update')); p.$('fwF').fire('submit'); await p.run(10000);
    check('left alone', p.urls.length === 0 && p.uploads === 1); finish([400, 'no']); await p.run(3000); check('and then goes on', p.urls.includes('/api/state?since=0') && !p.sent('mute').length);
    // Switched off
    p = new Page(); p.state.update = 0; await p.run(1500); check('off', p.$('fwF').hidden === true && p.$('fwOff').hidden === false);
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
