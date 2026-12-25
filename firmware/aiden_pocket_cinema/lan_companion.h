#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <U8g2lib.h>
#include <time.h>

#include "aidv_vault.h"
#include "security_core.h"
#include "telegram_bot.h"

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;

// ============================================================
// Embedded Mobile-Friendly Phone Companion Web App v4 (zero CDNs)
// PIN Lock + Phone-Storage Infinite Streamer + Vault + Shrink + Wi-Fi + Sec/Telegram
// ============================================================
static const char PHONE_COMPANION_HTML[] PROGMEM = R"rawhtml(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>AIDEN OS v4 Hub</title>
<style>
:root{--bg:#06080d;--card:rgba(16,21,33,.84);--line:rgba(148,163,184,.16);--txt:#eef3fb;--mut:#8b97b0;--acc:#f43f5e;--cy:#22d3ee;--ok:#34d399}
*{box-sizing:border-box}
body{margin:0;background:radial-gradient(circle at 18% -5%,rgba(244,63,94,.22),transparent 42%),radial-gradient(circle at 86% 0%,rgba(34,211,238,.18),transparent 42%),var(--bg);color:var(--txt);font-family:system-ui,-apple-system,sans-serif;padding:12px 12px 34px;max-width:580px;margin-inline:auto;min-height:100vh}
header{display:flex;align-items:center;justify-content:space-between;margin-bottom:10px;padding:4px 2px}
.brand{display:flex;align-items:center;gap:9px}.dot{width:9px;height:9px;border-radius:50%;background:var(--acc);box-shadow:0 0 12px var(--acc)}
h1{font-size:15px;margin:0;letter-spacing:.14em;text-transform:uppercase}.sub{font-size:10px;color:var(--mut);letter-spacing:.06em}
.pill{font-size:10px;padding:4px 9px;border-radius:99px;border:1px solid var(--line);background:rgba(12,16,26,.85);color:var(--cy)}
.tabs{display:grid;grid-template-columns:repeat(5,1fr);gap:4px;margin-bottom:12px;background:rgba(10,14,22,.78);padding:4px;border-radius:12px;border:1px solid var(--line)}
.tabs button{padding:7px 2px;border:1px solid transparent;border-radius:8px;background:transparent;color:var(--mut);font-weight:700;font-size:11px;transition:.15s}
.tabs button.on{background:linear-gradient(135deg,rgba(244,63,94,.92),rgba(190,18,60,.96));color:#fff;box-shadow:0 4px 12px rgba(244,63,94,.32)}
.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:13px;margin-bottom:12px;backdrop-filter:blur(14px);box-shadow:0 16px 38px rgba(0,0,0,.38)}
.row{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap}
.item{display:flex;justify-content:space-between;align-items:center;padding:10px;border:1px solid var(--line);border-radius:11px;margin-top:8px;background:rgba(8,11,18,.74);gap:8px}
.item small{display:block;color:var(--mut);font-size:10.5px;margin-top:2px;font-family:ui-monospace,monospace}
.tag{display:inline-block;padding:1px 5px;border-radius:5px;font-size:9.5px;font-weight:700;margin-left:4px;background:rgba(34,211,238,.14);color:var(--cy);border:1px solid rgba(34,211,238,.3)}
.tag.v3{background:rgba(244,63,94,.16);color:#fda4af;border-color:rgba(244,63,94,.35)}
button,a.btn{padding:7px 11px;border:1px solid var(--line);border-radius:9px;background:rgba(26,34,52,.9);color:#fff;text-decoration:none;font-size:11.5px;font-weight:650;cursor:pointer}
button:disabled{opacity:.45;cursor:not-allowed}
button.cy{background:linear-gradient(135deg,#0891b2,#0e7490);border-color:rgba(34,211,238,.35)}
button.acc{background:linear-gradient(135deg,#f43f5e,#be123c);border-color:rgba(251,113,133,.4)}
button.red{background:rgba(127,29,29,.45);border-color:rgba(244,63,94,.4);color:#fecdd3}
input,select{width:100%;box-sizing:border-box;padding:9px 10px;border-radius:9px;border:1px solid var(--line);background:rgba(8,11,18,.9);color:#fff;margin-top:6px;font-size:13px}
input[type=range]{padding:0;background:transparent;border:none;accent-color:var(--acc)}
input[type=checkbox]{width:auto;margin:0}
.bar{height:8px;background:rgba(6,8,13,.9);border-radius:99px;overflow:hidden;margin:8px 0;border:1px solid var(--line)}
.bar div{height:100%;background:linear-gradient(90deg,var(--cy),var(--acc));width:0%;transition:width .2s}
.pane{display:none}.pane.on{display:block;animation:fade .16s ease}
@keyframes fade{from{opacity:.3;transform:translateY(4px)}to{opacity:1;transform:none}}
.oled{background:#020305;border:2px solid #243045;border-radius:12px;padding:8px;margin:10px 0;box-shadow:0 0 28px rgba(34,211,238,.16)}
canvas.pv{width:100%;aspect-ratio:2/1;image-rendering:pixelated;display:block;border-radius:6px;background:#000}
.g2{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:8px}
label.lbl{font-size:10.5px;color:var(--mut);display:flex;justify-content:space-between;margin-top:4px}
label.lbl b{color:var(--txt);font-family:ui-monospace,monospace}
.ports{display:flex;flex-wrap:wrap;gap:5px;margin-top:5px}
.ports a{font-size:10.5px;padding:2px 7px;border-radius:6px;background:rgba(34,211,238,.12);border:1px solid rgba(34,211,238,.3);color:var(--cy);text-decoration:none}
#lockOverlay{position:fixed;inset:0;z-index:99;background:rgba(5,7,12,.94);backdrop-filter:blur(18px);display:none;align-items:center;justify-content:center;padding:18px}
.lockCard{width:100%;max-width:340px;background:var(--card);border:1px solid var(--line);border-radius:18px;padding:20px;text-align:center;box-shadow:0 24px 60px rgba(0,0,0,.6)}
.chk{display:flex;align-items:center;gap:8px;font-size:12px;color:var(--txt);margin-top:9px}
</style>
</head>
<body>
<div id="lockOverlay">
  <div class="lockCard">
    <h2 style="margin:0 0 6px;font-size:16px;letter-spacing:.12em;color:var(--acc)">AIDEN SECURITY LOCK</h2>
    <p style="font-size:12px;color:var(--mut);margin:0 0 12px">Enter your 4-digit PIN to access Vault, Streamer &amp; Telegram settings.<br><small>(Default PIN: 1337)</small></p>
    <input id="pinIn" type="password" inputmode="numeric" maxlength="4" placeholder="4-digit PIN" style="text-align:center;font-size:20px;letter-spacing:.35em">
    <div id="pinErr" style="font-size:11.5px;color:#fda4af;min-height:16px;margin-top:6px"></div>
    <button class="acc" style="width:100%;margin-top:8px;padding:10px" onclick="doLogin()">Unlock Hub</button>
  </div>
</div>

<header>
  <div class="brand"><div class="dot"></div><div><h1>AIDEN OS v4</h1><div class="sub">Infinite Stream • BLE • Telegram</div></div></div>
  <span class="pill" id="liveBadge">IDLE</span>
</header>
<div class="tabs">
  <button id="t1" class="on" onclick="tab(1)">Stream</button>
  <button id="t2" onclick="tab(2)">Vault</button>
  <button id="t3" onclick="tab(3)">Shrink</button>
  <button id="t4" onclick="tab(4)">Wi-Fi</button>
  <button id="t5" onclick="tab(5)">Sec/Bot</button>
</div>

<!-- TAB 1: INFINITE PHONE-STORAGE CINEMA STREAMER -->
<div id="p1" class="pane on">
  <div class="card">
    <strong style="font-size:13px">Phone Storage Infinite Cinema (0 KB ESP32 Memory)</strong>
    <p style="font-size:11.5px;color:var(--mut);margin:4px 0 8px">Play ANY huge movie from your phone storage: audio plays on your phone/earbuds while crisp CLAHE video streams live to the ESP32 OLED. ESP32 buttons control your phone!</p>
    <input type="file" id="stFile" accept="video/*">
    <video id="stVid" playsinline controls style="width:100%;border-radius:9px;margin-top:8px;max-height:150px;background:#000"></video>
    <div class="oled"><canvas id="stPv" class="pv" width="128" height="64"></canvas></div>
    <div class="g2">
      <div><label class="lbl">Detail (CLAHE) <b id="lStDet">1.5</b></label><input type="range" id="stDet" min="0" max="2.5" step="0.1" value="1.5"></div>
      <div><label class="lbl">Stream FPS</label><select id="stFps"><option value="8">8 FPS (Ultra stable)</option><option value="12" selected>12 FPS (Smooth)</option><option value="15">15 FPS (Fast Wi-Fi)</option></select></div>
    </div>
    <div class="row" style="margin-top:10px">
      <button class="acc" id="stBtn" onclick="toggleStream()" disabled>Start Live Stream to OLED</button>
      <span id="stMsg" style="font-size:11px;color:var(--mut)">Pick any movie from phone</span>
    </div>
  </div>
</div>

<!-- TAB 2: VAULT & AUDIO SYNC -->
<div id="p2" class="pane">
  <div class="card">
    <div class="row" style="font-size:12px"><span id="stxt">Loading vault...</span><button onclick="loadVault()">Refresh</button></div>
    <div class="bar"><div id="sbar"></div></div>
    <div id="clist"></div>
  </div>
  <div class="card">
    <strong style="font-size:13px">Sync Phone Sound to Offline Vault Clip</strong>
    <input type="file" id="audFile" accept="audio/*,video/*">
    <audio id="aud" controls style="width:100%;margin-top:8px"></audio>
    <div style="display:flex;gap:6px;margin-top:8px;flex-wrap:wrap">
      <button class="cy" id="syncBtn" onclick="toggleSync()">Start Sync</button>
      <button onclick="ctrl('toggle')">Play/Pause</button>
      <button onclick="ctrl('seek',(lastSec||0)+5)">+5s</button>
      <button class="red" onclick="ctrl('stop')">Stop</button>
    </div>
    <div id="syncTxt" style="font-size:11px;color:var(--mut);margin-top:6px;font-family:ui-monospace,monospace">ESP32: idle</div>
  </div>
</div>

<!-- TAB 3: SHRINK TO OFFLINE VAULT -->
<div id="p3" class="pane">
  <div class="card">
    <strong style="font-size:13px">Shrink Phone Video &rarr; ESP32 Offline Vault</strong>
    <input type="file" id="mvFile" accept="video/*">
    <video id="mv" muted playsinline style="display:none"></video>
    <div class="oled"><canvas id="pv" class="pv" width="128" height="64"></canvas></div>
    <div class="g2">
      <div><label class="lbl">Title</label><input id="mvTitle" maxlength="15" value="PHONE_HD"></div>
      <div><label class="lbl">Mode</label><select id="mvMode"><option value="3" selected>HD 4-Shade (v3)</option><option value="2">Smooth 3-Shade (v2)</option><option value="1">Compact 1-Bit (v1)</option></select></div>
      <div><label class="lbl">Start <b id="lSt">0.0s</b></label><input type="range" id="mvSt" min="0" max="10" step="0.2" value="0"></div>
      <div><label class="lbl">Length <b id="lLn">6.0s</b></label><input type="range" id="mvLn" min="1" max="20" step="0.5" value="6"></div>
    </div>
    <div class="bar" style="margin-top:10px"><div id="mvBar"></div></div>
    <div class="row" style="margin-top:8px"><button class="acc" id="mvBtn" onclick="shrinkAndSend()" disabled>Shrink &amp; Save to ESP32</button><span id="mvMsg" style="font-size:11px;color:var(--mut)">Pick a video</span></div>
  </div>
</div>

<!-- TAB 4: WI-FI & LAN SCANNER -->
<div id="p4" class="pane">
  <div class="card">
    <strong style="font-size:13px">Connect ESP32 to Wi-Fi</strong>
    <div class="row" style="margin-top:8px"><button onclick="scanWifi()">Scan Networks</button><span id="wifiMsg" style="font-size:11.5px;color:var(--mut)"></span></div>
    <select id="ssidSel" onchange="document.getElementById('ssidIn').value=this.value"><option value="">-- pick scanned Wi-Fi --</option></select>
    <input id="ssidIn" placeholder="Wi-Fi SSID">
    <input id="passIn" type="password" placeholder="Password (leave blank if open)">
    <div style="margin-top:9px"><button class="cy" onclick="joinWifi()">Save &amp; Connect</button></div>
  </div>
  <div class="card">
    <div class="row"><strong style="font-size:13px">Discovered LAN Devices</strong><button onclick="loadLan()">Refresh</button></div>
    <div id="lanList" style="font-size:12px;color:var(--mut);margin-top:8px">Run "LAN Hub &rarr; Scan LAN" on OLED first.</div>
  </div>
</div>

<!-- TAB 5: SECURITY & TELEGRAM BOT -->
<div id="p5" class="pane">
  <div class="card">
    <strong style="font-size:13px">Security Lock &amp; AP Password</strong>
    <input id="secPinIn" maxlength="4" inputmode="numeric" placeholder="New 4-digit PIN (leave blank to keep)">
    <input id="secApIn" type="password" placeholder="Custom AP Password (min 8 chars)">
    <label class="chk"><input type="checkbox" id="secWebChk"> Require PIN for Phone Hub Web UI</label>
    <label class="chk"><input type="checkbox" id="secOledChk"> Require 4-Digit PIN on OLED Vault</label>
    <div class="row" style="margin-top:10px"><button class="cy" onclick="saveSec()">Save Security</button><span id="secMsg" style="font-size:11px;color:var(--mut)"></span></div>
  </div>
  <div class="card">
    <strong style="font-size:13px">Owner-Locked Telegram Bot</strong>
    <p style="font-size:11px;color:var(--mut);margin:4px 0 6px">Create a bot with @BotFather, paste token below, then send <code>/pair YOUR_PIN</code> to your bot to lock it to your Telegram account.</p>
    <input id="tgTokIn" type="password" placeholder="Telegram Bot Token (from @BotFather)">
    <input id="tgChatIn" placeholder="Owner Chat ID (auto-filled by /pair PIN)">
    <label class="chk"><input type="checkbox" id="tgEnChk"> Enable Telegram Bot Control</label>
    <div class="row" style="margin-top:10px">
      <button class="acc" onclick="saveTg()">Save Bot</button>
      <button onclick="testTg()">Send Test Msg</button>
      <span id="tgMsg" style="font-size:11px;color:var(--mut)"></span>
    </div>
  </div>
</div>

<script>
const W=128,H=64,FB=1024,KF=15;
let tok=localStorage.getItem('aiden_tok')||'',syncTimer=null,lastSec=0,mvUrl=null;
let streaming=false,stBusy=false,stTimer=null,cmdTimer=null,stFrames=0;
const wc=document.createElement('canvas');wc.width=W;wc.height=H;const wx=wc.getContext('2d',{willReadFrequently:true});
const pvc=document.getElementById('pv'),pvx=pvc.getContext('2d'),pvi=pvx.createImageData(W,H);
const stc=document.getElementById('stPv'),stx=stc.getContext('2d'),sti=stx.createImageData(W,H);

async function api(url,opt={}){
  opt.headers=Object.assign({},opt.headers||{});
  if(tok)opt.headers['X-AIDEN-TOKEN']=tok;
  const r=await fetch(url,opt);
  if(r.status===401){document.getElementById('lockOverlay').style.display='flex';throw new Error('auth');}
  return r;
}
async function checkAuth(){
  try{
    const d=await (await fetch('/api/auth/status',{headers:tok?{'X-AIDEN-TOKEN':tok}:{}})).json();
    if(d.locked&&!d.authed){document.getElementById('lockOverlay').style.display='flex';}
    else{document.getElementById('lockOverlay').style.display='none';loadVault();}
  }catch(e){}
}
async function doLogin(){
  const pin=document.getElementById('pinIn').value.trim();
  const r=await fetch('/api/auth/login',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'pin='+encodeURIComponent(pin)});
  const d=await r.json();
  if(d.ok){tok=d.token;localStorage.setItem('aiden_tok',tok);document.getElementById('lockOverlay').style.display='none';document.getElementById('pinErr').textContent='';loadVault();}
  else{document.getElementById('pinErr').textContent='Wrong PIN';}
}
function tab(n){
  for(let i=1;i<=5;i++){document.getElementById('t'+i).className=(i===n?'on':'');document.getElementById('p'+i).className=(i===n?'pane on':'pane');}
  if(n===2)loadVault();if(n===4)loadLan();if(n===5)loadSecTg();
}

function claheFast(lum,str){
  if(str<=0.05)return;
  const tw=16,th=16,tx=8,ty=4,bins=32,lut=[];
  for(let gy=0;gy<ty;gy++)for(let gx=0;gx<tx;gx++){
    const h=new Float32Array(bins),x0=gx*tw,y0=gy*th;
    for(let y=y0;y<y0+th;y++)for(let x=x0;x<x0+tw;x++)h[Math.min(bins-1,lum[y*W+x]>>3)]++;
    const cap=1+(tw*th/bins)*(1+str*1.9);let ex=0;
    for(let i=0;i<bins;i++)if(h[i]>cap){ex+=h[i]-cap;h[i]=cap;}
    const ad=ex/bins,c=new Float32Array(bins);let s=0;
    for(let i=0;i<bins;i++){s+=h[i]+ad;c[i]=s*255/(tw*th);}lut.push(c);
  }
  const cp=lum.slice(),amt=Math.min(1,str/2.2);
  for(let y=0;y<H;y++){const fy=(y+0.5)/th-0.5,y1=Math.max(0,Math.min(ty-1,Math.floor(fy))),y2=Math.min(ty-1,y1+1),wy=Math.max(0,Math.min(1,fy-y1));
    for(let x=0;x<W;x++){const fx=(x+0.5)/tw-0.5,x1=Math.max(0,Math.min(tx-1,Math.floor(fx))),x2=Math.min(tx-1,x1+1),wx=Math.max(0,Math.min(1,fx-x1));
      const b=Math.min(bins-1,cp[y*W+x]>>3);
      const v=(lut[y1*tx+x1][b]*(1-wx)+lut[y1*tx+x2][b]*wx)*(1-wy)+(lut[y2*tx+x1][b]*(1-wx)+lut[y2*tx+x2][b]*wx)*wy;
      lum[y*W+x]=cp[y*W+x]*(1-amt)+v*amt;}}
}
function procVid(vid,ver,det,outCtx,outImg){
  const vw=vid.videoWidth||W,vh=vid.videoHeight||H,ta=W/H,sa=vw/vh;
  let sx=0,sy=0,sw=vw,sh=vh;
  if(sa>ta){sw=vh*ta;sx=(vw-sw)/2;}else{sh=vw/ta;sy=(vh-sh)/2;}
  wx.drawImage(vid,sx,sy,sw,sh,0,0,W,H);
  const d=wx.getImageData(0,0,W,H).data,n=W*H,lum=new Float32Array(n);
  let sr=0,sg=0,sb=0;
  for(let i=0;i<n;i++){sr+=d[i*4];sg+=d[i*4+1];sb+=d[i*4+2];lum[i]=0.299*d[i*4]+0.587*d[i*4+1]+0.114*d[i*4+2];}
  claheFast(lum,det);
  const err=new Float32Array(lum),pA=new Uint8Array(FB),pB=new Uint8Array(FB),pC=new Uint8Array(FB),shd=new Uint8Array(n);
  for(let y=0;y<H;y++)for(let x=0;x<W;x++){
    const i=y*W+x,o=Math.max(0,Math.min(255,err[i]));
    let s=0,nv=0;
    if(ver===3){s=o<43?0:(o<128?1:(o<213?2:3));nv=s*85;}
    else if(ver===2){s=o<64?0:(o<192?1:2);nv=s*127.5;}
    else{s=o>=128?3:0;nv=s?255:0;}
    const e=(o-nv)*0.78/4;
    if(x+1<W)err[i+1]+=e*2;if(y+1<H){err[i+W]+=e;if(x>0)err[i+W-1]+=e;}
    shd[i]=ver===2?s*1.5:s;
    const idx=(y>>3)*W+x,bit=1<<(y&7);
    if(ver===3){const ph=(x+y*2)%3;if(s===3){pA[idx]|=bit;pB[idx]|=bit;pC[idx]|=bit;}else if(s===2){if(ph!==0)pA[idx]|=bit;if(ph!==1)pB[idx]|=bit;if(ph!==2)pC[idx]|=bit;}else if(s===1){if(ph===0)pA[idx]|=bit;else if(ph===1)pB[idx]|=bit;else pC[idx]|=bit;}}
    else if(ver===2){if(s===2){pA[idx]|=bit;pB[idx]|=bit;}else if(s===1){if((x^y)&1)pB[idx]|=bit;else pA[idx]|=bit;}}
    else if(s)pA[idx]|=bit;
  }
  const pd=outImg.data;
  for(let i=0;i<n;i++){const lv=Math.round((shd[i]/3)*255);pd[i*4]=lv*0.9;pd[i*4+1]=lv;pd[i*4+2]=lv;pd[i*4+3]=255;}
  outCtx.putImageData(outImg,0,0);
  return {planes:ver===3?[pA,pB,pC]:(ver===2?[pA,pB]:[pA]),rgb:[Math.min(255,sr/n*1.3|0),Math.min(255,sg/n*1.3|0),Math.min(255,sb/n*1.3|0)]};
}

// TAB 1: Phone Storage Infinite Streamer
const stVid=document.getElementById('stVid');
document.getElementById('stFile').onchange=e=>{
  const f=e.target.files[0];if(!f)return;
  stVid.src=URL.createObjectURL(f);stVid.load();
  document.getElementById('stBtn').disabled=false;
  document.getElementById('stMsg').textContent=f.name+' ('+(f.size/1048576).toFixed(1)+' MB) ready';
};
document.getElementById('stDet').oninput=()=>document.getElementById('lStDet').textContent=Number(document.getElementById('stDet').value).toFixed(1);
function toggleStream(){
  const btn=document.getElementById('stBtn');
  if(streaming){
    streaming=false;clearInterval(stTimer);clearInterval(cmdTimer);stVid.pause();
    btn.textContent='Start Live Stream to OLED';document.getElementById('liveBadge').textContent='IDLE';return;
  }
  streaming=true;stFrames=0;btn.textContent='Stop Live Stream';
  document.getElementById('liveBadge').textContent='STREAM';
  stVid.play().catch(()=>{});
  const fps=Number(document.getElementById('stFps').value);
  stTimer=setInterval(async()=>{
    if(!streaming||stBusy||stVid.paused||stVid.ended)return;
    stBusy=true;
    try{
      const {planes,rgb}=procVid(stVid,1,Number(document.getElementById('stDet').value),stx,sti);
      await api('/api/frame?r='+rgb[0]+'&g='+rgb[1]+'&b='+rgb[2],{method:'POST',body:planes[0]});
      stFrames++;
      if(stFrames%8===0)document.getElementById('stMsg').textContent='Live: '+stFrames+'f • '+stVid.currentTime.toFixed(1)+'s';
    }catch(e){}
    stBusy=false;
  },Math.round(1000/fps));
  cmdTimer=setInterval(async()=>{
    if(!streaming)return;
    try{
      const d=await (await api('/api/remote_cmd')).json();
      if(d.cmd==='toggle'){if(stVid.paused)stVid.play();else stVid.pause();}
      else if(d.cmd==='fwd10'){stVid.currentTime=Math.min(stVid.duration||9999,stVid.currentTime+10);}
      else if(d.cmd==='back10'){stVid.currentTime=Math.max(0,stVid.currentTime-10);}
      else if(d.cmd==='volup'){stVid.muted=!stVid.muted;}
      else if(d.cmd==='stop'){toggleStream();}
    }catch(e){}
  },350);
}

// TAB 2: Vault & Sync
async function loadVault(){
  try{
    const d=await (await api('/api/vault')).json();if(!d.ok)return;
    const pct=d.total?Math.min(100,d.used*100/d.total):0;
    document.getElementById('stxt').textContent=(d.used/1024).toFixed(0)+' / '+(d.total/1024).toFixed(0)+' KB • '+d.files.length+' clip(s)';
    document.getElementById('sbar').style.width=pct+'%';
    const box=document.getElementById('clist');box.innerHTML='';
    d.files.forEach(f=>{
      const dur=f.fps?(f.frames/f.fps).toFixed(1):'?';const v=f.ver||1;
      const tg=v===3?'<span class="tag v3">HD-4G</span>':(v===2?'<span class="tag">3G</span>':'<span class="tag">1B</span>');
      const el=document.createElement('div');el.className='item';
      el.innerHTML='<div><strong>'+(f.title||f.name)+'</strong>'+tg+'<small>'+f.name+' • '+(f.size/1024).toFixed(1)+'KB • '+dur+'s</small></div>'+
        '<div style="display:flex;gap:4px"><button class="cy" onclick="playClip(\''+f.name+'\')">Play</button>'+
        '<a class="btn" href="/api/download?name='+encodeURIComponent(f.name)+'&token='+encodeURIComponent(tok)+'" download>Save</a>'+
        '<button class="red" onclick="delClip(\''+f.name+'\')">X</button></div>';
      box.appendChild(el);
    });
  }catch(e){}
}
async function playClip(n){await api('/api/play?name='+encodeURIComponent(n),{method:'POST'});}
async function delClip(n){if(!confirm('Delete '+n+'?'))return;await api('/api/delete?name='+encodeURIComponent(n),{method:'POST'});loadVault();}
document.getElementById('audFile').onchange=e=>{const f=e.target.files[0];if(!f)return;document.getElementById('aud').src=URL.createObjectURL(f);};
async function ctrl(a,sec){await api('/api/ctrl?action='+encodeURIComponent(a)+(sec!==undefined?'&sec='+sec.toFixed(2):''),{method:'POST'});}
function toggleSync(){
  const b=document.getElementById('syncBtn'),aud=document.getElementById('aud');
  if(syncTimer){clearInterval(syncTimer);syncTimer=null;b.textContent='Start Sync';aud.pause();return;}
  b.textContent='Stop Sync';
  syncTimer=setInterval(async()=>{
    try{
      const s=await (await api('/api/state')).json();lastSec=s.sec||0;
      document.getElementById('liveBadge').textContent=s.playing?(s.paused?'PAUSED':'PLAYING'):'IDLE';
      document.getElementById('syncTxt').textContent='ESP32: '+(s.playing?(s.paused?'PAUSED ':'PLAY '):'IDLE ')+lastSec.toFixed(1)+'s ('+s.speed+'x)';
      if(!aud.src)return;
      if(s.playing&&!s.paused){if(Math.abs(aud.currentTime-lastSec)>0.45)aud.currentTime=lastSec;aud.playbackRate=s.speed||1;if(aud.paused)aud.play().catch(()=>{});}
      else if(!aud.paused)aud.pause();
    }catch(e){}
  },250);
}

// TAB 3: Shrink to Offline Vault
function encRle(diff){
  const out=[];let i=0;
  while(i<FB){
    const b=diff[i];
    if(b===0){let r=1;while(i+r<FB&&diff[i+r]===0&&r<128)r++;out.push(r-1);i+=r;continue;}
    let r=1;while(i+r<FB&&diff[i+r]===b&&r<65)r++;
    if(r>=2){out.push(0x80+(r-2),b);i+=r;continue;}
    const st=i++;while(i<FB&&(i-st)<64){if(diff[i]===0||(i+1<FB&&diff[i+1]===diff[i]))break;i++;}
    out.push(0xC0+(i-st-1));for(let k=st;k<i;k++)out.push(diff[k]);
  }
  return out.length>=FB?{raw:1,p:diff}:{raw:0,p:new Uint8Array(out)};
}
const mv=document.getElementById('mv');
document.getElementById('mvFile').onchange=e=>{
  const f=e.target.files[0];if(!f)return;
  if(mvUrl)URL.revokeObjectURL(mvUrl);mvUrl=URL.createObjectURL(f);mv.src=mvUrl;mv.load();
  const base=f.name.replace(/\.[^.]+$/,'').replace(/[^a-zA-Z0-9_-]+/g,'').slice(0,15).toUpperCase();
  if(base)document.getElementById('mvTitle').value=base;
};
mv.onloadedmetadata=()=>{
  const d=mv.duration||6;document.getElementById('mvSt').max=Math.max(0,d-0.5);
  document.getElementById('mvLn').value=Math.min(8,d);document.getElementById('lLn').textContent=Number(document.getElementById('mvLn').value).toFixed(1)+'s';
  document.getElementById('mvBtn').disabled=false;document.getElementById('mvMsg').textContent='Ready ('+d.toFixed(1)+'s)';
  mv.currentTime=0;setTimeout(()=>procVid(mv,Number(document.getElementById('mvMode').value),1.4,pvx,pvi),60);
};
['mvSt','mvLn','mvMode'].forEach(id=>document.getElementById(id).oninput=()=>{
  document.getElementById('lSt').textContent=Number(document.getElementById('mvSt').value).toFixed(1)+'s';
  document.getElementById('lLn').textContent=Number(document.getElementById('mvLn').value).toFixed(1)+'s';
  if(mv.src)procVid(mv,Number(document.getElementById('mvMode').value),1.4,pvx,pvi);
});
function seekMv(t){return new Promise(res=>{if(Math.abs(mv.currentTime-t)<.01)return res();const fn=()=>{mv.removeEventListener('seeked',fn);res();};setTimeout(fn,900);mv.addEventListener('seeked',fn);mv.currentTime=t;});}
async function shrinkAndSend(){
  const ver=Number(document.getElementById('mvMode').value),fps=15;
  const st=Number(document.getElementById('mvSt').value),ln=Number(document.getElementById('mvLn').value);
  const ttl=(document.getElementById('mvTitle').value||'PHONE_HD').slice(0,15);
  const frames=Math.max(1,Math.round(ln*fps)),pkts=[],prev=[new Uint8Array(FB),new Uint8Array(FB),new Uint8Array(FB)],diff=new Uint8Array(FB);
  let tot=32;document.getElementById('mvBtn').disabled=true;
  for(let f=0;f<frames;f++){
    await seekMv(Math.min(Math.max(0,(mv.duration||ln)-0.02),st+f/fps));
    const {planes,rgb}=procVid(mv,ver,1.4,pvx,pvi),key=(f%KF===0);
    for(let p=0;p<planes.length;p++){
      if(key)diff.set(planes[p]);else for(let i=0;i<FB;i++)diff[i]=planes[p][i]^prev[p][i];
      const {raw,p:pay}=encRle(diff),pkt=new Uint8Array(6+pay.length);
      pkt[0]=(key?1:0)|(raw?2:0);pkt[1]=rgb[0];pkt[2]=rgb[1];pkt[3]=rgb[2];pkt[4]=pay.length&255;pkt[5]=pay.length>>8;pkt.set(pay,6);
      pkts.push(pkt);tot+=pkt.length;prev[p].set(planes[p]);
    }
    if(f%2===0||f===frames-1){document.getElementById('mvBar').style.width=((f+1)*90/frames)+'%';document.getElementById('mvMsg').textContent=(f+1)+'/'+frames+' • '+(tot/1024).toFixed(0)+'KB';}
  }
  const blob=new Uint8Array(tot),dv=new DataView(blob.buffer);
  blob.set([0x41,0x49,0x44,0x56,ver,fps],0);dv.setUint16(6,W,true);dv.setUint16(8,H,true);dv.setUint32(10,frames,true);dv.setUint16(14,KF,true);
  blob.set(new TextEncoder().encode(ttl).slice(0,15),16);let off=32;for(const k of pkts){blob.set(k,off);off+=k.length;}
  const fname=ttl.toLowerCase().replace(/[^a-z0-9_-]+/g,'_').slice(0,20)+'.aidv';
  document.getElementById('mvMsg').textContent='Uploading '+(tot/1024).toFixed(0)+'KB...';
  const fd=new FormData();fd.append('file',new Blob([blob]),fname);
  const r=await api('/api/upload?name='+encodeURIComponent(fname),{method:'POST',body:fd});
  document.getElementById('mvBar').style.width=r.ok?'100%':'0%';
  document.getElementById('mvMsg').textContent=r.ok?('Saved '+fname+'!'):'Upload failed';
  document.getElementById('mvBtn').disabled=false;loadVault();
}

// TAB 4: Wi-Fi & LAN
async function scanWifi(){
  document.getElementById('wifiMsg').textContent='Scanning...';
  const d=await (await api('/api/wifi/scan')).json();
  const sel=document.getElementById('ssidSel');sel.innerHTML='<option value="">-- pick scanned Wi-Fi --</option>';
  (d.networks||[]).forEach(n=>{const o=document.createElement('option');o.value=n.ssid;o.textContent=n.ssid+' ('+n.rssi+'dBm)';sel.appendChild(o);});
  document.getElementById('wifiMsg').textContent=(d.networks||[]).length+' found';
}
async function joinWifi(){
  const ssid=document.getElementById('ssidIn').value,pass=document.getElementById('passIn').value;if(!ssid)return;
  document.getElementById('wifiMsg').textContent='Connecting...';
  const r=await api('/api/wifi/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'ssid='+encodeURIComponent(ssid)+'&password='+encodeURIComponent(pass)});
  const d=await r.json();document.getElementById('wifiMsg').textContent=d.ok?('Connected: '+d.ip):('Failed: '+d.error);
}
async function loadLan(){
  try{
    const d=await (await api('/api/lan')).json(),box=document.getElementById('lanList');
    if(!d.devices||!d.devices.length){box.textContent='No devices found yet (run LAN Scan on OLED).';return;}
    box.innerHTML=d.devices.map(x=>'<div class="item"><div><strong>'+x.ip+'</strong><div class="ports">'+x.ports.map(p=>(p===80||p===443||p===8080||p===8765)?'<a target="_blank" href="'+(p===443?'https':'http')+'://'+x.ip+':'+p+'/">:'+p+'</a>':'<span class="tag">:'+p+'</span>').join('')+'</div></div></div>').join('');
  }catch(e){}
}

// TAB 5: Security & Telegram
async function loadSecTg(){
  try{
    const s=await (await api('/api/security')).json();
    document.getElementById('secWebChk').checked=!!s.webPinLock;
    document.getElementById('secOledChk').checked=!!s.oledPinLock;
    const t=await (await api('/api/telegram')).json();
    document.getElementById('tgTokIn').value=t.hasToken?'********':'';
    document.getElementById('tgChatIn').value=t.chatId||'';
    document.getElementById('tgEnChk').checked=!!t.enabled;
  }catch(e){}
}
async function saveSec(){
  const body='pin='+encodeURIComponent(document.getElementById('secPinIn').value.trim())+
    '&apPass='+encodeURIComponent(document.getElementById('secApIn').value.trim())+
    '&webPinLock='+(document.getElementById('secWebChk').checked?'1':'0')+
    '&oledPinLock='+(document.getElementById('secOledChk').checked?'1':'0');
  const d=await (await api('/api/security',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body})).json();
  document.getElementById('secMsg').textContent=d.ok?'Saved!':'Error';
}
async function saveTg(){
  const body='token='+encodeURIComponent(document.getElementById('tgTokIn').value.trim())+
    '&chatId='+encodeURIComponent(document.getElementById('tgChatIn').value.trim())+
    '&enabled='+(document.getElementById('tgEnChk').checked?'1':'0');
  const d=await (await api('/api/telegram',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body})).json();
  document.getElementById('tgMsg').textContent=d.ok?'Saved!':'Error';
}
async function testTg(){
  document.getElementById('tgMsg').textContent='Sending...';
  const d=await (await api('/api/telegram/test',{method:'POST'})).json();
  document.getElementById('tgMsg').textContent=d.ok?'Sent to Telegram!':'Check Wi-Fi/Token/ChatID';
}
checkAuth();
</script>
</body></html>)rawhtml";

// ============================================================
// Wi-Fi Credentials & Companion State
// ============================================================
static Preferences wifiPrefs;
static WebServer lanServer(80);
static DNSServer dnsServer;

static bool hubActive = false;
static bool hubIsAp = false;
static String hubSsid = "";
static String hubIp = "";
static File uploadHttpFile;

// 2-way ESP32 -> Phone remote command queue (for Phone Storage Streamer)
static String queuedRemoteCmd = "";

static void pushRemoteCmd(const char* cmd) {
  queuedRemoteCmd = String(cmd);
}

static String popRemoteCmd() {
  String c = queuedRemoteCmd;
  queuedRemoteCmd = "";
  return c;
}

// LAN Device & Sharing Service Scanner (own /24 only, 7 standard ports)
static const uint16_t LAN_PORTS[] = { 80, 443, 8080, 8765, 8000, 445, 22 };
static const int LAN_PORT_COUNT = sizeof(LAN_PORTS) / sizeof(LAN_PORTS[0]);
static const int MAX_LAN_DEVICES = 16;

struct LanDevice {
  uint8_t ipLast;
  uint8_t portMask;
};

static LanDevice lanDevices[MAX_LAN_DEVICES];
static int lanDeviceCount = 0;
static bool lanScanning = false;
static int lanScanHost = 1;
static int lanScanPortIdx = 0;
static uint8_t lanFoundMask = 0;
static IPAddress lanBaseIp;

// On-OLED Wi-Fi Password Mini-Keyboard
static const char* KB_SETS[3] = {
  "abcdefghijklmnopqrstuvwxyz0123456789",
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789",
  "!@#$%^&*()-_=+.:/?@[]{}~"
};
static char kbTargetSsid[36] = "";
static char kbPassword[64] = "";
static int kbSetIdx = 0;
static int kbCharIdx = 0;
static bool kbOnAction = false;
static int kbActionIdx = 0; // 0=JOIN, 1=DEL, 2=aA#, 3=ESC

typedef void (*LanOnLiveFrameCallback)();
static LanOnLiveFrameCallback lanOnLiveCb = nullptr;
static AidvOnPlayCallback lanOnPlayCb = nullptr;

// ============================================================
// CORS & Auth Helpers
// ============================================================
static void sendLanCors() {
  lanServer.sendHeader("Access-Control-Allow-Origin", "*");
  lanServer.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  lanServer.sendHeader("Access-Control-Allow-Headers", "Content-Type, X-AIDEN-TOKEN");
  lanServer.sendHeader("Access-Control-Allow-Private-Network", "true");
}

static void sendLanJson(const String& json, int code = 200) {
  sendLanCors();
  lanServer.send(code, "application/json", json);
}

static bool requireLanAuth() {
  if (isHttpAuthed(lanServer)) return true;
  sendLanJson("{\"ok\":false,\"error\":\"auth_required\"}", 401);
  return false;
}

// ============================================================
// Saved Wi-Fi Credential Management
// ============================================================
static void saveWifiCreds(const String& ssid, const String& pass) {
  wifiPrefs.begin("aiden_wifi", false);
  wifiPrefs.putString("ssid", ssid);
  wifiPrefs.putString("pass", pass);
  wifiPrefs.end();
}

static bool loadWifiCreds(String& ssid, String& pass) {
  wifiPrefs.begin("aiden_wifi", true);
  ssid = wifiPrefs.getString("ssid", "");
  pass = wifiPrefs.getString("pass", "");
  wifiPrefs.end();
  return ssid.length() > 0;
}

static bool connectWifiSta(const String& ssid, const String& pass, uint32_t timeoutMs = 9000) {
  if (ssid.length() == 0) return false;
  Serial.print("[WIFI] Connecting to ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  delay(80);
  WiFi.begin(ssid.c_str(), pass.c_str());

  unsigned long deadline = millis() + timeoutMs;
  while (WiFi.status() != WL_CONNECTED && millis() < deadline) {
    delay(200);
    yield();
  }
  if (WiFi.status() == WL_CONNECTED) {
    hubSsid = ssid;
    hubIp = WiFi.localIP().toString();
    hubIsAp = false;
    MDNS.begin("aiden");
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    Serial.print("[WIFI] Connected! IP=");
    Serial.println(hubIp);
    return true;
  }
  Serial.println("[WIFI] STA connect failed.");
  return false;
}

// ============================================================
// LAN Summary & HTTP Server Route Handlers
// ============================================================
static String buildLanJson() {
  IPAddress base = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP() : IPAddress(0, 0, 0, 0);
  String j = "{\"ok\":true,\"scanning\":";
  j += lanScanning ? "true" : "false";
  j += ",\"devices\":[";
  for (int i = 0; i < lanDeviceCount; i++) {
    if (i > 0) j += ",";
    j += "{\"ip\":\"";
    j += String(base[0]) + "." + String(base[1]) + "." + String(base[2]) + "." + String(lanDevices[i].ipLast);
    j += "\",\"ports\":[";
    bool firstP = true;
    for (int k = 0; k < LAN_PORT_COUNT; k++) {
      if (lanDevices[i].portMask & (1 << k)) {
        if (!firstP) j += ",";
        j += String(LAN_PORTS[k]);
        firstP = false;
      }
    }
    j += "]}";
  }
  j += "]}";
  return j;
}

static String buildLanTextSummary() {
  if (lanDeviceCount == 0) return "No LAN devices cached. Run LAN Hub -> Scan LAN on OLED first.";
  IPAddress base = WiFi.localIP();
  String s = "LAN Devices (" + String(lanDeviceCount) + "):\n";
  for (int i = 0; i < lanDeviceCount; i++) {
    s += String(base[0]) + "." + String(base[1]) + "." + String(base[2]) + "." + String(lanDevices[i].ipLast) + " -> ";
    bool firstP = true;
    for (int k = 0; k < LAN_PORT_COUNT; k++) {
      if (lanDevices[i].portMask & (1 << k)) {
        if (!firstP) s += ",";
        s += String(LAN_PORTS[k]);
        firstP = false;
      }
    }
    s += "\n";
  }
  return s;
}

static void registerLanRoutes() {
  static bool routesRegistered = false;
  if (routesRegistered) return;
  routesRegistered = true;

  const char* headerKeys[] = { "X-AIDEN-TOKEN", "Cookie" };
  lanServer.collectHeaders(headerKeys, 2);

  lanServer.on("/", HTTP_GET, []() {
    sendLanCors();
    lanServer.send_P(200, "text/html", PHONE_COMPANION_HTML);
  });

  lanServer.on("/api/auth/status", HTTP_GET, []() {
    String j = "{\"ok\":true,\"locked\":";
    j += secWebPinLock ? "true" : "false";
    j += ",\"authed\":";
    j += isHttpAuthed(lanServer) ? "true" : "false";
    j += "}";
    sendLanJson(j);
  });

  lanServer.on("/api/auth/login", HTTP_POST, []() {
    String pin = lanServer.arg("pin");
    if (!secWebPinLock || verifySecPin(pin)) {
      lanServer.sendHeader("Set-Cookie", "aiden_tok=" + secSessionToken + "; Path=/; SameSite=Lax");
      sendLanJson("{\"ok\":true,\"token\":\"" + secSessionToken + "\"}");
    } else {
      sendLanJson("{\"ok\":false,\"error\":\"wrong_pin\"}", 401);
    }
  });

  lanServer.on("/api/auth/logout", HTTP_POST, []() {
    regenerateSessionToken();
    sendLanJson("{\"ok\":true}");
  });

  lanServer.on("/api/remote_cmd", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    String c = popRemoteCmd();
    sendLanJson("{\"ok\":true,\"cmd\":\"" + c + "\"}");
  });

  lanServer.on("/api/security", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    String j = "{\"ok\":true,\"webPinLock\":";
    j += secWebPinLock ? "true" : "false";
    j += ",\"oledPinLock\":";
    j += secOledPinLock ? "true" : "false";
    j += "}";
    sendLanJson(j);
  });

  lanServer.on("/api/security", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    String newPin = lanServer.arg("pin");
    String newAp  = lanServer.arg("apPass");
    bool webL  = lanServer.hasArg("webPinLock") ? (lanServer.arg("webPinLock") == "1") : secWebPinLock;
    bool oledL = lanServer.hasArg("oledPinLock") ? (lanServer.arg("oledPinLock") == "1") : secOledPinLock;
    saveSecurityConfig(newPin, oledL, webL, newAp);
    sendLanJson("{\"ok\":true}");
  });

  lanServer.on("/api/telegram", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    String j = "{\"ok\":true,\"hasToken\":";
    j += (tgToken.length() >= 10) ? "true" : "false";
    j += ",\"chatId\":\"" + tgChatId + "\",\"enabled\":";
    j += tgEnabled ? "true" : "false";
    j += "}";
    sendLanJson(j);
  });

  lanServer.on("/api/telegram", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    String tok = lanServer.arg("token");
    String cid = lanServer.arg("chatId");
    bool en = lanServer.arg("enabled") == "1";
    saveTelegramConfig(tok, cid, en);
    sendLanJson("{\"ok\":true}");
  });

  lanServer.on("/api/telegram/test", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    bool ok = tgSendMessage(tgChatId, "AIDEN Pocket OS v4 connected! IP: " + hubIp);
    sendLanJson(ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"send_failed\"}", ok ? 200 : 500);
  });

  lanServer.on("/api/vault", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    sendLanJson(getVaultInfoJson());
  });

  lanServer.on("/api/state", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    sendLanJson(getPlayStateJson());
  });

  lanServer.on("/api/lan", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    sendLanJson(buildLanJson());
  });

  lanServer.on("/api/download", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    sendLanCors();
    String raw = lanServer.arg("name");
    char safeBase[28], path[36];
    sanitizeAidvName(raw.c_str(), safeBase, sizeof(safeBase), path, sizeof(path));
    File f = LittleFS.open(path, "r");
    if (!f) {
      lanServer.send(404, "text/plain", "not_found");
      return;
    }
    lanServer.sendHeader("Content-Disposition", String("attachment; filename=\"") + safeBase + "\"");
    lanServer.streamFile(f, "application/octet-stream");
    f.close();
  });

  lanServer.on("/api/play", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    String raw = lanServer.arg("name");
    if (openPlayerClip(raw.c_str(), false)) {
      sendLanJson("{\"ok\":true}");
      if (lanOnPlayCb) lanOnPlayCb();
    } else {
      sendLanJson("{\"ok\":false,\"error\":\"open_fail\"}", 404);
    }
  });

  lanServer.on("/api/delete", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    String raw = lanServer.arg("name");
    bool ok = deleteVaultClip(raw.c_str());
    sendLanJson(ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"not_found\"}", ok ? 200 : 404);
  });

  lanServer.on("/api/wipe", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    wipeAllVaultClips();
    sendLanJson("{\"ok\":true}");
  });

  lanServer.on("/api/ctrl", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    String action = lanServer.arg("action");
    float sec = lanServer.hasArg("sec") ? lanServer.arg("sec").toFloat() : 0.0f;
    remotePlayCtrl(action, sec);
    sendLanJson(getPlayStateJson());
  });

  // Live OLED frame receiver (Phone Storage Infinite Streamer & Camera Mirror)
  lanServer.on("/api/frame", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    String body = lanServer.arg("plain");
    if (body.length() == AIDV_FRAME_BYTES) {
      uint8_t r = lanServer.hasArg("r") ? (uint8_t)lanServer.arg("r").toInt() : 0;
      uint8_t g = lanServer.hasArg("g") ? (uint8_t)lanServer.arg("g").toInt() : 0;
      uint8_t b = lanServer.hasArg("b") ? (uint8_t)lanServer.arg("b").toInt() : 0;
      renderLiveFrame((const uint8_t*)body.c_str(), r, g, b);
      if (lanOnLiveCb) lanOnLiveCb();
      sendLanJson("{\"ok\":true}");
    } else {
      sendLanJson("{\"ok\":false,\"error\":\"expected_1024_bytes\"}", 400);
    }
  });

  lanServer.on("/api/upload", HTTP_POST,
    []() {
      if (!requireLanAuth()) return;
      sendLanJson("{\"ok\":true}");
    },
    []() {
      if (!isHttpAuthed(lanServer)) return;
      HTTPUpload& up = lanServer.upload();
      if (up.status == UPLOAD_FILE_START) {
        closeThumbFile();
        closePlayFile();
        String raw = lanServer.hasArg("name") ? lanServer.arg("name") : up.filename;
        char safeBase[28], path[36];
        sanitizeAidvName(raw.c_str(), safeBase, sizeof(safeBase), path, sizeof(path));
        if (uploadHttpFile) uploadHttpFile.close();
        uploadHttpFile = LittleFS.open(path, "w");
      } else if (up.status == UPLOAD_FILE_WRITE) {
        if (uploadHttpFile) uploadHttpFile.write(up.buf, up.currentSize);
      } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
        if (uploadHttpFile) {
          uploadHttpFile.flush();
          uploadHttpFile.close();
        }
        loadVaultList();
      }
    }
  );

  lanServer.on("/api/wifi/scan", HTTP_GET, []() {
    if (!requireLanAuth()) return;
    int n = WiFi.scanNetworks(false, false);
    String j = "{\"ok\":true,\"networks\":[";
    for (int i = 0; i < n; i++) {
      if (i > 0) j += ",";
      String s = WiFi.SSID(i);
      s.replace("\\", "\\\\");
      s.replace("\"", "\\\"");
      j += "{\"ssid\":\"" + s + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
    }
    j += "]}";
    sendLanJson(j);
  });

  lanServer.on("/api/wifi/connect", HTTP_POST, []() {
    if (!requireLanAuth()) return;
    String ssid = lanServer.arg("ssid");
    String pass = lanServer.arg("password");
    if (ssid.length() == 0) {
      sendLanJson("{\"ok\":false,\"error\":\"missing_ssid\"}", 400);
      return;
    }
    saveWifiCreds(ssid, pass);
    if (connectWifiSta(ssid, pass, 9000)) {
      dnsServer.stop();
      sendLanJson("{\"ok\":true,\"ip\":\"" + hubIp + "\"}");
    } else {
      sendLanJson("{\"ok\":false,\"error\":\"connect_failed\"}", 500);
    }
  });

  lanServer.onNotFound([]() {
    if (lanServer.method() == HTTP_OPTIONS) {
      sendLanCors();
      lanServer.send(204, "text/plain", "");
      return;
    }
    if (hubIsAp) {
      lanServer.sendHeader("Location", "http://192.168.4.1/");
      lanServer.send(302, "text/plain", "");
      return;
    }
    sendLanJson("{\"ok\":false,\"error\":\"not_found\"}", 404);
  });
}

