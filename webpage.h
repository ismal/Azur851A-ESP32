#pragma once
#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#111316">
<title>Azur 851A</title>
<style>
:root{--bg:#111316;--card:#1b1e23;--line:#2a2e35;--fg:#e8e8e8;--dim:#8a9099;--acc:#4ea1ff;--on:#3ccf6e;--warn:#ff5f56}
*{box-sizing:border-box}
html{scroll-padding:12px 0 calc(150px + env(safe-area-inset-bottom))}  /* keep the focused control clear of the volume bar */
a{color:var(--acc)}
body{margin:0;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:720px;margin:0 auto;padding:12px 12px calc(170px + env(safe-area-inset-bottom))}
header{display:flex;align-items:center;gap:10px;padding:6px 0 12px}
h1{font-size:1.2rem;margin:0}
#net{flex:1;color:var(--warn);font-size:.85rem}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:12px}
.card h2{font-size:.75rem;text-transform:uppercase;letter-spacing:.08em;color:var(--dim);margin:0 0 10px}
button{background:#262a31;color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:10px 14px;min-height:48px;font-size:1rem;cursor:pointer;touch-action:manipulation;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
button:active{filter:brightness(1.35)}
button:disabled{opacity:.35;cursor:default}
button.active{background:var(--acc);border-color:var(--acc);color:#06130a}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(120px,1fr));gap:8px}
.pair{display:flex;gap:8px;order:1}
.pair button{flex:1}
.seg{display:flex;flex:1;min-width:200px}
.seg button{flex:1;border-radius:0;margin-left:-1px}
.seg button:first-child{border-radius:10px 0 0 10px;margin-left:0}
.seg button:last-child{border-radius:0 10px 10px 0}
/* Volume: always in reach at the bottom of the screen */
#bar{position:fixed;left:0;right:0;bottom:0;z-index:1;background:var(--card);border-top:1px solid var(--line);padding:8px 12px calc(12px + env(safe-area-inset-bottom))}
#bar>div{max-width:696px;margin:0 auto;display:grid;grid-template-columns:5.8rem 1fr;gap:4px 12px;align-items:center}
.vol{font-size:2.4rem;font-weight:600;font-variant-numeric:tabular-nums;line-height:1.1;white-space:nowrap}
.vol span{display:inline-block}
.unit{font-size:1rem;margin-left:4px;color:var(--dim)}
.up+.unit::before,.down+.unit::before{display:block;color:var(--fg)}  /* above "dB" */
.up+.unit::before{content:"\25B2"}
.down+.unit::before{content:"\25BC"}
#volB{grid-column:1/-1;display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
#toast{position:fixed;bottom:calc(140px + env(safe-area-inset-bottom));pointer-events:none;left:12px;right:12px;z-index:2;max-width:480px;margin:0 auto;padding:12px 14px;border-radius:10px;background:#3a1715;border:1px solid var(--warn);font-size:.95rem}
@media(min-width:600px){
  #bar>div{grid-template-columns:5.8rem 1fr 19rem;gap:16px}
  #bar>div{grid-template-columns:5.8rem 1fr min(19rem,55%)}  /* room for the slider with very large text */
  #volB{grid-column:auto}
  main{padding-bottom:calc(110px + env(safe-area-inset-bottom))}
  html{scroll-padding-bottom:calc(100px + env(safe-area-inset-bottom))}
  #toast{bottom:calc(92px + env(safe-area-inset-bottom))}
}
/* Don't cover the field being typed in when the phone's keyboard is open */
@media(pointer:coarse){body:has(input[type=text]:focus,input[type=password]:focus) #bar{display:none}
  body:has(input[type=text]:focus,input[type=password]:focus) #toast{top:calc(12px + env(safe-area-inset-top));bottom:auto}}
input[type=range]{width:100%;height:44px;margin:0;accent-color:var(--acc);touch-action:pan-y}
#bar button{touch-action:none}  /* a finger may move a little during a tap or hold */
.slider{display:grid;grid-template-columns:62px 1fr 34px 52px;gap:8px;align-items:center;margin:6px 0}
.val{text-align:right;font-variant-numeric:tabular-nums}
.big{flex:1;font-size:1.5rem;min-height:60px;padding:8px}
#mute{font-size:1.15rem}
.dot{width:11px;height:11px;border-radius:50%;background:var(--warn);flex:none}
.dot.ok{background:var(--on)}
#power{min-width:96px}
#power.on{background:var(--on);border-color:var(--on);color:#06130a}
#mute.active{background:var(--warn);border-color:var(--warn);color:#1a0504}
.standby .ctl{opacity:.7}
/* WiFi stays readable: during setup the phone often drops off for a moment */
.offline main>:not(header,#wifiC),.offline #power,.offline #bar>div{opacity:.4;filter:grayscale(1)}
#toast:empty{display:none}
#wList .active .hint{color:inherit}
#err{display:none;background:#3a1715;border-color:var(--warn)}
.info{display:grid;grid-template-columns:fit-content(50%) minmax(0,1fr);gap:4px 14px;font-size:.9rem}
.info span:nth-child(odd){color:var(--dim)}
.info>*,.msg{word-break:break-word}  /* older iPhones don't know overflow-wrap:anywhere */
details{margin-top:4px}
summary{cursor:pointer;color:var(--dim);min-height:44px;display:flex;align-items:center;-webkit-tap-highlight-color:transparent}
summary::-webkit-details-marker{display:none}
summary::after{content:"";display:inline-block;width:8px;height:8px;margin:0 4px 0 auto;border:solid var(--dim);border-width:0 2px 2px 0;transform:rotate(45deg);flex:none}
details[open]>summary::after{transform:rotate(-135deg)}
details.card{margin-top:0;padding:4px 14px}
details.card[open]{padding-bottom:14px}
details.card>summary{color:var(--fg);min-height:48px}
.names{display:grid;grid-template-columns:auto minmax(0,1fr);gap:6px 10px;align-items:center;margin-top:10px}
.names .row{flex-wrap:nowrap}
input[type=text],input[type=password]{background:#0f1114;color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:11px;min-height:48px;font-size:1rem;min-width:0;flex:1}
#log{background:#0b0c0e;border-radius:8px;padding:8px;height:170px;overflow:auto;font:12px ui-monospace,Consolas,monospace;white-space:pre}
.tx{color:var(--acc)}.rx{color:var(--on)}
.hint{color:var(--dim);font-size:.85rem}
.danger{background:#3a1715;border-color:var(--warn)}
.set form{display:grid;gap:8px;margin-top:10px}
.set form label{display:grid;gap:4px;font-size:.9rem}
.set form label.check{display:flex;align-items:center;gap:10px;min-height:44px}
.check input{width:22px;height:22px;margin:0;accent-color:var(--acc)}
.set p{margin:10px 0}
#wList{display:grid;grid-template-columns:minmax(0,1fr);gap:6px;margin-top:10px}
#wList button{display:flex;justify-content:space-between;align-items:center;gap:10px;text-align:left}
#wList span:first-child{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.msg{margin-top:10px}
.msg:empty{margin:0}  /* not hidden, or a screen reader may miss the text that appears */
[hidden]{display:none!important}
.warn{color:var(--warn);font-size:.9rem}
#uF{margin-top:10px}
input[type=file]{font-size:1rem;color:var(--fg);width:100%;min-height:48px;padding:6px 0}
input[type=file]::file-selector-button{background:#262a31;color:var(--fg);border:1px solid var(--line);border-radius:10px;padding:10px 14px;margin-right:10px;font:inherit}
progress{width:100%;height:12px;margin-top:10px;accent-color:var(--acc)}
.msg.bad{color:var(--warn)}
.msg.good{color:var(--on)}
</style>
</head><body>
<div id="toast" role="alert"></div>
<main>
<header>
  <span class="dot" id="link"></span><h1>Azur 851A</h1><span id="net" role="status"></span>
  <button id="power">Power</button>
</header>

<div class="card" id="err" role="alert"></div>

<div class="card ctl"><h2>Input</h2>
  <div class="grid" id="inputs"><div class="pair"><button id="inDn" aria-label="Previous input">&#9664;</button><button id="inUp" aria-label="Next input">&#9654;</button></div></div>
  <div class="row" style="margin-top:10px">
    <button id="bal">Balanced</button>
    <button id="tape">Tape Mon</button>
  </div>
</div>

<div class="card ctl"><h2>Balance &amp; Direct</h2>
  <div class="slider"><span>Balance</span><input type="range" id="balS" aria-label="Balance" min="0" max="16" value="8"><span class="val" id="balV">&ndash;</span><button id="balC" aria-label="Centre balance">C</button></div>
  <div class="row" style="margin-top:8px"><button id="direct">Direct</button><span class="hint" id="dirH">Bypasses the bass and treble knobs</span></div>
  <div class="hint" style="margin-top:8px">Bass and treble can only be set with the knobs on the amp, and only work while Direct is off.</div>
</div>

<details class="card"><summary>Speakers &amp; display</summary>
  <div class="row ctl">
    <div class="seg" id="spk" role="group" aria-label="Speakers"><button data-v="0">A</button><button data-v="1">A + B</button><button data-v="2">B</button></div>
    <div class="seg" id="lcd" role="group" aria-label="Display brightness"><button data-v="0">LCD off</button><button data-v="1">Dim</button><button data-v="2">Bright</button></div>
  </div>
</details>

<details class="card"><summary>Input names</summary><span class="hint">At most 8 plain letters, digits or signs, without , and #</span><div class="names" id="names"></div></details>

<details class="card set" id="wifiC"><summary>WiFi</summary>
  <div class="info" id="wInfo"></div>
  <div id="wMsg" class="msg" role="status"></div>
  <p class="warn" id="wLost" hidden>This network could not be saved, so the ESP32 will forget it at the next restart. Try connecting to it again.</p>
  <form id="uF">
    <label><span>Password of <span class="apn"></span></span><input type="password" id="uKey" maxlength="63" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="current-password" required></label>
    <span class="hint">The password of the ESP32's own network, not of your home WiFi and not the update password. <span id="uHint"></span></span>
    <label class="check"><input type="checkbox" data-show="uKey">Show password</label>
    <button>Unlock settings</button>
  </form>
  <div id="wAll" hidden>
  <p class="warn" id="wWarn">The <span class="apn"></span> password is still the default one, which anyone can look up. Change it below to protect these settings.</p>
  <details id="wSet"><summary>Choose WiFi network</summary>
    <p><button id="wScan">Search for networks</button></p>
    <div id="wList"></div>
    <form id="wF">
      <label>Network name<input type="text" id="wSsid" maxlength="32" autocomplete="off" autocapitalize="none" autocorrect="off" spellcheck="false" required></label>
      <label>Password<input type="password" id="wPass" maxlength="64" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="off" placeholder="Leave empty for an open network"></label>
      <label class="check"><input type="checkbox" data-show="wPass">Show password</label>
      <button id="wGo">Connect</button>
    </form>
  </details>
  <details><summary><span>Change <span class="apn"></span> password</span></summary>
    <p class="hint">For the ESP32's own network, which opens when your WiFi can't be reached. It also protects these settings. Devices using that network must rejoin with the new password.</p>
    <form id="apF">
      <label>New password<input type="password" id="apPass" minlength="8" maxlength="63" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="new-password" required></label>
      <label class="check"><input type="checkbox" data-show="apPass">Show password</label>
      <button>Save password</button>
    </form>
  </details>
  <details><summary>Factory reset</summary>
    <p class="hint">Forgets the WiFi network, the <span class="apn"></span> password and the input names, then restarts. Settings in the amplifier are not changed.</p>
    <button class="danger" id="fReset">Reset to factory defaults</button>
  </details>
  </div>
</details>

<details class="card"><summary>Status</summary>
  <div class="info" id="info"></div>
</details>

<details class="card" id="logC"><summary>Serial log</summary>
  <div id="log"></div>
  <form class="row" id="rawF" style="margin-top:8px">
    <input type="text" id="raw" aria-label="Raw command" maxlength="22" placeholder="#1,13,20" autocomplete="off">
    <button>Send</button><button type="button" id="ping">Ping amp</button>
  </form>
</details>

<details class="card set" id="fwC"><summary>Firmware update</summary>
  <p class="hint">This ESP32 runs the firmware of <span id="fwNow">&ndash;</span>.</p>
  <p id="fwOff" hidden>Updates from this page are switched off. Set <code>OTA_PASSWORD</code> in <code>secrets.h</code> and upload once with the USB cable.</p>
  <form id="fwF">
    <label>Firmware file (.bin)<input type="file" id="fwFile" accept=".bin" required></label>
    <label>Update password<input type="password" id="fwKey" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="off" required></label>
    <span class="hint">The <code>OTA_PASSWORD</code> from <code>secrets.h</code>, not the one of the WiFi section.</span>
    <label class="check"><input type="checkbox" data-show="fwKey">Show password</label>
    <button id="fwGo">Update</button>
  </form>
  <progress id="fwBar" max="100" value="0" aria-label="Sent" hidden></progress>
  <div id="fwMsg" class="msg" role="status"></div>
</details>
</main>

<div id="bar"><div class="ctl">
  <div class="vol"><span id="vol">&ndash;</span><span class="unit">dB</span></div>
  <span class="hint" id="volHint" hidden>Turn the volume knob on the amp a little to see the volume here</span>
  <input type="range" id="volS" min="0" max="96" value="0" disabled aria-label="Volume">
  <div id="volB">
    <button class="big" id="volDn" aria-label="Volume down" title="Tap for one step, hold to keep going">&minus;</button>
    <button class="big" id="mute">Mute</button>
    <button class="big" id="volUp" aria-label="Volume up" title="Tap for one step, hold to keep going">+</button>
  </div>
</div></div>

<script>
const $=id=>document.getElementById(id);
const NAMES=['Input 1','Input 2','Input 3','Input 4','Input 5','Input 6','Input 7','Tape Mon'];
let S={},since=0,polling=false,updating=false;
const editing={};

// Request that gives up, so a vanished ESP32 is noticed instead of waited for. The
// time limit includes the reply's contents, which can also get stuck half way.
async function req(url,opts={},ms=3000){
  const stop=new AbortController(),t=setTimeout(()=>stop.abort(),ms);
  try{
    const r=await fetch(url,{cache:'no-store',...opts,signal:stop.signal});
    return {ok:r.ok,status:r.status,text:await r.text()};
  }finally{clearTimeout(t);}
}
let toastT=0;
function toast(text){$('toast').textContent=text;clearTimeout(toastT);toastT=setTimeout(()=>$('toast').textContent='',5000);}

// Milliseconds, like Date.now(), but it never goes back when the clock of the phone is changed.
let lastT=0,skipped=0;
function clock(){const t=Date.now();if(t<lastT)skipped+=lastT-t;lastT=t;return t+skipped;}

// Commands go out one at a time, so they can't overtake each other. If the ESP32
// doesn't answer, the ones waiting are dropped instead of arriving late, except a
// stop. Resolves to true once the ESP32 has accepted the command, false if it
// didn't, null if a newer value took its place.
const LATEST=['volume','balance'];  // only the newest value matters
const form=o=>new URLSearchParams(Object.entries(o).filter(([,v])=>v!==undefined));
const queue=[];let sending=false;
const VOLUME=['volume','volstep','volup','voldown'];
// On a slow connection taps must not pile up: at most three wait, for at most a second.
// A stop goes first, and mute goes before any volume changes. Unmuting keeps its place:
// the volume may have been turned down for it.
function post(c,p={}){
  if(updating){toast('Wait until the firmware update is done.');return Promise.resolve(false);}
  return new Promise(done=>{
    if(c==='volhold'&&sending)return done(false);
    const last=queue[queue.length-1];
    if(last&&last.c===c&&LATEST.includes(c)){last.done(null);last.p={...p,was:last.p.was};last.done=done;}
    else{
      if(c==='volstep'){
        for(let i=queue.length;i--;)if(tooOld(queue[i]))skip(queue.splice(i,1)[0],i);
        const before=queue[queue.length-1];
        if(before&&before.c===c&&before.p.v!==p.v){queue.pop();before.done(null);return done(null);}  // one up, one down
        if(queue.filter(m=>m.c===c).length>=3){toast('Slow connection. Some taps were skipped.');return done(false);}
      }
      if(c==='mute')for(let i=queue.length;i--;)if(queue[i].c===c)queue.splice(i,1)[0].done(null);  // only the last one counts
      const at=c==='volstop'?0:c==='mute'&&p.v===1?queue.findIndex(m=>VOLUME.includes(m.c)):-1;
      queue.splice(at<0?queue.length:at,0,{c,p,done,t:clock()});
    }
    if(!sending)pump();
  });
}
const tooOld=m=>m.c==='volstep'&&clock()-m.t>1000;
function skip(m,at=0){toast('Slow connection. Some taps were skipped.');m.done(false);staysMuted(at);}
// Someone who turns the volume down and then unmutes doesn't want to unmute at the old
// volume. So if the change doesn't happen, forget the unmute that was waiting behind it.
function staysMuted(at){
  for(let i=queue.length;i-->at;)if(queue[i].c==='mute'&&queue[i].p.v===0){
    queue.splice(i,1)[0].done(false);toast('Not unmuted, because the volume change before it didn\u2019t work.');
  }
}
function dropWhere(test){
  for(let i=queue.length;i--;)if(test(queue[i])){queue.splice(i,1)[0].done(false);staysMuted(i);}
}
const dropQueued=(...names)=>dropWhere(m=>names.includes(m.c));
const louder=m=>m.c==='volup'||m.c==='volstep'&&m.p.v>0||m.c==='volume'&&m.p.v>m.p.was;
async function pump(){
  sending=true;
  while(queue.length){
    const m=queue.shift();let ok=false;
    if(tooOld(m)){skip(m);continue;}
    try{
      const r=await req('/api/cmd',{method:'POST',body:form({c:m.c,...m.p})},2000);
      ok=r.ok;if(!ok)toast(r.text);
      // The rest of a refused drag assumes that this change was made: cancel it too.
      if(!ok&&m.c==='volume')dropQueued('volume');
      if(!ok&&m.c==='mute'&&m.p.v===1)dropWhere(louder);  // it was meant to be muted by then
      if(!ok&&VOLUME.includes(m.c))staysMuted(0);
      if(ok&&m.c==='volstep'&&!queue.length)poll();  // a drag may follow: that starts from the new level
    }catch(e){
      toast('No answer from the ESP32. That tap may not have worked.');
      queue.splice(0).forEach(x=>x.c==='volstop'?queue.push(x):x.done(false));
    }
    m.done(ok);
  }
  sending=false;setTimeout(poll,150);
}

// The amp counts from 0 to 96, but normally shows that as -96 to 0 dB.
const fmtVol=v=>v<0?'\u2013':v<96?'\u2212'+(96-v):'0';
const sayVol=v=>$('volS').setAttribute('aria-valuetext',v<0?'unknown':fmtVol(v)+' dB');

const fmtBal=v=>v<0?'\u2013':v===8?'C':v<8?'L'+(8-v):'R'+(v-8);
const busy=id=>clock()-(editing[id]||0)<1500;
function ago(ms){if(ms<0)return'never';const s=Math.round(ms/1000);return s<60?s+'s ago':s<3600?Math.round(s/60)+'m ago':Math.round(s/3600)+'h ago';}
function fmtUp(s){const h=Math.floor(s/3600),m=Math.floor(s%3600/60);return h?h+'h '+m+'m':m+'m '+(s%60)+'s';}

// Inputs
for(let i=1;i<=7;i++){
  const b=document.createElement('button');b.id='in'+i;b.textContent=NAMES[i-1];
  b.onclick=()=>pickInput('input',{v:i},j=>j.input===i);  // the ESP32 remembers balanced / unbalanced
  $('inputs').appendChild(b);
}
// "Balanced" is about the current input, so it has to wait until the amp has reported a
// change of input. picking: the last change that was asked for, when that was accepted,
// and how to recognise it. That is not possible for next and previous, which may also
// come several at a time, so give those some time.
let picking=null;
async function pickInput(c,p,arrived){
  const mine=picking={arrived,at:Infinity,ms:arrived?2000:1200};$('bal').disabled=$('direct').disabled=true;  // both belong to the input
  mine.at=await post(c,p)?clock():0;
}
const inputSettled=j=>picking.at<Infinity&&(picking.arrived&&picking.arrived(j)||clock()-picking.at>picking.ms);
$('bal').onclick=()=>{
  if(picking)return;
  const v=S.input,b=S.inputBalanced===1?0:1;
  pickInput('input',{v,b},j=>j.input===v&&j.inputBalanced===b);
};
[['inUp','inputup'],['inDn','inputdown']].forEach(([id,c])=>$(id).onclick=()=>pickInput(c,{}));

// A key that is held down repeats. That would switch things on and off, and pile up volume
// steps that keep going after it is released.
document.addEventListener('keydown',e=>{if(e.repeat&&(e.key==='Enter'||e.key===' ')&&e.target.tagName==='BUTTON')e.preventDefault();});

// Toggles
// Remember what was asked for until the amp reports it, so that a quick second tap
// switches back instead of asking for the same again. Until the amp has reported a
// setting at all, taps alternate between on and off.
const TOGGLES=['power','mute','tape','direct'],asked={};
async function toggle(k){
  const now=asked[k]?asked[k].v:S[k],mine=asked[k]={v:now===1?0:1,t:clock()};
  if(await post(k,{v:mine.v})===false&&asked[k]===mine)delete asked[k];
}
TOGGLES.forEach(k=>$(k).onclick=()=>toggle(k));
// A browser doesn't count it as a click if the finger moved. For Mute it should count.
(()=>{
  const b=$('mute');let done=0;
  b.onclick=()=>{if(clock()-done>700)toggle('mute');};
  b.addEventListener('pointerup',e=>{
    const r=b.getBoundingClientRect();
    if(e.pointerType!=='touch'||e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)return;
    done=clock();toggle('mute');
  });
})();
document.querySelectorAll('#spk button').forEach(b=>b.onclick=()=>post('speakers',{v:b.dataset.v}));
document.querySelectorAll('#lcd button').forEach(b=>b.onclick=()=>post('lcd',{v:b.dataset.v}));
$('balC').onclick=()=>{editing.balS=0;post('balance',{v:8});};

// All sliders move by the distance dragged, from the current value. Touching the track does
// nothing, so a stray tap or scrolling the page can't make the volume or the balance jump.
//   shown()        the value that the ESP32 reported, or less than 0
//   change(v,was)  sends a new value
//   keysJump       Home and End go all the way
// Returns a function that ends a drag, and tells if there was one.
function dragSlider(id,shown,change,keysJump=false){
  const s=$(id);const down=new Set();let g=null,cur=+s.value,ended=0,rise=0,riseT=0,keyT=0;
  const latest=()=>{const v=shown();return v>=0&&!busy(id)?v:cur;};
  const set=v=>{
    v=Math.max(0,Math.min(+s.max,v));if(v===cur)return;
    const was=cur;cur=v;editing[id]=clock();change(v,was);
  };
  s.addEventListener('pointerdown',e=>{
    if(e.button)return;
    down.add(e.pointerId);s.setPointerCapture(e.pointerId);if(g||s.disabled)return;
    cur=+s.value;g={id:e.pointerId,x:e.clientX,y:e.clientY,w:innerWidth};
  });
  s.addEventListener('pointermove',e=>{
    if(!g||e.pointerId!==g.id)return;
    if(innerWidth!==g.w)return stop();  // the phone was rotated: the distance means nothing now
    if(g.from===undefined){
      // A finger first has to show that it isn't scrolling the page
      const dx=Math.abs(e.clientX-g.x),dy=Math.abs(e.clientY-g.y);
      if(e.pointerType==='touch'){if(dx<8||dx<dy)return;g.x=e.clientX;}
      g.from=cur=latest();
    }
    set(Math.round(g.from+(e.clientX-g.x)*s.max/Math.max(100,s.clientWidth-16)));s.value=cur;
  });
  const stop=()=>{g=null;ended=clock();s.value=cur;};
  const end=e=>{if(down.delete(e.pointerId))ended=clock();if(g&&e.pointerId===g.id)stop();};
  ['pointerup','pointercancel','lostpointercapture'].forEach(n=>s.addEventListener(n,end));
  // The browser's own idea of the position: overruled as long as a finger or mouse button is
  // down, also after the drag was cancelled. Otherwise (keyboard,
  // screen reader) accepted in small steps only, and up by at most 30 for a key that is held.
  s.addEventListener('keydown',()=>{keyT=clock();down.clear();});
  s.addEventListener('input',()=>{
    if(!g)cur=latest();
    if(!g&&!down.size&&!s.disabled&&clock()-ended>700){
      if(clock()-riseT>400)rise=0;
      const up=s.value-cur;riseT=clock();
      if(keysJump&&clock()-keyT<200||Math.abs(up)<=10&&(up<0||(rise+=up)<=30))set(+s.value);
    }
    s.value=cur;
  });
  return ()=>{const active=!!g;g=null;ended=clock();editing[id]=0;return active;};
}
dragSlider('balS',()=>S.balance,v=>{
  $('balV').textContent=fmtBal(v);$('balS').setAttribute('aria-valuetext',fmtBal(v));post('balance',{v});
},true);

// Each volume change says which level it started from ("was"), so the ESP32 can refuse it
// if that is no longer true.
const dropDrag=dragSlider('volS',()=>S.volTarget,(v,was)=>{
  $('vol').textContent=fmtVol(v);sayVol(v);
  post('volume',{v,was}).then(ok=>{if(ok===false)dropDrag();});
});

// Volume buttons: tap = one step, hold = keep stepping. The ESP32 does the
// stepping and stops when the keep-alives stop.
let quieterT=0;  // when someone last pressed −
function volButton(button,dir){
  const b=$(button),start=dir>0?'volup':'voldown';let holdT=0,keep=0,finger=null,ended=0,id=0;
  const atLimit=()=>{if(dir<0)quieterT=clock();else if(S.volTarget>=S.volLimit&&S.mute!==1&&clock()-quieterT>1500)toast('This is the highest volume that is allowed here ('+fmtVol(S.volLimit)+' dB).');};
  b.oncontextmenu=e=>e.preventDefault();
  // Keyboard and screen reader: one step per press.
  b.onclick=e=>{
    if(e.detail&&window.PointerEvent||finger!==null||clock()-ended<700)return;  // a touch, already handled
    atLimit();editing.volS=0;post('volstep',{v:dir});
  };
  b.addEventListener('pointerdown',e=>{
    if(finger!==null||e.button)return;  // a second finger must not start another timer
    e.preventDefault();finger=e.pointerId;b.setPointerCapture(finger);editing.volS=0;atLimit();
    holdT=setTimeout(()=>{
      // The number tells this hold from that of another phone, also after a stop got lost.
      holdT=0;id=1+Math.floor(Math.random()*2e9);post(start,{id});
      keep=setInterval(()=>post('volhold',{id}),250);
    },350);
  });
  const end=tap=>{
    if(finger===null)return;
    finger=null;ended=clock();clearInterval(keep);
    if(holdT){clearTimeout(holdT);holdT=0;if(tap)post('volstep',{v:dir});}
    else{
      // A start that is still waiting must not go out after the button was released.
      // It was a slow tap, so make it one step.
      const i=queue.findIndex(m=>m.c===start);
      if(i>=0&&tap)Object.assign(queue[i],{c:'volstep',p:{v:dir},t:clock()});
      else if(i>=0){queue.splice(i,1)[0].done(false);staysMuted(i);}
      else post('volstop',{id});
    }
  };
  b.addEventListener('pointerup',e=>{if(e.pointerId===finger)end(true);});
  ['pointercancel','lostpointercapture'].forEach(n=>b.addEventListener(n,e=>{if(e.pointerId===finger)end(false);}));
  document.addEventListener('visibilitychange',()=>end(false));
  ['blur','pagehide'].forEach(n=>addEventListener(n,()=>end(false)));
}
volButton('volUp',1);
volButton('volDn',-1);

// Input names
for(let i=1;i<=8;i++){
  const l=document.createElement('label');l.textContent=i<=7?'Input '+i:'Tape';l.htmlFor='nm'+i;
  const row=document.createElement('div');row.className='row';
  const t=document.createElement('input');t.type='text';t.maxLength=8;t.id='nm'+i;
  const b=document.createElement('button');b.textContent='Save';
  b.setAttribute('aria-label','Save name of '+l.textContent);
  t.oninput=()=>t.edited=true;  // keep it until it is saved
  t.onkeydown=e=>{if(e.key==='Enter')b.click();};
  b.onclick=async()=>{
    const n=t.value.trim();
    t.blur();  // or the phone's keyboard may cover a message
    if(!await post('name',{i,n}))return;
    if(t.value.trim()===n)t.edited=false;
    b.textContent='Saved';setTimeout(()=>b.textContent='Save',2000);
  };
  row.append(t,b);$('names').append(l,row);
}

// Raw commands
$('rawF').onsubmit=e=>{e.preventDefault();const v=$('raw').value.trim();if(v)post('raw',{s:v});};
$('ping').onclick=()=>post('versions');
$('logC').ontoggle=()=>{$('log').scrollTop=$('log').scrollHeight;};

// WiFi setup
let W={},wPrevTrial='',wKey='',scanning=false,picked={};  // wKey: the password, once it was accepted
const wReq=(path,body)=>req(path,{method:body?'POST':'GET',headers:{'X-Azur851A':'1'},body:body&&form({key:wKey,...body})});
// Messages appear right below the button that was pressed, and are scrolled into view.
let wUsed=false;
function wPlace(e,used=true){e.after($('wMsg'));wUsed=used;}
function wMsg(text,cls=''){
  const m=$('wMsg');if(m.textContent===text&&m.className==='msg '+cls)return;
  m.textContent=text;m.className='msg '+cls;
  if(text&&wUsed)m.scrollIntoView({block:'nearest'});
}
function wLock(key){wKey=key;$('uF').hidden=!!key;$('wAll').hidden=!key;wPlace($('wInfo'),!key);}
document.querySelectorAll('#wAll details').forEach(d=>d.addEventListener('toggle',()=>{if(!d.open&&d.contains($('wMsg')))wPlace($('wInfo'),false);}));
// Returns the reply, or nothing after showing what went wrong.
async function wPost(path,body={}){
  wMsg('');  // so that the same answer twice is still seen as an answer
  try{
    const r=await wReq(path,body);if(r.ok)return r;
    if(r.status===401)wLock('');
    wMsg(r.text,'bad');
  }catch(e){wMsg('No answer from the ESP32, try again.','bad');}
}
$('uF').onsubmit=async e=>{
  e.preventDefault();const key=$('uKey').value;
  if(await wPost('/api/wifi/unlock',{key})){wMsg('');wLock(key);$('uKey').value='';wPoll();}
};
const SOON=[' switches off in a minute.',' still uses the old one until it switches off in a minute.'];
function wRender(j){
  const first=W.ssid===undefined;W=j;
  document.querySelectorAll('.apn').forEach(e=>e.textContent=j.apSsid);
  const rows=[['Network',j.connected?j.ssid:j.ssid?j.ssid+' (not connected)':'Not set up']];
  if(j.connected)rows.push(['Address','http://'+j.ip],['Name','http://'+j.host+'.local']);
  rows.push([j.apSsid,(j.ap?'On':'Off')+(j.apOld?', old password until it switches off':j.apDefault?', default password':'')]);
  fillRows($('wInfo'),rows);
  if(first&&!j.ssid){$('err').after($('wifiC'));$('wifiC').open=$('wSet').open=true;}  // first start: setup comes first
  $('wGo').disabled=j.trial==='running';setText($('wGo'),j.trial==='running'?'Connecting\u2026':'Connect');$('wScan').disabled=scanning||j.trial==='running';
  setText($('uHint'),j.apDefault?'It is still the default one from the README.':'It was changed on this page, so it is no longer the default one. Forgot it? Hold the BOOT button of the ESP32 for 10 seconds: that erases all its settings.');
  $('wWarn').hidden=!j.apDefault||!j.ssid;$('wLost').hidden=!j.unsaved;
  if(j.trial!==wPrevTrial){
    if(j.trial==='running')wMsg('Connecting to '+j.trialSsid+'\u2026 This page may lose contact for a moment. If it doesn\u2019t come back, join that network on this device and open http://'+j.host+'.local.');
    else if(j.trial==='ok'&&j.connected&&(j.ap||!first))wMsg('Connected to '+j.trialSsid+'. Join that network on this device, then open http://'+j.ip+' or http://'+j.host+'.local. '+(j.ap?j.apSsid+SOON[0]:''),'good');
    else if(j.trial==='failed'&&!(first&&j.connected))wMsg(j.trialSsid+': '+j.trialError,'bad');
    else if(!j.trial&&wPrevTrial)wMsg('');  // connected before, but not any more
    if(j.trial==='ok')$('wPass').value='';
    wPrevTrial=j.trial;
  }
  if(!j.ap)SOON.forEach(t=>{const m=$('wMsg');if(m.textContent.endsWith(j.apSsid+t))m.textContent=m.textContent.slice(0,-(j.apSsid+t).length);});
}
async function wPoll(){
  if(document.hidden||updating)return;
  try{const r=await wReq('/api/wifi');if(r.ok)wRender(JSON.parse(r.text));}catch(e){}
}
$('wScan').onclick=async()=>{
  if(scanning)return;
  wMsg('');wPlace($('wScan'));let started=false;
  const b=$('wScan'),list=$('wList');scanning=b.disabled=true;b.textContent='Searching\u2026';list.textContent='';
  let j=null;
  for(let i=0;i<15;i++){
    try{
      const r=await wReq('/api/wifi/scan',started?{}:{start:1});
      if(!r.ok){if(r.status===401)wLock('');wMsg(r.text,'bad');j=null;break;}
      started=true;j=JSON.parse(r.text);if(!j.scanning)break;
    }catch(e){}
    await new Promise(r=>setTimeout(r,1000));
  }
  scanning=b.disabled=false;b.textContent='Search again';
  if(!j||j.scanning||j.failed||!j.networks.length){list.textContent=j&&j.busy?'The ESP32 is busy connecting. Try again in a moment.':j&&!j.scanning&&!j.failed?'No networks found.':'Search failed, try again.';return;}
  j.networks.forEach(n=>{
    const e=document.createElement('button'),a=document.createElement('span'),s=document.createElement('span');
    a.textContent=n.s;s.className='hint';s.textContent=(n.r>-60?'Strong':n.r>-75?'Good':'Weak')+(n.e?'':', open');
    e.append(a,s);e.onclick=()=>{
      list.querySelectorAll('button').forEach(x=>x.classList.toggle('active',x===e));
      $('wSsid').value=n.s;$('wPass').value='';
      picked={name:n.s,shown:$('wSsid').value};  // a text field drops line breaks, which a name may contain
      if(n.e)$('wPass').focus();
    };
    list.append(e);
  });
};
$('wSsid').oninput=()=>picked={};
$('wF').onsubmit=async e=>{
  e.preventDefault();unfocus();wPlace($('wF'));
  const typed=$('wSsid').value,ssid=typed===picked.shown?picked.name:typed;
  if(await wPost('/api/wifi/connect',{ssid,pass:$('wPass').value})){wPrevTrial='';wPoll();}  // until now the result was that of an earlier try
};
$('apF').onsubmit=async e=>{
  e.preventDefault();unfocus();wPlace($('apF'));
  const key=$('apPass').value;
  if(await wPost('/api/wifi/ap',{pass:key})){wKey=key;$('apPass').value='';await wPoll();wMsg('Password saved. '+(W.apOld?W.apSsid+SOON[1]:'If this device is on '+W.apSsid+', rejoin with the new password.'),'good');}
};
$('fReset').onclick=async()=>{
  if(!confirm('Erase the WiFi network, the '+W.apSsid+' password and all input names?'))return;
  wPlace($('fReset'));
  if(await wPost('/api/factory-reset',{confirm:1})){wMsg('Reset done. Join the '+W.apSsid+' network with the default password and open http://192.168.4.1','good');}
};
document.querySelectorAll('[data-show]').forEach(c=>c.onchange=()=>{$(c.dataset.show).type=c.checked?'text':'password';});

// Firmware update. The ESP32 does nothing else meanwhile, so the page doesn't ask it anything.
function fwMsg(text,cls=''){const m=$('fwMsg');setText(m,text);m.className='msg '+cls;if(text)m.scrollIntoView({block:'nearest'});}
// What is wrong with the file, or nothing. With the one for USB the ESP32 could not start any more.
function fwProblem(data){
  if(data[0]!=='\xE9'||!data.includes('Azur 851A ESP32 remote'))return'This is not firmware for this remote.';
  return data.startsWith('2T\xCD\xAB',32)?'':'This is the complete file for the USB cable (address 0x0). Choose the file for updates instead.';
}
// Not fetch(), because that can't tell how much has been sent. Resolves to the reply, or to
// nothing if there was none.
function fwSend(file,headers){
  return new Promise(done=>{
    const x=new XMLHttpRequest();x.open('POST','/api/update');x.timeout=300000;
    for(const [k,v] of Object.entries(headers))x.setRequestHeader(k,v);
    x.upload.onprogress=e=>{$('fwBar').value=e.loaded*100/file.size;if(e.loaded>=file.size)fwMsg('Checking the new firmware\u2026');};
    x.onload=()=>done({ok:x.status===200,text:x.responseText});x.onerror=x.ontimeout=x.onabort=()=>done();
    x.send(file);
  });
}
// Waits until the ESP32 answers again. Resolves to its state, or nothing if it takes too long.
async function fwBack(restarted){
  for(let i=0;i<30;i++){
    await new Promise(r=>setTimeout(r,2000));
    try{const r=await req('/api/state');if(r.ok){const j=JSON.parse(r.text);if(!restarted||j.uptime<60)return j;}}catch(e){}
  }
}
$('fwF').onsubmit=async e=>{
  e.preventDefault();if(updating)return;
  unfocus();fwMsg('');
  const file=$('fwFile').files[0];if(!file)return fwMsg('Choose a file first.','bad');
  const headers={'X-Azur851A':'1','X-Update-Key':encodeURIComponent($('fwKey').value)};
  updating=$('fwGo').disabled=true;let done=false;
  try{
    let data;
    try{data=new TextDecoder('latin1').decode(await new Response(file.slice(0,4e6)).arrayBuffer());}
    catch(x){return fwMsg('This file can\u2019t be read. Choose it again.','bad');}
    const wrong=fwProblem(data);if(wrong)return fwMsg(wrong,'bad');
    const check=await req('/api/update/check',{method:'POST',headers},5000);if(!check.ok)return fwMsg(check.text,'bad');
    const up=JSON.parse((await req('/api/state')).text).uptime;
    $('fwBar').value=0;$('fwBar').hidden=false;fwMsg('Sending the firmware. Keep this page open and the ESP32 on.');
    const r=await fwSend(file,{...headers,'Content-Type':'application/octet-stream'});
    $('fwBar').hidden=true;
    if(r&&!r.ok)return fwMsg(r.text,'bad');
    fwMsg(r?'Installed. The ESP32 restarts\u2026':'The connection was lost. Looking for the ESP32\u2026');
    const j=await fwBack(!!r);
    if(!j)return fwMsg('The ESP32 doesn\u2019t answer. Check that this device is on the same WiFi network and reload the page. If that doesn\u2019t help, use the USB cable.','bad');
    if(!r&&j.uptime>=up||j.built&&!data.includes(j.built))return fwMsg('The update did not finish. The old firmware is still running, so just try again.','bad');
    done=true;S.built=j.built;fwMsg('Update done. The ESP32 now runs the firmware of '+(j.built||'an older version')+'.','good');$('fwKey').value='';
    setTimeout(()=>location.reload(),4000);  // the new firmware may have a new page
  }catch(e){fwMsg('No answer from the ESP32, try again.','bad');}
  finally{updating=false;$('fwGo').disabled=done;$('fwBar').hidden=true;}
};
addEventListener('beforeunload',e=>{if(updating){e.preventDefault();e.returnValue='';}});

setInterval(()=>{if(W.ssid===undefined||W.trial==='running'||$('wifiC').open)wPoll();},2000);
wPoll();

function setSlider(id,valId,v,fmt){
  if(busy(id))return;
  if(v>=0)$(id).value=v;
  $(valId).textContent=fmt(v);$(id).setAttribute('aria-valuetext',v<0?'unknown':fmt(v));
}
function unfocus(){const e=document.activeElement;if(e&&e.blur)e.blur();}  // brings the volume bar back after typing
function setText(e,s){if(e.textContent!==s)e.textContent=s;}  // no repeated announcements
// Only touches what changed, so that text can be selected and copied.
function fillRows(e,rows){
  const link=v=>v.startsWith('http://');
  if(e.children.length!==rows.length*2||rows.some(([,v],i)=>!!e.children[i*2+1].href!==link(v))){
    e.textContent='';
    rows.forEach(([,v])=>e.append(document.createElement('span'),document.createElement(link(v)?'a':'span')));
  }
  rows.forEach(([k,v],i)=>{
    const value=e.children[i*2+1];
    setText(e.children[i*2],k);setText(value,v);if(link(v)&&value.getAttribute('href')!==v)value.href=v;
  });
}
function press(e,on){e.classList.toggle('active',on);e.setAttribute('aria-pressed',on);}
function seg(id,v){document.querySelectorAll('#'+id+' button').forEach(b=>press(b,+b.dataset.v===v));}

// Only drag from a level that is certain, not from an old or changing one.
function volUsable(yes){
  if(!yes){
    if(!$('volS').disabled&&dropDrag())toast('The volume is not certain at the moment. Let go and try again.');
    dropQueued('volume');
  }
  $('volS').disabled=!yes;
}

function render(j){
  if(j.seq<since){since=0;$('log').textContent='';}
  // What was asked for while the amp didn't answer says nothing about how it came back.
  if(S.noReply&&!j.noReply)TOGGLES.forEach(k=>delete asked[k]);
  if(S.input!==j.input)delete asked.direct;
  if(S.built&&j.built&&S.built!==j.built)setTimeout(()=>location.reload(),1000);  // updated from elsewhere
  S=j;
  document.body.classList.toggle('standby',j.power===0);
  const link=$('link'),ok=j.rxAge>=0&&!j.noReply;
  link.className='dot'+(ok?' ok':'');
  link.title=j.rxAge>=0?'Last message from amp '+ago(j.rxAge):'Nothing received from the amp yet - check wiring';
  setText($('net'),j.storeError?'The ESP32 can\u2019t save settings':ok?'':j.noReply?(j.power===0?'Standby, not answering':'No reply from the amp'):'Nothing from the amp yet');

  const p=$('power');
  p.classList.toggle('on',j.power===1);
  setText(p,j.power===1?'\u23FB On':j.power===0?'\u23FB Standby':'\u23FB Power');

  $('volS').max=j.volLimit;
  // volTarget is the level that changes start from, volume the last one the amp reported.
  const certain=j.volTarget>=0,level=certain?j.volTarget:j.volume;
  volUsable(certain);
  const ask=ok&&level<0&&!j.ramp&&j.power!==0;  // nothing known yet, and the amp is there to be asked
  $('volHint').hidden=!ask;$('volS').hidden=ask;
  if(!busy('volS')||!certain){
    setText($('vol'),fmtVol(level));sayVol(level);
    $('vol').classList.toggle('up',j.ramp>0);$('vol').classList.toggle('down',j.ramp<0);
    $('volS').value=Math.max(level,0);
  }
  press($('mute'),j.mute===1);

  TOGGLES.forEach(k=>{const a=asked[k];if(a&&j[k]>=0&&(j[k]===a.v||clock()-a.t>2000))delete asked[k];});
  for(let i=1;i<=7;i++){const b=$('in'+i);setText(b,j.names[i-1]||NAMES[i-1]);press(b,j.input===i);}
  const bal=$('bal');
  if(picking&&inputSettled(j))picking=null;
  const hasBal=j.input===1||j.input===2;
  bal.disabled=!hasBal||!!picking;
  press(bal,hasBal&&j.inputBalanced===1);
  press($('tape'),j.tape===1);$('tape').textContent=j.names[7]||NAMES[7];

  setSlider('balS','balV',j.balance,fmtBal);
  press($('direct'),j.direct===1);$('direct').disabled=!!picking;
  setText($('dirH'),j.direct<0&&j.input>0?'Not known yet for this input':'Bypasses the bass and treble knobs');
  seg('spk',j.speakers);
  seg('lcd',j.lcd);

  for(let i=1;i<=8;i++){const t=$('nm'+i);if(!t.edited&&document.activeElement!==t)t.value=j.names[i-1]||'';}

  setText($('fwNow'),j.built||'\u2013');$('fwOff').hidden=j.update!==0;$('fwF').hidden=j.update===0;

  const e=$('err');
  if(j.error>0&&j.errorAge>=0&&j.errorAge<120000){e.style.display='block';setText(e,'Amplifier reported: '+j.errorText+(j.errorAge<60000?'':' (a minute ago)'));}
  else e.style.display='none';

  const abus=j.abus<0?'\u2013':j.abus===8?j.names[7]||NAMES[7]:(j.names[j.abus-1]||'Input '+j.abus);
  const rows=[
    ['Headphones',j.headphones<0?'\u2013':j.headphones?'Plugged in':'Not plugged in'],
    ['A-BUS source',abus],
    ['Amp software',j.sw||'\u2013'],
    ['Protocol',j.proto||'\u2013'],
    ['Last amp message',ago(j.rxAge)],
    ['WiFi signal',j.rssi?j.rssi+' dBm':'\u2013'],
    ['ESP32 uptime',fmtUp(j.uptime)]
  ];
  fillRows($('info'),rows);

  const log=$('log');
  const atBottom=log.scrollTop+log.clientHeight>=log.scrollHeight-4;
  j.log.forEach(l=>{
    const d=document.createElement('div');d.className=l.x?'tx':'rx';
    d.textContent=(l.t/1000).toFixed(1).padStart(8)+(l.x?'  >> ':'  << ')+l.l;
    log.append(d);
  });
  while(log.childElementCount>200)log.firstChild.remove();
  if(atBottom)log.scrollTop=log.scrollHeight;
  since=j.seq;
}

let misses=0;
async function poll(){
  if(polling||document.hidden||updating)return;
  polling=true;
  try{
    const r=await req('/api/state?since='+since);
    if(!r.ok)throw 0;
    render(JSON.parse(r.text));misses=0;
  }catch(e){misses++;}
  finally{polling=false;}
  const offline=misses>1;  // one lost request is no reason for alarm
  document.body.classList.toggle('offline',offline);
  if(misses)volUsable(false);
  if(offline){setText($('net'),'No connection to the ESP32');$('link').className='dot';}
}
// Closing the phone's keyboard with its own button leaves the text field focused, and then
// the volume bar would stay hidden.
if(window.visualViewport){
  let keyboard=false;
  visualViewport.addEventListener('resize',()=>{
    const open=visualViewport.height*visualViewport.scale<innerHeight*.8;
    if(keyboard&&!open)unfocus();
    keyboard=open;
  });
}
setInterval(poll,1000);
document.addEventListener('visibilitychange',()=>{if(document.hidden)dropQueued(...VOLUME);poll();wPoll();});
poll();
</script>
</body></html>
)rawliteral";
