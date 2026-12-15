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
:root{color-scheme:dark;--bg:#071016;--panel:#0e1c25;--line:#1c3542;--cyan:#54e6ff;--green:#66f2aa;--pink:#ff75a8;--amber:#ffb84d;--red:#ff416c;--muted:#7d9aa7}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;min-height:100%;background:radial-gradient(circle at 50% 0,#173747 0,#071016 48%,#03070a 100%);font-family:system-ui,-apple-system,"Segoe UI",sans-serif;color:#eafaff;overscroll-behavior-y:auto}
body{padding:16px;touch-action:pan-y;-webkit-overflow-scrolling:touch}
.shell{max-width:780px;margin:auto}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;margin:4px 0 10px}
.brand{font-weight:800;letter-spacing:.08em;font-size:15px}.brand i{display:inline-block;width:10px;height:10px;border-radius:50%;background:var(--green);box-shadow:0 0 14px var(--green);margin-right:8px}
.connection{font-size:12px;color:var(--muted)}.connection.online{color:var(--green)}
.diag{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:12px}
.pill{font-size:11px;padding:5px 10px;border-radius:999px;background:rgba(14,28,37,.9);border:1px solid var(--line);color:#b9d6e1}
.pill b{color:var(--cyan)}.pill.warn{border-color:var(--amber);background:rgba(255,184,77,.12);color:var(--amber)}.pill.warn b{color:var(--amber)}
.lock-bar{display:none;margin-bottom:12px;padding:10px 14px;border-radius:14px;border:1px solid var(--amber);background:rgba(255,184,77,.14);color:#ffe2a8;font-size:13px;font-weight:600;text-align:center}
.lock-bar.show{display:block}
.grid{display:grid;grid-template-columns:minmax(0,1.2fr) minmax(260px,.85fr);gap:16px}
.card{background:linear-gradient(145deg,rgba(19,42,54,.94),rgba(8,19,26,.96));border:1px solid var(--line);border-radius:24px;padding:18px;box-shadow:0 18px 50px rgba(0,0,0,.35)}
.face{height:158px;display:flex;align-items:center;justify-content:center;border-radius:20px;background:#03090d;border:1px solid #17323e;overflow:hidden;position:relative}
.eyes{display:flex;gap:50px;transition:transform .08s linear}.eye{width:34px;height:58px;border-radius:50%;background:var(--cyan);box-shadow:0 0 26px var(--cyan);transition:height .2s,border-radius .2s,background .2s,box-shadow .2s;position:relative}
.face.sleep .eye{height:9px;border-radius:9px;box-shadow:0 0 14px var(--cyan)}
.face.search .eyes{animation:look 1.8s infinite ease-in-out}
.face.explore .eye{background:var(--pink);box-shadow:0 0 28px var(--pink)}
.face.dance .eye{height:24px;border-radius:24px 24px 0 0;background:var(--green);box-shadow:0 0 26px var(--green)}
.face.dance .eyes{animation:bounce .36s infinite alternate ease-in-out}
.face.dizzy .eye{background:transparent;box-shadow:none;width:36px;height:36px}
.face.dizzy .eye::before,.face.dizzy .eye::after{content:"";position:absolute;left:15px;top:0;width:6px;height:36px;border-radius:3px;background:var(--red);box-shadow:0 0 16px var(--red)}
.face.dizzy .eye::before{transform:rotate(45deg)}.face.dizzy .eye::after{transform:rotate(-45deg)}
@keyframes look{0%,100%{transform:translateX(-11px)}50%{transform:translateX(11px)}}
@keyframes bounce{0%{transform:translateY(3px)}100%{transform:translateY(-6px)}}
.status{display:flex;justify-content:space-between;gap:10px;margin-top:12px;font-size:13px;color:var(--muted)}
.status b{color:var(--cyan)}
h2{font-size:13px;margin:0 0 10px;color:#b9d6e1;letter-spacing:.08em}
.section-gap{margin-top:16px}
.modes{display:grid;gap:9px}.mode{text-align:left;touch-action:manipulation;user-select:none;border:1px solid var(--line);background:#09171e;color:#dff8ff;border-radius:15px;padding:11px 13px;font:inherit;cursor:pointer;transition:.18s}
.mode small{display:block;color:var(--muted);margin-top:2px;font-size:12px}.mode.active{border-color:var(--cyan);background:#102d39;box-shadow:0 0 20px rgba(84,230,255,.14)}
.seg{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.btn-chip{border:1px solid var(--line);background:#09171e;color:#dff8ff;border-radius:12px;padding:10px 6px;font:700 13px system-ui;cursor:pointer;touch-action:manipulation;user-select:none;transition:.18s}
.btn-chip.active{border-color:var(--cyan);background:#102d39;color:var(--cyan);box-shadow:0 0 16px rgba(84,230,255,.16)}
.btn-chip.emote:active,.btn-chip.emote.active{border-color:var(--green);background:#0f2f24;color:var(--green)}
.joy-wrap{display:flex;align-items:center;justify-content:center;padding:12px 0 4px}
.joy{position:relative;width:256px;height:256px;max-width:74vw;max-height:74vw;border-radius:50%;background:radial-gradient(circle,#122936 0,#08161d 66%,#050c10 100%);border:2px solid #1b4657;box-shadow:inset 0 0 40px rgba(0,0,0,.55),0 0 36px rgba(84,230,255,.08);touch-action:none}
.knob{position:absolute;left:50%;top:50%;width:88px;height:88px;margin:-44px;border-radius:50%;background:radial-gradient(circle at 35% 28%,#c8fbff,#38b8d6 35%,#0b5168 80%);box-shadow:0 9px 25px rgba(0,0,0,.6),0 0 24px rgba(84,230,255,.35);transition:transform .07s}
.joy.offline{opacity:.45;filter:grayscale(.6)}
.actions{display:flex;gap:10px;margin-top:12px}.stop{flex:1;border:0;border-radius:16px;padding:14px;background:var(--red);color:white;font:800 16px system-ui;letter-spacing:.08em;cursor:pointer;box-shadow:0 8px 24px rgba(255,65,108,.25)}
.hint{text-align:center;color:var(--muted);font-size:12px;margin-top:10px;line-height:1.5}
@media(max-width:680px){body{padding:12px}.grid{grid-template-columns:1fr}.face{height:136px}.card{padding:14px;border-radius:20px}.joy{width:244px;height:244px}}
</style>
</head>
<body>
<div class="shell">
<header><div class="brand"><i></i>ESP32-C3 CONTROLLER</div><div id="connection" class="connection">连接中...</div></header>
<div class="diag">
  <span id="rstPill" class="pill">复位：<b id="rstVal">-</b></span>
  <span class="pill">OLED：<b id="oledVal">-</b></span>
  <span class="pill">连接数：<b id="staVal">0</b></span>
  <span class="pill">挡位：<b id="spdVal">中</b></span>
</div>
<div id="lockBar" class="lock-bar">已触发断连/急停安全锁定，旧指令已作废——请松手后重新拖动摇杆解锁</div>
<div class="grid">
<section class="card">
  <div id="face" class="face sleep"><div id="eyes" class="eyes"><span class="eye"></span><span class="eye"></span></div></div>
  <div class="status"><span>模式：<b id="modeLabel">休眠</b></span><span>电机：<b id="motorState">检测中</b></span></div>
  <div class="joy-wrap"><div id="joystick" class="joy"><div id="knob" class="knob"></div></div></div>
  <div class="actions"><button id="stop" type="button" class="stop">紧急停止 (空格)</button></div>
  <div class="hint">带序号心跳保护：断联 0.7s 自动安全锁死，重连绝不续跑旧动作</div>
</section>
<section class="card">
  <h2>运行模式</h2>
  <div class="modes">
    <button type="button" class="mode active" data-mode="1"><b>01 休眠模式</b><small>电机停止，保持待机状态</small></button>
    <button type="button" class="mode" data-mode="2"><b>02 小范围搜索</b><small>定时小范围扫描动作</small></button>
    <button type="button" class="mode" data-mode="3"><b>03 随意探索</b><small>自动探索，摇杆可随时接管</small></button>
  </div>
  <h2 class="section-gap">速度挡位（电池推荐中/慢）</h2>
  <div class="seg">
    <button type="button" class="btn-chip speed-btn" data-speed="1">慢 50%</button>
    <button type="button" class="btn-chip speed-btn active" data-speed="2">中 75%</button>
    <button type="button" class="btn-chip speed-btn" data-speed="3">快 100%</button>
  </div>
  <h2 class="section-gap">一键整活动作</h2>
  <div class="seg">
    <button type="button" class="btn-chip emote" data-emote="spin">转圈舞</button>
    <button type="button" class="btn-chip emote" data-emote="shake">摇头卖萌</button>
    <button type="button" class="btn-chip emote" data-emote="wiggle">扭一扭</button>
  </div>
  <h2 class="section-gap">硬件排查（100% 满功率逐路测试）</h2>
  <button type="button" id="selftest" class="mode" style="width:100%"><b>一键自检四路电机</b><small id="selftestState">依次测试：左前(G3) → 左后(G2) → 右前(G0) → 右后(G1)</small></button>
</section>
</div>
</div>
<script>
const joy=document.getElementById('joystick'),knob=document.getElementById('knob'),face=document.getElementById('face'),eyes=document.getElementById('eyes');
const modeLabel=document.getElementById('modeLabel'),motorState=document.getElementById('motorState'),connection=document.getElementById('connection');
const rstPill=document.getElementById('rstPill'),rstVal=document.getElementById('rstVal'),oledVal=document.getElementById('oledVal'),staVal=document.getElementById('staVal'),spdVal=document.getElementById('spdVal');
const selftestBtn=document.getElementById('selftest'),selftestState=document.getElementById('selftestState'),lockBar=document.getElementById('lockBar');

let pointerId=null,x=0,y=0,lastSentX=9,lastSentY=9,currentMode=1,currentSpeed=2,activeEmote='none',isDizzy=false,isLocked=false;
let driveSid=0,driveSeq=0,needArm=false;
let lastSendMs=0,ctrlRequestPending=false,moveInFlight=false,pendingMove=null,statusInFlight=false,failCount=0;
const keysDown=new Set();
const labels={1:'休眠',2:'小范围搜索',3:'随意探索'};
const spdLabels={1:'慢',2:'中',3:'快'};

function fetchWithTimeout(url,timeoutMs=700){
  const ctrl=new AbortController();
  const timer=setTimeout(()=>ctrl.abort(),timeoutMs);
  return fetch(url,{cache:'no-store',signal:ctrl.signal}).finally(()=>clearTimeout(timer));
}

function setLockedUI(locked,msg){
  isLocked=Boolean(locked);
  if(msg)lockBar.textContent=msg;
  lockBar.classList.toggle('show',isLocked);
}

function beginGesture(){
  const now=Date.now();
  driveSid=(now>driveSid)?now:(driveSid+1);
  driveSeq=0;
  needArm=true;
  pendingMove=null;
  lastSentX=9;lastSentY=9;
  isDizzy=false;
  activeEmote='none';
  setLockedUI(false);
}

function abortControlOnError(msg){
  pendingMove=null;
  pointerId=null;
  keysDown.clear();
  x=0;y=0;lastSentX=9;lastSentY=9;
  needArm=false;
  updateKnob(0,0);
  setLockedUI(true,msg||'网络波动已安全锁定，旧动作已作废——请重新拖动摇杆解锁');
  updateFaceUI();
}

function updateFaceUI(){
  const remoteActive=(pointerId!==null||keysDown.size>0);
  if(isDizzy){
    face.className='face dizzy';
    eyes.style.transform='';
  }else if(activeEmote&&activeEmote!=='none'){
    face.className='face dance';
    eyes.style.transform='';
  }else if(remoteActive){
    face.className='face remote';
    eyes.style.transform=`translate(${(x*14).toFixed(1)}px,${(-y*10).toFixed(1)}px)`;
  }else{
    face.className='face '+(currentMode===1?'sleep':currentMode===2?'search':'explore');
    eyes.style.transform='';
  }
}

function setModeUI(mode){
  currentMode=Number(mode);
  modeLabel.textContent=(activeEmote&&activeEmote!=='none')?'整活中':(isLocked?'安全锁定':(labels[currentMode]||'休眠'));
  document.querySelectorAll('.mode[data-mode]').forEach(b=>b.classList.toggle('active',Number(b.dataset.mode)===currentMode));
  updateFaceUI();
}

function setSpeedUI(speed){
  currentSpeed=Number(speed);
  spdVal.textContent=spdLabels[currentSpeed]||'中';
  document.querySelectorAll('.speed-btn').forEach(b=>b.classList.toggle('active',Number(b.dataset.speed)===currentSpeed));
}

function setEmoteUI(emote){
  activeEmote=emote||'none';
  document.querySelectorAll('.emote').forEach(b=>b.classList.toggle('active',b.dataset.emote===activeEmote));
  modeLabel.textContent=(activeEmote!=='none')?'整活中':(isLocked?'安全锁定':(labels[currentMode]||'休眠'));
  updateFaceUI();
}

function updateKnob(dx,dy){knob.style.transform=`translate(${dx}px,${dy}px)`}

function eventPoint(e){
  const r=joy.getBoundingClientRect(),cx=r.left+r.width/2,cy=r.top+r.height/2;
  return{x:e.clientX-cx,y:e.clientY-cy,r:r.width*.34};
}

function updateJoy(e){
  if(pointerId===null||e.pointerId!==pointerId)return;
  const p=eventPoint(e),len=Math.hypot(p.x,p.y),s=len>p.r?p.r/len:1;
  const dx=p.x*s,dy=p.y*s;
  x=dx/p.r;y=-dy/p.r;
  updateKnob(dx,dy);
  updateFaceUI();
  enqueueMove(needArm,false);
}

function release(e){
  if(pointerId===null||(e&&e.pointerId!==pointerId))return;
  const relSid=driveSid;
  pointerId=null;x=0;y=0;needArm=false;
  pendingMove=null;
  updateKnob(0,0);updateFaceUI();
  if(relSid>0)enqueueMove(true,true,relSid);
}

joy.addEventListener('pointerdown',e=>{
  if(pointerId!==null)return;
  beginGesture();
  pointerId=e.pointerId;
  joy.setPointerCapture(e.pointerId);
  updateJoy(e);
});
joy.addEventListener('pointermove',e=>updateJoy(e));
joy.addEventListener('pointerup',release);
joy.addEventListener('pointercancel',release);

function enqueueMove(force=false,isRelease=false,overrideSid=0){
  const sid=overrideSid||driveSid;
  if(sid<=0)return;
  const now=Date.now();
  const changed=Math.hypot(x-lastSentX,y-lastSentY)>=0.04;
  if(!force){
    if(changed&&(now-lastSendMs<95))return;
    if(!changed&&(now-lastSendMs<200))return;
  }
  if(moveInFlight){
    if(isRelease){
      pendingMove={x:0,y:0,sid,release:true,arm:false};
    }else if(!isLocked&&(pointerId!==null||keysDown.size>0)){
      pendingMove={x,y,sid,release:false,arm:needArm};
    }
    return;
  }
  dispatchMove(isRelease?0:x,isRelease?0:y,sid,isRelease,isRelease?false:needArm);
}

async function dispatchMove(mx,my,sid,isRelease,isArm){
  moveInFlight=true;
  lastSendMs=Date.now();
  lastSentX=mx;lastSentY=my;
  const seq=++driveSeq;
  try{
    const url=`/api/move?x=${mx.toFixed(3)}&y=${my.toFixed(3)}&sid=${sid}&seq=${seq}&arm=${isArm?1:0}&release=${isRelease?1:0}`;
    const r=await fetchWithTimeout(url,650);
    if(r.status===423||r.status===409){
      abortControlOnError('后端已安全锁定，旧指令已拦截——请重新拖动摇杆解锁');
      return;
    }
    if(!r.ok)throw new Error('http');
    failCount=0;
    if(isArm)needArm=false;
    if(pendingMove){
      const next=pendingMove;
      pendingMove=null;
      const stillActive=next.release||(!isLocked&&next.sid===driveSid&&(pointerId!==null||keysDown.size>0));
      if(stillActive){
        moveInFlight=false;
        dispatchMove(next.x,next.y,next.sid,next.release,next.arm||needArm);
        return;
      }
    }
  }catch(e){
    // CRITICAL SAFETY: never replay stale queued moves after timeout/disconnect!
    if(!isRelease){
      abortControlOnError('通信超时已自动停机并锁定——请重连后重新拖动解锁');
    }else{
      pendingMove=null;
    }
  }finally{
    moveInFlight=false;
  }
}

setInterval(()=>{if(pointerId!==null||keysDown.size>0)enqueueMove(false,false)},100);

function updateKeyboardDrive(){
  if(pointerId!==null)return;
  let kx=0,ky=0;
  if(keysDown.has('KeyW')||keysDown.has('ArrowUp'))ky+=1;
  if(keysDown.has('KeyS')||keysDown.has('ArrowDown'))ky-=1;
  if(keysDown.has('KeyD')||keysDown.has('ArrowRight'))kx+=1;
  if(keysDown.has('KeyA')||keysDown.has('ArrowLeft'))kx-=1;
  const len=Math.hypot(kx,ky);
  if(len>1){kx/=len;ky/=len;}
  x=kx;y=ky;
  const r=joy.getBoundingClientRect().width*.34;
  updateKnob(x*r,-y*r);
  if(keysDown.size>0){
    updateFaceUI();
    enqueueMove(true,false);
  }else{
    const relSid=driveSid;
    needArm=false;pendingMove=null;
    updateFaceUI();
    if(relSid>0)enqueueMove(true,true,relSid);
  }
}

async function triggerStop(){
  keysDown.clear();
  x=0;y=0;pointerId=null;pendingMove=null;needArm=false;isDizzy=true;activeEmote='none';
  updateKnob(0,0);
  setLockedUI(true,'已紧急停止并锁定——重新拖动摇杆或切换模式解锁');
  setModeUI(1);
  try{
    await fetchWithTimeout('/api/stop',1000);
  }catch(e){}
}

const driveCodes=new Set(['KeyW','KeyA','KeyS','KeyD','ArrowUp','ArrowDown','ArrowLeft','ArrowRight']);
window.addEventListener('keydown',e=>{
  if(e.code==='Space'){e.preventDefault();triggerStop();return;}
  if(driveCodes.has(e.code)){
    e.preventDefault();
    if(!keysDown.has(e.code)){
      if(keysDown.size===0)beginGesture();
      keysDown.add(e.code);
      updateKeyboardDrive();
    }
  }
});
window.addEventListener('keyup',e=>{
  if(driveCodes.has(e.code)&&keysDown.delete(e.code)){
    e.preventDefault();
    updateKeyboardDrive();
  }
});
window.addEventListener('blur',()=>{
  if(pointerId!==null||keysDown.size>0){
    const relSid=driveSid;
    keysDown.clear();pointerId=null;x=0;y=0;needArm=false;pendingMove=null;
    updateKnob(0,0);updateFaceUI();
    if(relSid>0)enqueueMove(true,true,relSid);
  }
});

document.querySelectorAll('.mode[data-mode]').forEach(b=>b.addEventListener('click',async e=>{
  e.preventDefault();
  const mode=Number(b.dataset.mode);
  isDizzy=false;activeEmote='none';setLockedUI(false);
  setModeUI(mode);
  ctrlRequestPending=true;
  try{
    const r=await fetchWithTimeout(`/api/mode?value=${mode}`,1000);
    if(!r.ok)throw new Error('mode');
  }catch(err){
    connection.textContent='模式切换失败';
    connection.className='connection';
  }finally{
    ctrlRequestPending=false;
  }
}));

document.querySelectorAll('.speed-btn').forEach(b=>b.addEventListener('click',async e=>{
  e.preventDefault();
  const lvl=Number(b.dataset.speed);
  setSpeedUI(lvl);
  ctrlRequestPending=true;
  try{
    await fetchWithTimeout(`/api/speed?level=${lvl}`,1000);
  }catch(err){
  }finally{
    ctrlRequestPending=false;
  }
}));

document.querySelectorAll('.emote').forEach(b=>b.addEventListener('click',async e=>{
  e.preventDefault();
  const name=b.dataset.emote;
  isDizzy=false;setLockedUI(false);
  setEmoteUI(name);
  ctrlRequestPending=true;
  try{
    await fetchWithTimeout(`/api/emote?name=${name}`,1000);
  }catch(err){
  }finally{
    ctrlRequestPending=false;
  }
}));

selftestBtn.addEventListener('click',async e=>{
  e.preventDefault();
  setLockedUI(false);
  selftestState.textContent='自检运行中：请观察 左前→左后→右前→右后...';
  ctrlRequestPending=true;
  try{
    await fetchWithTimeout('/api/selftest',1200);
  }catch(err){
    selftestState.textContent='自检启动失败，请重试';
  }finally{
    ctrlRequestPending=false;
  }
});

document.getElementById('stop').addEventListener('click',triggerStop);

async function refresh(){
  if(statusInFlight||pointerId!==null||keysDown.size>0||moveInFlight)return;
  statusInFlight=true;
  const t0=Date.now();
  try{
    const r=await fetchWithTimeout('/api/status',2000);
    const d=await r.json();
    const rtt=Date.now()-t0;
    failCount=0;
    connection.textContent=`已连接 · ${rtt}ms · ${d.uptime}s`;
    connection.className='connection online';
    joy.classList.remove('offline');
    motorState.textContent=d.motorOutput?'已启用':'安全测试';
    rstVal.textContent=d.resetReason||'UNKNOWN';
    rstPill.classList.toggle('warn',d.resetReason==='BROWNOUT'||d.resetReason==='PANIC'||d.resetReason==='WDT');
    oledVal.textContent=d.oled?'正常':'未检测';
    staVal.textContent=String(d.stations??0);
    if(d.selftest&&d.selftest!=='idle'){
      selftestState.textContent='正在测试：'+d.selftest;
    }else{
      selftestState.textContent='依次测试：左前(G3) → 左后(G2) → 右前(G0) → 右后(G1)';
    }
    if(!ctrlRequestPending){
      isDizzy=Boolean(d.dizzy);
      setLockedUI(Boolean(d.locked));
      setEmoteUI(d.emote||'none');
      setSpeedUI(d.speed||2);
      setModeUI(Number(d.mode));
    }
  }catch(e){
    failCount++;
    if(failCount>=2){
      connection.textContent='连接中断（重连中...）';
      connection.className='connection';
      joy.classList.add('offline');
    }
  }finally{
    statusInFlight=false;
  }
}

refresh();
setInterval(refresh,2500);
</script>
</body>
</html>
)HTML";