static void startSetupAp() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("AIDEN-CINEMA", secApPass.c_str());
  delay(100);
  IPAddress apIp = WiFi.softAPIP();
  hubIsAp = true;
  hubSsid = "AIDEN-CINEMA";
  hubIp = apIp.toString();
  dnsServer.start(53, "*", apIp);
  registerLanRoutes();
  lanServer.begin();
  hubActive = true;
  Serial.print("[HUB] Setup AP active: AIDEN-CINEMA -> http://");
  Serial.println(hubIp);
}

static void startPhoneHub() {
  String ssid, pass;
  if (loadWifiCreds(ssid, pass) && connectWifiSta(ssid, pass, 8000)) {
    registerLanRoutes();
    lanServer.begin();
    hubActive = true;
    Serial.print("[HUB] Phone Hub live on LAN: http://");
    Serial.print(hubIp);
    Serial.println(" (or http://aiden.local)");
  } else {
    startSetupAp();
  }
}

static void stopPhoneHub() {
  lanScanning = false;
  if (hubActive) {
    dnsServer.stop();
    lanServer.stop();
    hubActive = false;
  }
  if (hubIsAp) {
    WiFi.softAPdisconnect(true);
    hubIsAp = false;
  }
}

static void handleLanServer() {
  if (!hubActive) return;
  if (hubIsAp) dnsServer.processNextRequest();
  lanServer.handleClient();
}

