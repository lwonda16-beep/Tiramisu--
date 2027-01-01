#pragma once
#include "web_dashboard_style.h"
// The TV remains the display. This page acts as an input device for Tiramisu.
static constexpr char k_controls_page[] = R"HTML(
<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Tiramisu 远程控制</title>
<style>
)HTML" TRT_WEB_STYLE R"HTML(
main { width: min(100% - 36px, 640px); margin: clamp(27px, 8vh, 80px) auto; }
.back { display: inline-block; margin-bottom: 34px; font-size: 14px; }
h1 { margin-bottom: 12px; }
p { color: var(--muted); max-width: 52ch; }
form { background: var(--panel); border: 1px solid var(--line); border-radius: var(--radius); padding: 20px; }
label { display: block; margin-bottom: 8px; font-weight: 640; }
.pair-actions { display: flex; gap: 10px; flex-wrap: wrap; }
input,button { min-height: 44px; padding: 8px 14px; border: 1px solid var(--line); }
input { background: var(--canvas); color: var(--ink); width: 16ch; letter-spacing: 2px; }
button { background: var(--accent); color: var(--on-accent); font-weight: 680; }
button:hover { filter: brightness(1.12); }
#status { margin-top: 14px; }
#pad { margin: 18px 0 14px; min-height: 210px; aspect-ratio: 16/9; background: var(--panel);
  border: 1px solid var(--line); border-radius: var(--radius); display: grid; place-items: center;
  text-align: center; padding: 24px; touch-action: none; color: var(--muted); }
</style>
<main><a class="back" href="/">← 主机助手</a><h1>键盘和鼠标</h1>
<p>游戏画面显示在 Xbox 上。请输入 Tiramisu 主页或设置页显示的配对码。</p>
<form id="pair"><label for="pin">配对码</label><div class="pair-actions"><input id="pin" inputmode="numeric"
maxlength="8" required pattern="[0-9]{8}" autocomplete="off"> <button>配对</button></div></form>
<p id="status" role="status"></p>
<div id="pad" tabindex="0" hidden>点击此处接管键盘和鼠标。<br>
按 Esc 释放鼠标，也可以将此区域当作触控板。</div>
<button id="disconnect" hidden>断开连接</button>
</main>
<script>
const pair=document.querySelector('#pair'), pin=document.querySelector('#pin');
const status=document.querySelector('#status'), pad=document.querySelector('#pad');
const disconnect=document.querySelector('#disconnect');
let token='', pending=[], busy=false, last=0, locked=false;
let mx=0,my=0,keys=new Set(),buttons=new Set(), preventClick=false;
const active=()=>!!token&&(locked||document.activeElement===pad);
function push(line){if(pending.length<128)pending.push(line);else release();}
function motion(){if(mx||my){push('m '+Math.round(mx)+' '+Math.round(my));mx=my=0;}}
function release(){pending=['r 0 0'];keys.clear();buttons.clear();mx=my=0;}
pair.onsubmit=async e=>{
  e.preventDefault();
  try {
    const res=await fetch('/api/controls/pair',{method:'POST',body:pin.value});
    if(!res.ok){status.textContent=res.status===429?'请稍等一分钟再试。':'请核对 Xbox 上显示的配对码。';return;}
    token=(await res.text()).trim();pending=[];last=0;pin.value='';
    pair.hidden=true;pad.hidden=false;disconnect.hidden=false;
    status.textContent='已配对，点击控制区开始操作。';
  } catch {status.textContent='无法连接 Tiramisu。';}
};
pad.addEventListener('pointerdown',e=>{
  if(!token)return;
  if(!locked&&document.activeElement!==pad){
    pad.focus();preventClick=true;
    try{const p=pad.requestPointerLock();if(p)p.catch(()=>{});}catch{}
    e.preventDefault();return;
  }
  if(preventClick){preventClick=false;return;}
  motion();buttons.add(e.button);push('b '+e.button+' 1');e.preventDefault();
});
window.addEventListener('pointerup',e=>{
  if(!token)return;
  if(preventClick){preventClick=false;return;}
  if(!buttons.delete(e.button))return;
  motion();push('b '+e.button+' 0');e.preventDefault();
});
pad.addEventListener('pointermove',e=>{
  if(!active())return;
  if(locked){
    mx=Math.max(-2048,Math.min(2048,mx+e.movementX));
    my=Math.max(-2048,Math.min(2048,my+e.movementY));
  } else {
    const box=pad.getBoundingClientRect();
    const x=Math.max(0,Math.min(1000,Math.round(1000*(e.clientX-box.left)/box.width)));
    const y=Math.max(0,Math.min(1000,Math.round(1000*(e.clientY-box.top)/box.height)));
    if(pending.at(-1)?.startsWith('a '))pending.pop();
    push('a '+x+' '+y);
  }
});
pad.addEventListener('contextmenu',e=>e.preventDefault());
pad.addEventListener('wheel',e=>{
  if(!active()||!e.deltaY)return;
  motion();push('w '+(e.deltaY<0?120:-120)+' 0');e.preventDefault();
},{passive:false});
function vk(e){
  if(e.key==='Shift')return e.location===2?161:160;
  if(e.key==='Control')return e.location===2?163:162;
  if(e.key==='Alt')return e.location===2?165:164;
  return e.keyCode;
}
window.addEventListener('keydown',e=>{
  if(!active()||!vk(e)||(locked&&e.key==='Escape'))return;
  const k=vk(e);keys.add(k);push('k '+k+' 1');
  if(e.key.length===1&&!e.ctrlKey&&!e.altKey&&!e.metaKey)push('t '+e.key.charCodeAt(0)+' 0');
  e.preventDefault();
});
window.addEventListener('keyup',e=>{
  if(!token||!keys.delete(vk(e)))return;
  push('k '+vk(e)+' 0');e.preventDefault();
});
document.addEventListener('pointerlockchange',()=>{
  locked=document.pointerLockElement===pad;
  if(!locked){release();pad.blur();}
  status.textContent=locked?'已接管鼠标。按 Esc 释放。':'已配对。点击控制区接管输入。';
});
window.addEventListener('blur',()=>{if(token)release();});
document.addEventListener('visibilitychange',()=>{if(token&&document.hidden)release();});
disconnect.onclick=async()=>{
  const old=token;token='';if(locked)document.exitPointerLock();release();
  await fetch('/api/controls/leave',{method:'POST',headers:{Authorization:'Bearer '+old}}).catch(()=>{});
  pair.hidden=false;pad.hidden=true;disconnect.hidden=true;status.textContent='已断开连接。';
};
setInterval(async()=>{
  if(!token||busy)return;
  motion();
  if(!pending.length&&performance.now()-last<300)return;
  busy=true;const outgoing=pending;pending=[];
  try {
    const res=await fetch('/api/controls/input',{method:'POST',
      headers:{Authorization:'Bearer '+token},body:outgoing.join('\n')});
    if(!res.ok){
      if(res.status===401){token='';pair.hidden=false;pad.hidden=true;disconnect.hidden=true;if(locked)document.exitPointerLock();}
      status.textContent='会话已失效，请重新配对。';release();
    }
    last=performance.now();
  } catch {status.textContent='连接已断开，正在等待 Xbox 响应。';release();}
  finally{busy=false;}
},33);
const qp=new URLSearchParams(location.search).get('pin');
if(qp&&/^[0-9]{8}$/.test(qp)){pin.value=qp;pair.requestSubmit();}
</script>
</html>
)HTML";
