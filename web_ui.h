#pragma once
#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>ESP32-C3 边缘终端控制</title>
<style>
:root{color-scheme:dark;--bg:#071016;--panel:#0e1c25;--line:#1c3542;--cyan:#54e6ff;--green:#66f2aa;--pink:#ff75a8;--muted:#7d9aa7}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;min-height:100%;background:radial-gradient(circle at 50% 0,#173747 0,#071016 48%,#03070a 100%);font-family:system-ui,-apple-system,"Segoe UI",sans-serif;color:#eafaff;overscroll-behavior-y:auto}
body{padding:18px;touch-action:pan-y;-webkit-overflow-scrolling:touch}
.shell{max-width:760px;margin:auto}
header{display:flex;align-items:center;justify-content:space-between;gap:14px;margin:6px 0 18px}
.brand{font-weight:800;letter-spacing:.08em}.brand i{display:inline-block;width:10px;height:10px;border-radius:50%;background:var(--green);box-shadow:0 0 16px var(--green);margin-right:8px}
.connection{font-size:12px;color:var(--muted)}.connection.online{color:var(--green)}
.grid{display:grid;grid-template-columns:minmax(0,1.2fr) minmax(250px,.8fr);gap:16px}
.card{background:linear-gradient(145deg,rgba(19,42,54,.94),rgba(8,19,26,.96));border:1px solid var(--line);border-radius:24px;padding:18px;box-shadow:0 18px 50px rgba(0,0,0,.35)}
.face{height:172px;display:flex;align-items:center;justify-content:center;border-radius:20px;background:#03090d;border:1px solid #17323e;overflow:hidden}
.eyes{display:flex;gap:52px;transition:.35s}.eye{width:36px;height:62px;border-radius:50%;background:var(--cyan);box-shadow:0 0 28px var(--cyan);transition:.25s}
.face.sleep .eye{height:10px;border-radius:10px;box-shadow:0 0 16px var(--cyan)}
.face.search .eyes{animation:look 1.8s infinite ease-in-out}.face.explore .eye{background:var(--pink);box-shadow:0 0 30px var(--pink)}
@keyframes look{0%,100%{transform:translateX(-11px)}50%{transform:translateX(11px)}}
.status{display:flex;justify-content:space-between;gap:10px;margin-top:14px;font-size:13px;color:var(--muted)}
.status b{color:var(--cyan)}
h2{font-size:14px;margin:0 0 12px;color:#b9d6e1;letter-spacing:.08em}
.modes{display:grid;gap:10px}.mode{text-align:left;touch-action:manipulation;user-select:none;border:1px solid var(--line);background:#09171e;color:#dff8ff;border-radius:16px;padding:13px 14px;font:inherit;transition:.2s}
.mode small{display:block;color:var(--muted);margin-top:3px}.mode.active{border-color:var(--cyan);background:#102d39;box-shadow:0 0 24px rgba(84,230,255,.13)}
.joy-wrap{display:flex;align-items:center;justify-content:center;padding:12px 0 4px}
.joy{position:relative;width:270px;height:270px;max-width:76vw;max-height:76vw;border-radius:50%;background:radial-gradient(circle,#122936 0,#08161d 66%,#050c10 100%);border:2px solid #1b4657;box-shadow:inset 0 0 40px rgba(0,0,0,.55),0 0 36px rgba(84,230,255,.08);touch-action:none}
.knob{position:absolute;left:50%;top:50%;width:92px;height:92px;margin:-46px;border-radius:50%;background:radial-gradient(circle at 35% 28%,#c8fbff,#38b8d6 35%,#0b5168 80%);box-shadow:0 9px 25px rgba(0,0,0,.6),0 0 24px rgba(84,230,255,.35);transition:transform .08s}
.joy.disabled{opacity:.35;filter:grayscale(.8)}.joy.disabled .knob{transition:none}
.actions{display:flex;gap:12px;margin-top:12px}.stop{flex:1;border:0;border-radius:16px;padding:15px;background:#ff416c;color:white;font:800 16px system-ui;letter-spacing:.08em;box-shadow:0 8px 24px rgba(255,65,108,.25)}
.hint{text-align:center;color:var(--muted);font-size:12px;margin-top:12px}
@media(max-width:660px){body{padding:12px}.grid{grid-template-columns:1fr}.grid .card:last-child{order:-1}.face{height:145px}.card{padding:15px;border-radius:20px}.joy{width:260px;height:260px}}
</style>
</head>
<body>
<div class="shell">
<header><div class="brand"><i></i>ESP32-C3 CONTROLLER</div><div id="connection" class="connection">连接中...</div></header>
<div class="grid">
<section class="card">
<div id="face" class="face sleep"><div class="eyes"><span class="eye"></span><span class="eye"></span></div></div>
<div class="status"><span>模式：<b id="modeLabel">休眠</b></span><span>电机：<b id="motorState">未启用</b></span></div>
<div class="joy-wrap"><div id="joystick" class="joy disabled"><div id="knob" class="knob"></div></div></div>
<div class="actions"><button id="stop" class="stop">紧急停止</button></div>
<div class="hint">拖动摇杆实时控制，松手或断联 1.2s 自动停机</div>
</section>
<section class="card">
<h2>运行模式</h2>
<div class="modes">
<button type="button" class="mode active" data-mode="1"><b>01 休眠模式</b><small>电机停止，保持待机状态</small></button>
<button type="button" class="mode" data-mode="2"><b>02 小范围搜索</b><small>定时小范围扫描动作</small></button>
<button type="button" class="mode" data-mode="3"><b>03 随意探索</b><small>自动探索，摇杆可临时接管</small></button>
</div>
</section>
</div>
</div>
<script>
const joy=document.getElementById('joystick'),knob=document.getElementById('knob'),face=document.getElementById('face');
const modeLabel=document.getElementById('modeLabel'),motorState=document.getElementById('motorState'),connection=document.getElementById('connection');
let pointerId=null,x=0,y=0,currentMode=1,lastSendMs=0,modeRequestPending=false,initialised=false;
let moveInFlight=false,pendingMove=null,statusInFlight=false;
const labels={1:'休眠',2:'小范围搜索',3:'随意探索'};

function fetchWithTimeout(url,timeoutMs=800){
  const ctrl=new AbortController();
  const timer=setTimeout(()=>ctrl.abort(),timeoutMs);
  return fetch(url,{cache:'no-store',signal:ctrl.signal}).finally(()=>clearTimeout(timer));
}

function setModeUI(mode){
  currentMode=Number(mode);
  modeLabel.textContent=labels[currentMode]||'休眠';
  face.className='face '+(currentMode===1?'sleep':currentMode===2?'search':'explore');
  joy.classList.remove('disabled');
  document.querySelectorAll('.mode').forEach(b=>b.classList.toggle('active',Number(b.dataset.mode)===currentMode));
}

function updateKnob(dx,dy){knob.style.transform=`translate(${dx}px,${dy}px)`}

function eventPoint(e){
  const r=joy.getBoundingClientRect(),cx=r.left+r.width/2,cy=r.top+r.height/2;
  return{x:e.clientX-cx,y:e.clientY-cy,r:r.width*.34};
}

function updateJoy(e){
  if(pointerId!==null&&e.pointerId!==pointerId)return;
  const p=eventPoint(e),len=Math.hypot(p.x,p.y),s=len>p.r?p.r/len:1;
  const dx=p.x*s,dy=p.y*s;
  x=dx/p.r;y=-dy/p.r;
  updateKnob(dx,dy);
  enqueueMove(false,false);
}

function release(e){
  if(pointerId===null||e.pointerId!==pointerId)return;
  pointerId=null;x=0;y=0;updateKnob(0,0);
  enqueueMove(true,true);
}

joy.addEventListener('pointerdown',e=>{pointerId=e.pointerId;joy.setPointerCapture(e.pointerId);updateJoy(e)});
joy.addEventListener('pointermove',e=>updateJoy(e));
joy.addEventListener('pointerup',release);
joy.addEventListener('pointercancel',release);

function enqueueMove(force=false,isRelease=false){
  const now=Date.now();
  if(!force&&now-lastSendMs<70)return;
  if(moveInFlight){
    pendingMove={x,y,release:isRelease};
    return;
  }
  dispatchMove(x,y,isRelease);
}

async function dispatchMove(mx,my,isRelease){
  moveInFlight=true;
  lastSendMs=Date.now();
  try{
    await fetchWithTimeout(`/api/move?x=${mx.toFixed(3)}&y=${my.toFixed(3)}&release=${isRelease?1:0}`,800);
  }catch(e){
  }finally{
    moveInFlight=false;
    if(pendingMove){
      const next=pendingMove;
      pendingMove=null;
      dispatchMove(next.x,next.y,next.release);
    }
  }
}

setInterval(()=>{if(pointerId!==null)enqueueMove(false,false)},70);

document.querySelectorAll('.mode').forEach(b=>b.addEventListener('click',async e=>{
  e.preventDefault();
  const mode=Number(b.dataset.mode);
  setModeUI(mode);
  initialised=true;
  modeRequestPending=true;
  try{
    const r=await fetchWithTimeout(`/api/mode?value=${mode}`,1000);
    if(!r.ok)throw new Error('mode');
  }catch(err){
    connection.textContent='模式切换失败';
    connection.className='connection';
  }finally{
    modeRequestPending=false;
  }
}));

document.getElementById('stop').addEventListener('click',async()=>{
  x=0;y=0;pointerId=null;pendingMove=null;updateKnob(0,0);
  setModeUI(1);initialised=true;
  try{
    await fetchWithTimeout('/api/stop',1000);
  }catch(e){}
});

async function refresh(){
  if(statusInFlight||pointerId!==null||moveInFlight)return;
  statusInFlight=true;
  try{
    const r=await fetchWithTimeout('/api/status',1000);
    const d=await r.json();
    connection.textContent='已连接 · '+d.uptime+'s';
    connection.className='connection online';
    motorState.textContent=d.motorOutput?'已启用':'安全测试';
    if(!initialised&&!modeRequestPending){
      setModeUI(Number(d.mode));
      initialised=true;
    }
  }catch(e){
    connection.textContent='连接中断';
    connection.className='connection';
  }finally{
    statusInFlight=false;
  }
}

refresh();
setInterval(refresh,1500);
</script>
</body>
</html>
)HTML";