static void initLanCompanion(AidvOnPlayCallback onPlay, LanOnLiveFrameCallback onLive) {
  lanOnPlayCb = onPlay;
  lanOnLiveCb = onLive;
}

// ============================================================
// Non-Blocking Local /24 LAN Device & Service Scanner
// ============================================================
static void startLanScan() {
  if (WiFi.status() != WL_CONNECTED) return;
  lanBaseIp = WiFi.localIP();
  lanDeviceCount = 0;
  lanScanHost = 1;
  lanScanPortIdx = 0;
  lanFoundMask = 0;
  lanScanning = true;
  Serial.println("[LAN] Starting /24 service scan...");
}

static void stepLanScan() {
  if (!lanScanning) return;
  if (lanScanHost > 254 || lanDeviceCount >= MAX_LAN_DEVICES) {
    lanScanning = false;
    Serial.print("[LAN] Scan complete. Found ");
    Serial.print(lanDeviceCount);
    Serial.println(" device(s).");
    return;
  }

  if (lanScanHost == lanBaseIp[3]) {
    lanScanHost++;
    return;
  }

  IPAddress target(lanBaseIp[0], lanBaseIp[1], lanBaseIp[2], lanScanHost);
  WiFiClient c;
  if (c.connect(target, LAN_PORTS[lanScanPortIdx], 55)) {
    lanFoundMask |= (1 << lanScanPortIdx);
    c.stop();
  }

  lanScanPortIdx++;
  if (lanScanPortIdx >= LAN_PORT_COUNT) {
    if (lanFoundMask != 0 && lanDeviceCount < MAX_LAN_DEVICES) {
      lanDevices[lanDeviceCount].ipLast = (uint8_t)lanScanHost;
      lanDevices[lanDeviceCount].portMask = lanFoundMask;
      lanDeviceCount++;
    }
    lanFoundMask = 0;
    lanScanPortIdx = 0;
    lanScanHost++;
  }
}

