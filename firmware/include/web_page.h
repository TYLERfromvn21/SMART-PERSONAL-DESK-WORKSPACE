#pragma once
// Trang web cuc bo (T07): http://smartdesk.local  hoac http://<IP cua board>
const char INDEX_HTML[] PROGMEM = R"rawliteral(<!doctype html><html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Smart Desk</title>
<style>
:root{--bg:#0f172a;--card:#1e293b;--tx:#e2e8f0;--mut:#94a3b8;--ok:#22c55e;--warn:#f59e0b;--bad:#ef4444}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,sans-serif;background:var(--bg);color:var(--tx);padding:16px}
h1{font-size:20px;margin:0 0 12px}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:10px}
.c{background:var(--card);border-radius:12px;padding:12px}.c small{color:var(--mut);display:block}.c b{font-size:22px}
.row{display:flex;gap:8px;flex-wrap:wrap;margin-top:12px}button{background:#334155;color:var(--tx);border:0;border-radius:8px;padding:10px 14px;font-size:14px;cursor:pointer}
button:hover{background:#475569}#post{font-weight:700}
</style></head><body>
<h1>Smart Study Desk</h1>
<div class="grid">
<div class="c"><small>Nhiet do</small><b id="t">--</b></div>
<div class="c"><small>Do am</small><b id="h">--</b></div>
<div class="c"><small>Anh sang</small><b id="l">--</b></div>
<div class="c"><small>Khoang cach</small><b id="d">--</b></div>
<div class="c"><small>Tu the</small><b id="post">--</b></div>
<div class="c"><small>Thoi gian ngoi</small><b id="sit">--</b></div>
<div class="c"><small>Quat</small><b id="fan">--</b></div>
<div class="c"><small>WiFi RSSI</small><b id="rssi">--</b></div>
</div>
<div class="row">
<button onclick="api('fan?on=1')">Bat quat</button><button onclick="api('fan?on=0')">Tat quat</button>
<button onclick="api('fan_auto?on=1')">Quat tu dong</button>
<button onclick="api('rgb?color=ff0000')">Den do</button><button onclick="api('rgb?color=00ff00')">Den xanh</button>
<button onclick="api('rgb?color=0000ff')">Den lam</button><button onclick="api('rgb?color=auto')">Den tu dong</button>
<button onclick="api('reset')">Reset dong ho ngoi</button>
</div>
<script>
const $=i=>document.getElementById(i);
async function api(p){await fetch('/api/'+p);load()}
async function load(){try{const s=await (await fetch('/api/state')).json();
$('t').textContent=(s.temperature??'--')+' C';$('h').textContent=(s.humidity??'--')+' %';
$('l').textContent=s.light+' %';$('d').textContent=(s.distance??'--')+' cm';
$('post').textContent=s.posture;$('post').style.color=s.posture=='good'?'var(--ok)':s.posture=='too_close'?'var(--bad)':'var(--mut)';
$('sit').textContent=s.sit_minutes+'/'+s.pomodoro_min+' ph';$('fan').textContent=s.fan?'BAT':'TAT';$('rssi').textContent=s.rssi+' dBm';
}catch(e){}}
load();setInterval(load,2000);
</script></body></html>)rawliteral";
