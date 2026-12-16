#pragma once
#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#111316">
<title>Azur 851A</title>
<style>
:root{--bg:#111316;--card:#1b1e23;--line:#2a2e35;--fg:#e8e8e8;--dim:#8a9099;--acc:#4ea1ff;--on:#3ccf6e;--warn:#ff5f56}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:720px;margin:0 auto;padding:12px}
header{display:flex;align-items:center;gap:10px;padding:6px 0 12px}
h1{font-size:1.2rem;margin:0}
#net{flex:1;color:var(--warn);font-size:.85rem}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:12px}
.card h2{font-size:.75rem;text-transform:uppercase;letter-spacing:.08em;color:var(--dim);margin:0 0 10px}
button{background:#262a31;color:var(--fg);border:1px solid var(--line);border-radius:8px;padding:10px 12px;font-size:.95rem;cursor:pointer;touch-action:manipulation;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
button:active{filter:brightness(1.35)}
button:disabled{opacity:.35;cursor:default}
button.active{background:var(--acc);border-color:var(--acc);color:#fff}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(105px,1fr));gap:8px}
.seg{display:flex;flex:1;min-width:200px}
.seg button{flex:1;border-radius:0;margin-left:-1px}
.seg button:first-child{border-radius:8px 0 0 8px;margin-left:0}
.seg button:last-child{border-radius:0 8px 8px 0}
.vol{font-size:3.4rem;font-weight:600;text-align:center;font-variant-numeric:tabular-nums;line-height:1.1}
input[type=range]{width:100%;accent-color:var(--acc)}
.slider{display:grid;grid-template-columns:64px 1fr 40px 44px;gap:8px;align-items:center;margin:4px 0}
.val{text-align:right;font-variant-numeric:tabular-nums}
.big{flex:1;font-size:1.5rem;padding:14px}
.dot{width:11px;height:11px;border-radius:50%;background:var(--warn);flex:none}
.dot.ok{background:var(--on)}
#power{min-width:96px}
#power.on{background:var(--on);border-color:var(--on);color:#06130a}
#mute.active{background:var(--warn);border-color:var(--warn)}
.standby .ctl{opacity:.45}
#err{display:none;background:#3a1715;border-color:var(--warn)}
.info{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;font-size:.9rem}
.info span:nth-child(odd){color:var(--dim)}
details{margin-top:12px}
summary{cursor:pointer;color:var(--dim)}
.names{display:grid;grid-template-columns:auto 1fr;gap:6px 10px;align-items:center;margin-top:10px}
.names .row{flex-wrap:nowrap}
input[type=text]{background:#0f1114;color:var(--fg);border:1px solid var(--line);border-radius:8px;padding:9px;font-size:.95rem;min-width:0;flex:1}
#log{background:#0b0c0e;border-radius:8px;padding:8px;height:170px;overflow:auto;font:12px ui-monospace,Consolas,monospace;white-space:pre}
.tx{color:var(--acc)}.rx{color:var(--on)}
.hint{color:var(--dim);font-size:.85rem}
</style>
</head><body>
<main>
<header>
  <span class="dot" id="link"></span><h1>Azur 851A</h1><span id="net"></span>
  <button id="power">Power</button>
</header>

<div class="card" id="err"></div>

<div class="card ctl"><h2>Volume</h2>
  <div class="vol" id="vol">&ndash;</div>
  <input type="range" id="volS" min="0" max="96" value="0">
  <div class="row" style="margin-top:10px">
    <button class="big" id="volDn">&minus;</button>
    <button class="big" id="mute">Mute</button>
    <button class="big" id="volUp">+</button>
  </div>
  <div class="hint" style="margin-top:6px">Tap &minus;/+ for one step, hold to ramp.</div>
</div>

<div class="card ctl"><h2>Input</h2>
  <div class="grid" id="inputs"></div>
  <div class="row" style="margin-top:10px">
    <button id="bal">Balanced</button>
    <button id="tape">Tape Monitor</button>
    <span style="flex:1"></span>
    <button id="inDn">&#9664;</button><button id="inUp">&#9654;</button>
  </div>
</div>

<div class="card ctl"><h2>Tone &amp; Balance</h2>
  <div class="slider"><span>Bass</span><input type="range" id="bassS" min="0" max="30" value="15"><span class="val" id="bassV">&ndash;</span><button data-reset="bass">0</button></div>
  <div class="slider"><span>Treble</span><input type="range" id="trebS" min="0" max="30" value="15"><span class="val" id="trebV">&ndash;</span><button data-reset="treble">0</button></div>
  <div class="slider"><span>Balance</span><input type="range" id="balS" min="0" max="16" value="8"><span class="val" id="balV">&ndash;</span><button data-reset="balance">C</button></div>
  <div class="row" style="margin-top:8px"><button id="direct">Direct</button><span class="hint">Bypasses the tone controls</span></div>
</div>

<div class="card ctl"><h2>Speakers &amp; Display</h2>
  <div class="row">
    <div class="seg" id="spk"><button data-v="0">A</button><button data-v="1">A + B</button><button data-v="2">B</button></div>
    <div class="seg" id="lcd"><button data-v="0">LCD Off</button><button data-v="1">Dim</button><button data-v="2">Bright</button></div>
  </div>
</div>

<div class="card"><h2>Status</h2>
  <div class="info" id="info"></div>
  <details><summary>Rename inputs</summary><div class="names" id="names"></div></details>
</div>

<div class="card"><h2>Serial log</h2>
  <div id="log"></div>
  <form class="row" id="rawF" style="margin-top:8px">
    <input type="text" id="raw" placeholder="#1,13,20" autocomplete="off">
    <button>Send</button><button type="button" id="ping">Ping amp</button>
  </form>
</div>
</main>

<script>
const $=id=>document.getElementById(id);
const NAMES=['Input 1','Input 2','Input 3','Input 4','Input 5','Input 6','Input 7','Tape Mon'];
let S={},since=0,polling=false;
const editing={};
const balPref=JSON.parse(localStorage.balPref||'{}');

function post(c,p={}){
  return fetch('/api/cmd',{method:'POST',body:new URLSearchParams({c,...p})})
    .then(r=>r.ok?null:r.text().then(t=>alert(t)))
    .catch(()=>{})
    .finally(()=>setTimeout(poll,150));
}

const fmtVol=v=>v<0?'\u2013':String(v);
const fmtTone=v=>v<0?'\u2013':(v>15?'+':'')+(v-15);
const fmtBal=v=>v<0?'\u2013':v===8?'C':v<8?'L'+(8-v):'R'+(v-8);
const busy=id=>Date.now()-(editing[id]||0)<1500;
function ago(ms){if(ms<0)return'never';const s=Math.round(ms/1000);return s<60?s+'s ago':s<3600?Math.round(s/60)+'m ago':Math.round(s/3600)+'h ago';}
function fmtUp(s){const h=Math.floor(s/3600),m=Math.floor(s%3600/60);return h?h+'h '+m+'m':m+'m '+(s%60)+'s';}

// Inputs
for(let i=1;i<=7;i++){
  const b=document.createElement('button');b.id='in'+i;b.textContent=NAMES[i-1];
  b.onclick=()=>post('input',{v:i,b:(i<=2&&balPref[i])?1:0});
  $('inputs').appendChild(b);
}
$('bal').onclick=()=>{
  const i=S.input;if(i!==1&&i!==2)return;
  balPref[i]=S.inputBalanced!==1;localStorage.balPref=JSON.stringify(balPref);
  post('input',{v:i,b:balPref[i]?1:0});
};
$('inUp').onclick=()=>post('inputup');
$('inDn').onclick=()=>post('inputdown');

// Toggles
$('power').onclick=()=>post('power',{v:S.power===1?0:1});
$('mute').onclick=()=>post('mute',{v:S.mute===1?0:1});
$('tape').onclick=()=>post('tape',{v:S.tape===1?0:1});
$('direct').onclick=()=>post('direct',{v:S.direct===1?0:1});
document.querySelectorAll('#spk button').forEach(b=>b.onclick=()=>post('speakers',{v:b.dataset.v}));
document.querySelectorAll('#lcd button').forEach(b=>b.onclick=()=>post('lcd',{v:b.dataset.v}));
document.querySelectorAll('[data-reset]').forEach(b=>b.onclick=()=>post(b.dataset.reset,{v:b.dataset.reset==='balance'?8:15}));

// Sliders: throttled while dragging, final value on release
function slider(id,valId,cmd,fmt){
  const s=$(id);let timer=0,last=0;
  const send=()=>{last=Date.now();post(cmd,{v:s.value});};
  s.addEventListener('input',()=>{
    editing[id]=Date.now();$(valId).textContent=fmt(+s.value);
    clearTimeout(timer);
    if(Date.now()-last>200)send();else timer=setTimeout(send,200);
  });
  s.addEventListener('change',()=>{clearTimeout(timer);send();editing[id]=Date.now();});
}
slider('volS','vol','volume',fmtVol);
slider('bassS','bassV','bass',fmtTone);
slider('trebS','trebV','treble',fmtTone);
slider('balS','balV','balance',fmtBal);

// Volume buttons: tap = one step, hold = ramp (with keep-alives for the ESP32 watchdog)
function volButton(id,dir){
  const b=$(id);let holdT=0,keep=0,ramping=false,down=false;
  b.oncontextmenu=e=>e.preventDefault();
  b.addEventListener('pointerdown',e=>{
    e.preventDefault();down=true;b.setPointerCapture(e.pointerId);
    holdT=setTimeout(()=>{ramping=true;post(dir>0?'volup':'voldown');keep=setInterval(()=>post('volhold'),250);},350);
  });
  const end=tap=>{
    if(!down)return;down=false;clearTimeout(holdT);
    if(ramping){clearInterval(keep);ramping=false;post('volstop');}
    else if(tap)post('volstep',{v:dir});
  };
  b.addEventListener('pointerup',()=>end(true));
  b.addEventListener('pointercancel',()=>end(false));
  b.addEventListener('lostpointercapture',()=>end(false));
}
volButton('volUp',1);
volButton('volDn',-1);

// Input names
for(let i=1;i<=8;i++){
  const l=document.createElement('label');l.textContent=i<=7?'Input '+i:'Tape';
  const row=document.createElement('div');row.className='row';
  const t=document.createElement('input');t.type='text';t.maxLength=8;t.id='nm'+i;
  const b=document.createElement('button');b.textContent='Save';
  b.onclick=()=>post('name',{i,n:t.value.trim()});
  row.append(t,b);$('names').append(l,row);
}

// Raw commands
$('rawF').onsubmit=e=>{e.preventDefault();const v=$('raw').value.trim();if(v)post('raw',{s:v});};
$('ping').onclick=()=>post('versions');

function setSlider(id,valId,v,fmt){
  if(busy(id))return;
  if(v>=0)$(id).value=v;
  $(valId).textContent=fmt(v);
}
function seg(id,v){document.querySelectorAll('#'+id+' button').forEach(b=>b.classList.toggle('active',+b.dataset.v===v));}

function render(j){
  if(j.seq<since){since=0;$('log').textContent='';}
  S=j;
  document.body.classList.toggle('standby',j.power===0);
  const link=$('link');
  link.className='dot'+(j.rxAge>=0?' ok':'');
  link.title=j.rxAge>=0?'Last message from amp '+ago(j.rxAge):'Nothing received from the amp yet - check wiring';

  const p=$('power');
  p.classList.toggle('on',j.power===1);
  p.textContent=j.power===1?'\u23FB On':j.power===0?'\u23FB Standby':'\u23FB Power';

  $('volS').max=j.volLimit;
  if(!busy('volS')){
    $('vol').textContent=fmtVol(j.volume)+(j.ramp>0?' \u25B2':j.ramp<0?' \u25BC':'');
    if(j.volume>=0)$('volS').value=j.volume;
  }
  $('mute').classList.toggle('active',j.mute===1);

  for(let i=1;i<=7;i++){const b=$('in'+i);b.textContent=j.names[i-1]||NAMES[i-1];b.classList.toggle('active',j.input===i);}
  const bal=$('bal');
  bal.disabled=!(j.input===1||j.input===2);
  bal.classList.toggle('active',!bal.disabled&&j.inputBalanced===1);
  $('tape').classList.toggle('active',j.tape===1);

  setSlider('bassS','bassV',j.bass,fmtTone);
  setSlider('trebS','trebV',j.treble,fmtTone);
  setSlider('balS','balV',j.balance,fmtBal);
  $('direct').classList.toggle('active',j.direct===1);
  seg('spk',j.speakers);
  seg('lcd',j.lcd);

  for(let i=1;i<=8;i++){const t=$('nm'+i);if(document.activeElement!==t)t.value=j.names[i-1]||'';}

  const e=$('err');
  if(j.error>0&&j.errorAge>=0&&j.errorAge<120000){e.style.display='block';e.textContent='Amplifier reported: '+j.errorText+' ('+ago(j.errorAge)+')';}
  else e.style.display='none';

  const abus=j.abus<0?'\u2013':j.abus===8?'Tape Monitor':(j.names[j.abus-1]||'Input '+j.abus);
  const rows=[
    ['Headphones',j.headphones<0?'\u2013':j.headphones?'Plugged in':'Not plugged in'],
    ['A-BUS source',abus],
    ['Amp software',j.sw||'\u2013'],
    ['Protocol',j.proto||'\u2013'],
    ['Last amp message',ago(j.rxAge)],
    ['WiFi signal',j.rssi?j.rssi+' dBm':'\u2013'],
    ['ESP32 uptime',fmtUp(j.uptime)]
  ];
  const info=$('info');info.textContent='';
  rows.forEach(([k,v])=>{const a=document.createElement('span');a.textContent=k;const b=document.createElement('span');b.textContent=v;info.append(a,b);});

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

async function poll(){
  if(polling||document.hidden)return;
  polling=true;
  try{
    const r=await fetch('/api/state?since='+since,{cache:'no-store'});
    render(await r.json());
    $('net').textContent='';
  }catch(e){$('net').textContent='ESP32 offline';}
  finally{polling=false;}
}
setInterval(poll,1000);
document.addEventListener('visibilitychange',poll);
poll();
</script>
</body></html>
)rawliteral";