static void drawLanScanScreen() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_5x8_tr);

  char hdr[32];
  if (lanScanning) {
    snprintf(hdr, sizeof(hdr), "LAN Scan %d/254 (%d)", lanScanHost, lanDeviceCount);
  } else {
    snprintf(hdr, sizeof(hdr), "LAN Found: %d dev", lanDeviceCount);
  }
  u8g2.drawStr(0, 7, hdr);
  u8g2.drawHLine(0, 9, 128);

  if (lanScanning) {
    int pw = (lanScanHost * 124) / 254;
    u8g2.drawFrame(1, 11, 126, 5);
    u8g2.drawBox(2, 12, pw, 3);
  }

  int yStart = lanScanning ? 24 : 19;
  for (int i = 0; i < 4 && i < lanDeviceCount; i++) {
    char row[32];
    String portsStr = "";
    for (int k = 0; k < LAN_PORT_COUNT; k++) {
      if (lanDevices[i].portMask & (1 << k)) {
        if (portsStr.length() > 0) portsStr += ",";
        portsStr += String(LAN_PORTS[k]);
      }
    }
    snprintf(row, sizeof(row), ".%d: %s", lanDevices[i].ipLast, portsStr.c_str());
    u8g2.drawStr(0, yStart + i * 9, row);
  }
  if (lanDeviceCount == 0 && !lanScanning) {
    u8g2.drawStr(6, 36, "No open LAN services");
  }
  u8g2.drawStr(0, 63, lanScanning ? "LEFT: Stop" : "OK:Rescan  LEFT:Back");
  u8g2.sendBuffer();
}

