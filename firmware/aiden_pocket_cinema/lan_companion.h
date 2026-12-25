#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <U8g2lib.h>

#include "aidv_vault.h"

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;

// ============================================================
// Embedded Mobile-Friendly Phone Companion Web App (zero CDNs)
// ============================================================
static const char PHONE_COMPANION_HTML[] PROGMEM = R"rawhtml(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AIDEN Phone Hub</title>
<style>
body{margin:0;background:#090b10;color:#e6ebf5;font-family:system-ui,sans-serif;padding:12px;max-width:560px;margin:auto}
h1{font-size:17px;margin:4px 0 10px;letter-spacing:.08em;color:#f43f5e}
.tabs{display:flex;gap:6px;margin-bottom:12px}
.tabs button{flex:1;padding:9px;border:1px solid #263042;border-radius:8px;background:#121722;color:#cbd5e1;font-weight:600}
.tabs button.on{background:#e11d48;color:#fff;border-color:#be123c}
.card{background:#111520;border:1px solid #232c3d;border-radius:12px;padding:12px;margin-bottom:12px}
.item{display:flex;justify-content:space-between;align-items:center;padding:8px;border:1px solid #232c3d;border-radius:8px;margin-top:8px;background:#0b0e15;gap:8px}
.item small{display:block;color:#8892a8;font-size:11px}
button,a.btn{padding:6px 10px;border:1px solid #303a4f;border-radius:7px;background:#1a2232;color:#fff;text-decoration:none;font-size:12px;font-weight:600}
button.cyan{background:#0e7490;border-color:#155e75}
button.red{background:#4c1118;border-color:#9f1239}
input,select{width:100%;box-sizing:border-box;padding:8px;border-radius:7px;border:1px solid #2e384e;background:#0b0e15;color:#fff;margin-top:6px}
.bar{height:8px;background:#0b0e15;border-radius:9px;overflow:hidden;margin:6px 0}
.bar div{height:100%;background:linear-gradient(90deg,#06b6d4,#e11d48);width:0%}
.pane{display:none}.pane.on{display:block}
</style>
</head>
<body>
<h1>AIDEN PHONE HUB</h1>
<div class="tabs">
  <button id="t1" class="on" onclick="tab(1)">Vault</button>
  <button id="t2" onclick="tab(2)">Audio Sync</button>
  <button id="t3" onclick="tab(3)">Wi-Fi &amp; LAN</button>
</div>

<div id="p1" class="pane on">
  <div class="card">
    <div style="display:flex;justify-content:space-between;font-size:12px"><span id="stxt">Loading vault...</span><button onclick="loadVault()">Refresh</button></div>
    <div class="bar"><div id="sbar"></div></div>
    <div id="clist"></div>
  </div>
  <div class="card">
    <strong style="font-size:13px">Upload .aidv Clip</strong>
    <input type="file" id="upFile" accept=".aidv">
    <div style="margin-top:8px"><button class="cyan" onclick="uploadClip()">Upload to ESP32</button> <span id="upMsg" style="font-size:12px;color:#94a3b8"></span></div>
  </div>
</div>

<div id="p2" class="pane">
  <div class="card">
    <strong style="font-size:13px">Sync Phone Sound to OLED Video</strong>
    <p style="font-size:12px;color:#94a3b8;margin:6px 0">Pick the original video/audio file on your phone so your phone speakers/earbuds stay locked to the ESP32 OLED playback.</p>
    <input type="file" id="audFile" accept="audio/*,video/*">
    <audio id="aud" controls style="width:100%;margin-top:8px"></audio>
    <div style="display:flex;gap:6px;margin-top:8px;flex-wrap:wrap">
      <button class="cyan" id="syncBtn" onclick="toggleSync()">Start Sync</button>
      <button onclick="ctrl('toggle')">Play/Pause</button>
      <button onclick="ctrl('seek',((lastSec||0)+5))">+5s</button>
      <button onclick="ctrl('stop')">Stop</button>
    </div>
    <div id="syncTxt" style="font-size:12px;color:#94a3b8;margin-top:6px">ESP32: idle</div>
  </div>
</div>

<div id="p3" class="pane">
  <div class="card">
    <strong style="font-size:13px">Connect ESP32 to Wi-Fi</strong>
    <div style="display:flex;gap:6px;margin-top:6px"><button onclick="scanWifi()">Scan Networks</button><span id="wifiMsg" style="font-size:12px;color:#94a3b8;align-self:center"></span></div>
    <select id="ssidSel" onchange="document.getElementById('ssidIn').value=this.value"><option value="">-- pick scanned Wi-Fi --</option></select>
    <input id="ssidIn" placeholder="Wi-Fi SSID">
    <input id="passIn" type="password" placeholder="Password (leave blank if open)">
    <div style="margin-top:8px"><button class="cyan" onclick="joinWifi()">Save &amp; Connect</button></div>
  </div>
  <div class="card">
    <div style="display:flex;justify-content:space-between;align-items:center">
      <strong style="font-size:13px">Discovered LAN Devices &amp; Ports</strong>
      <button onclick="loadLan()">Refresh</button>
    </div>
    <div id="lanList" style="font-size:12px;color:#94a3b8;margin-top:8px">Run "LAN Hub -> Scan LAN" on the ESP32 OLED first.</div>
  </div>
</div>

<script>
let syncTimer=null,lastSec=0;
function tab(n){
  for(let i=1;i<=3;i++){
    document.getElementById('t'+i).className=(i===n?'on':'');
    document.getElementById('p'+i).className=(i===n?'pane on':'pane');
  }
  if(n===1)loadVault();if(n===3)loadLan();
}
async function loadVault(){
  const d=await (await fetch('/api/vault')).json();
  if(!d.ok)return;
  const pct=d.total?Math.min(100,d.used*100/d.total):0;
  document.getElementById('stxt').textContent=(d.used/1024).toFixed(0)+' / '+(d.total/1024).toFixed(0)+' KB ('+d.files.length+' clips)';
  document.getElementById('sbar').style.width=pct+'%';
  const box=document.getElementById('clist');box.innerHTML='';
  d.files.forEach(f=>{
    const dur=f.fps?(f.frames/f.fps).toFixed(1):'?';
    const el=document.createElement('div');el.className='item';
    el.innerHTML='<div><strong>'+(f.title||f.name)+'</strong><small>'+f.name+' · '+(f.size/1024).toFixed(1)+'KB · '+dur+'s · v'+(f.ver||1)+'</small></div>'+
      '<div style="display:flex;gap:4px"><button class="cyan" onclick="playClip(\''+f.name+'\')">Play</button>'+
      '<a class="btn" href="/api/download?name='+encodeURIComponent(f.name)+'" download>Save</a>'+
      '<button class="red" onclick="delClip(\''+f.name+'\')">X</button></div>';
    box.appendChild(el);
  });
}
async function playClip(n){await fetch('/api/play?name='+encodeURIComponent(n),{method:'POST'});}
async function delClip(n){if(!confirm('Delete '+n+'?'))return;await fetch('/api/delete?name='+encodeURIComponent(n),{method:'POST'});loadVault();}
async function uploadClip(){
  const f=document.getElementById('upFile').files[0];if(!f)return;
  const msg=document.getElementById('upMsg');msg.textContent='Uploading...';
  const fd=new FormData();fd.append('file',f,f.name);
  const r=await fetch('/api/upload?name='+encodeURIComponent(f.name),{method:'POST',body:fd});
  msg.textContent=r.ok?'Done!':'Failed';loadVault();
}
document.getElementById('audFile').onchange=e=>{
  const f=e.target.files[0];if(!f)return;
  document.getElementById('aud').src=URL.createObjectURL(f);
};
async function ctrl(a,sec){
  const u='/api/ctrl?action='+encodeURIComponent(a)+(sec!==undefined?'&sec='+sec.toFixed(2):'');
  await fetch(u,{method:'POST'});
}
function toggleSync(){
  const b=document.getElementById('syncBtn'),aud=document.getElementById('aud');
  if(syncTimer){clearInterval(syncTimer);syncTimer=null;b.textContent='Start Sync';aud.pause();return;}
  b.textContent='Stop Sync';
  syncTimer=setInterval(async()=>{
    try{
      const s=await (await fetch('/api/state')).json();lastSec=s.sec||0;
      document.getElementById('syncTxt').textContent='ESP32: '+(s.playing?(s.paused?'PAUSED ':'PLAY '):'IDLE ')+lastSec.toFixed(1)+'s ('+s.speed+'x)';
      if(!aud.src)return;
      if(s.playing&&!s.paused){
        if(Math.abs(aud.currentTime-lastSec)>0.45)aud.currentTime=lastSec;
        aud.playbackRate=s.speed||1;
        if(aud.paused)aud.play().catch(()=>{});
      }else{if(!aud.paused)aud.pause();}
    }catch(e){}
  },250);
}
async function scanWifi(){
  document.getElementById('wifiMsg').textContent='Scanning...';
  const d=await (await fetch('/api/wifi/scan')).json();
  const sel=document.getElementById('ssidSel');sel.innerHTML='<option value="">-- pick scanned Wi-Fi --</option>';
  (d.networks||[]).forEach(n=>{
    const o=document.createElement('option');o.value=n.ssid;o.textContent=n.ssid+' ('+n.rssi+'dBm)';sel.appendChild(o);
  });
  document.getElementById('wifiMsg').textContent=(d.networks||[]).length+' found';
}
async function joinWifi(){
  const ssid=document.getElementById('ssidIn').value,pass=document.getElementById('passIn').value;
  if(!ssid)return;
  document.getElementById('wifiMsg').textContent='Connecting...';
  const r=await fetch('/api/wifi/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'ssid='+encodeURIComponent(ssid)+'&password='+encodeURIComponent(pass)});
  const d=await r.json();
  document.getElementById('wifiMsg').textContent=d.ok?('Connected: '+d.ip):('Failed: '+d.error);
}
async function loadLan(){
  const d=await (await fetch('/api/lan')).json();
  const box=document.getElementById('lanList');
  if(!d.devices||!d.devices.length){box.textContent='No devices found yet (run LAN Scan on OLED).';return;}
  box.innerHTML=d.devices.map(x=>'<div class="item"><div><strong>'+x.ip+'</strong><small>Ports: '+x.ports.join(', ')+'</small></div></div>').join('');
}
loadVault();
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

// LAN Device & Sharing Service Scanner (own /24 only, 7 standard ports)
static const uint16_t LAN_PORTS[] = { 80, 443, 8080, 8765, 8000, 445, 22 };
static const int LAN_PORT_COUNT = sizeof(LAN_PORTS) / sizeof(LAN_PORTS[0]);
static const int MAX_LAN_DEVICES = 16;

struct LanDevice {
  uint8_t ipLast;
  uint8_t portMask; // bit k => LAN_PORTS[k] open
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
static int kbActionIdx = 0; // 0=OK, 1=DEL, 2=SET, 3=CAN

// Callback hooks from main sketch
typedef void (*LanOnLiveFrameCallback)();
static LanOnLiveFrameCallback lanOnLiveCb = nullptr;
static AidvOnPlayCallback lanOnPlayCb = nullptr;

// ============================================================
// CORS Helpers
// ============================================================
static void sendLanCors() {
  lanServer.sendHeader("Access-Control-Allow-Origin", "*");
  lanServer.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  lanServer.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  lanServer.sendHeader("Access-Control-Allow-Private-Network", "true");
}

static void sendLanJson(const String& json, int code = 200) {
  sendLanCors();
  lanServer.send(code, "application/json", json);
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
    Serial.print("[WIFI] Connected! IP=");
    Serial.println(hubIp);
    return true;
  }
  Serial.println("[WIFI] STA connect failed.");
  return false;
}

// ============================================================
// HTTP Server Route Handlers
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

static void registerLanRoutes() {
  static bool routesRegistered = false;
  if (routesRegistered) return;
  routesRegistered = true;

  lanServer.on("/", HTTP_GET, []() {
    sendLanCors();
    lanServer.send_P(200, "text/html", PHONE_COMPANION_HTML);
  });

  lanServer.on("/api/vault", HTTP_GET, []() {
    sendLanJson(getVaultInfoJson());
  });

  lanServer.on("/api/state", HTTP_GET, []() {
    sendLanJson(getPlayStateJson());
  });

  lanServer.on("/api/lan", HTTP_GET, []() {
    sendLanJson(buildLanJson());
  });

  lanServer.on("/api/download", HTTP_GET, []() {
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
    String raw = lanServer.arg("name");
    if (openPlayerClip(raw.c_str(), false)) {
      sendLanJson("{\"ok\":true}");
      if (lanOnPlayCb) lanOnPlayCb();
    } else {
      sendLanJson("{\"ok\":false,\"error\":\"open_fail\"}", 404);
    }
  });

  lanServer.on("/api/delete", HTTP_POST, []() {
    String raw = lanServer.arg("name");
    bool ok = deleteVaultClip(raw.c_str());
    sendLanJson(ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"not_found\"}", ok ? 200 : 404);
  });

  lanServer.on("/api/wipe", HTTP_POST, []() {
    wipeAllVaultClips();
    sendLanJson("{\"ok\":true}");
  });

  lanServer.on("/api/ctrl", HTTP_POST, []() {
    String action = lanServer.arg("action");
    float sec = lanServer.hasArg("sec") ? lanServer.arg("sec").toFloat() : 0.0f;
    remotePlayCtrl(action, sec);
    sendLanJson(getPlayStateJson());
  });

  // Live OLED viewfinder frame receiver (1024 raw bytes)
  lanServer.on("/api/frame", HTTP_POST, []() {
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

  // Streaming multipart upload straight to LittleFS
  lanServer.on("/api/upload", HTTP_POST,
    []() {
      sendLanJson("{\"ok\":true}");
    },
    []() {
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
    // Captive portal redirect to phone hub UI when in AP mode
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
  WiFi.softAP("AIDEN-CINEMA", "aiden1234");
  delay(100);
  IPAddress apIp = WiFi.softAPIP();
  hubIsAp = true;
  hubSsid = "AIDEN-CINEMA";
  hubIp = apIp.toString();
  dnsServer.start(53, "*", apIp);
  registerLanRoutes();
  lanServer.begin();
  hubActive = true;
  Serial.print("[HUB] Setup AP active: AIDEN-CINEMA / aiden1234 -> http://");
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
    u8g2.drawStr(0, 7, "LAN Hub (OFF)");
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
    u8g2.drawStr(0, 56, "AP:AIDEN-CINEMA/aiden1234");
  } else if (hubActive) {
    u8g2.drawStr(0, 56, "Open IP or aiden.local");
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

  // Password display box
  u8g2.drawFrame(0, 11, 128, 12);
  size_t plen = strlen(kbPassword);
  const char* shown = plen > 23 ? kbPassword + (plen - 23) : kbPassword;
  u8g2.drawStr(2, 20, shown);

  // Character strip centered on kbCharIdx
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

  // Action row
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