// ============================================================
// LAN Hub OLED Menu Screen
// ============================================================
static int lanHubMenuIdx = 0;

static void drawLanHubScreen() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_5x8_tr);

  if (hubActive) {
    char hdr[32];
    snprintf(hdr, sizeof(hdr), "%s: %s", hubIsAp ? "AP" : "IP", hubIp.c_str());
    u8g2.drawStr(0, 7, hdr);
  } else {
    u8g2.drawStr(0, 7, "LAN Hub & Streamer");
  }
  u8g2.drawHLine(0, 9, 128);

  const char* opts[4] = {
    hubActive ? "Phone Hub: ON" : "Start Phone Hub",
    "Setup Wi-Fi AP",
    "Scan LAN Devices",
    hubActive ? "Stop Hub / Back" : "Back"
  };

  for (int i = 0; i < 4; i++) {
    char row[28];
    snprintf(row, sizeof(row), "%c %s", i == lanHubMenuIdx ? '>' : ' ', opts[i]);
    u8g2.drawStr(2, 20 + i * 10, row);
  }

  if (hubIsAp && hubActive) {
    char apLine[30];
    snprintf(apLine, sizeof(apLine), "AP:AIDEN-CINEMA PIN:%s", secPin.c_str());
    u8g2.drawStr(0, 55, apLine);
  } else if (hubActive) {
    u8g2.drawStr(0, 55, "Open IP or aiden.local");
  }
  u8g2.drawStr(0, 63, "OK:Select  LEFT:Back");
  u8g2.sendBuffer();
}

// ============================================================
// On-OLED Wi-Fi Password Mini-Keyboard
// ============================================================
static void openWifiKeyboard(const String& ssid) {
  strncpy(kbTargetSsid, ssid.c_str(), sizeof(kbTargetSsid) - 1);
  kbTargetSsid[sizeof(kbTargetSsid) - 1] = '\0';
  kbPassword[0] = '\0';
  kbSetIdx = 0;
  kbCharIdx = 0;
  kbOnAction = false;
  kbActionIdx = 0;
}

static void drawWifiKeyboard() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1);
  u8g2.setFont(u8g2_font_5x8_tr);

  char hdr[28];
  snprintf(hdr, sizeof(hdr), "Join: %.16s", kbTargetSsid);
  u8g2.drawStr(0, 7, hdr);
  u8g2.drawHLine(0, 9, 128);

  u8g2.drawFrame(0, 11, 128, 12);
  size_t plen = strlen(kbPassword);
  const char* shown = plen > 23 ? kbPassword + (plen - 23) : kbPassword;
  u8g2.drawStr(2, 20, shown);

  const char* charset = KB_SETS[kbSetIdx];
  int len = (int)strlen(charset);
  for (int off = -5; off <= 5; off++) {
    int idx = (kbCharIdx + off + len) % len;
    int x = 60 + off * 11;
    if (off == 0 && !kbOnAction) {
      u8g2.drawBox(x - 1, 27, 9, 11);
      u8g2.setDrawColor(0);
    }
    char ch[2] = { charset[idx], '\0' };
    u8g2.drawStr(x + 1, 36, ch);
    u8g2.setDrawColor(1);
  }

  const char* acts[4] = { "JOIN", "DEL", "aA#", "ESC" };
  for (int i = 0; i < 4; i++) {
    int x = 4 + i * 31;
    if (kbOnAction && kbActionIdx == i) {
      u8g2.drawBox(x - 2, 42, 27, 11);
      u8g2.setDrawColor(0);
    }
    u8g2.drawStr(x, 51, acts[i]);
    u8g2.setDrawColor(1);
  }

  u8g2.drawStr(0, 63, "U/D:Row L/R:Pick OK:Hit");
  u8g2.sendBuffer();
}
