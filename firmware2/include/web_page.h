#pragma once
// Trang web cuc bo (T07): http://smartdesk.local  hoac http://<IP cua board>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="vi">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width,initial-scale=1">
    <title>Smart Desk</title>
    <style>
        :root{
            color-scheme:dark;
            --bg:#0f172a;
            --card:#1e293b;
            --tx:#e2e8f0;
            --mut:#94a3b8;
            --ok:#22c55e;
            --warn:#f59e0b;
            --bad:#ef4444
        }

        *{
            box-sizing:border-box
        }

        body{
            margin:0;
            font-family:system-ui,sans-serif;
            background:var(--bg);
            color:var(--tx);
            padding:16px;
            max-width:820px;
            margin:0 auto
        }
        
        h1{
            font-size:20px;
            margin:0 0 12px;
            display:flex;
            justify-content:space-between;
            align-items:center;
            gap:8px
        }

        h2{
            font-size:14px;
            color:var(--mut);
            margin:16px 0 6px;
            font-weight:600
        }

        #conn{
            font-size:12px;
            font-weight:700
        }
    
        .grid{
            display:grid;
            grid-template-columns:repeat(auto-fit, minmax(140px,1fr));
            gap:10px
        }
    
        .c{
            background:var(--card);
            border-radius:12px;
            padding:12px
        }
        
        .c small{
            color:var(--mut);
            display:block
        }
        
        .c b{font-size:20px}

        .row{
            display:flex;
            gap:8px;
            flex-wrap:wrap;
            align-items:center
        }
    
        button{
            background:#334155;
            color:var(--tx);
            border:0;
            border-radius:8px;
            padding:10px 14px;
            font-size:14px;
            cursor:pointer
        }
        
        button:hover{background:#475569}
    
        input{
            background:#0b1220;
            color:var(--tx);
            border:1px solid #334155;
            border-radius:8px;
            padding:9px;
            font-size:14px
        }

        input[type=number]{width:90px}
        input[type=text]{
            flex:1;
            min-width:160px
        }
        
        input[type=color]{
            padding:2px;
            width:46px;
            height:38px
        }
        
        #alert{
            display:none;
            margin:0 0 12px;
            padding:12px;
            border-radius:12px;
            font-weight:700
        }
        
        #note{
            min-height:20px;
            margin-top:10px;
            font-size:13px
        }

        .ok{color:var(--ok)}
        .bad{color:var(--bad)}
        .mut{color:var(--mut)}
        footer{
            margin-top:16px;
            font-size:12px;
            color:var(--mut)
        }
    </style>
</head>
<body>
    <h1>
        <span>Smart Study Desk</span>
        <span id="conn" class="mut">...</span>
    </h1>
    <div id="alert"></div>

    <div class="grid">
        <div class="c">
            <small>Nhiet do</small>
            <b id="t">--</b>
        </div>

        <div class="c">
            <small>Do am</small>
            <b id="h">--</b>
        </div>

        <div class="c">
            <small>Anh sang</small>
            <b id="l">--</b>
        </div>

        <div class="c">
            <small>Khoang cach</small>
            <b id="d">--</b>
        </div>

        <div class="c">
            <small>Tu the</small>
            <b id="post">--</b>
        </div>

        <div class="c">
            <small>Co nguoi ngoi</small>
            <b id="pres">--</b>
        </div>

        <div class="c">
            <small>Chuyen dong (PIR)</small>
            <b id="pir">--</b>
        </div>

        <div class="c">
            <small>Thoi gian ngoi</small>
            <b id="sit">--</b>
        </div>

        <div class="c">
            <small>Quat</small>
            <b id="fan">--</b>
        </div>

        <div class="c">
            <small>Den RGB</small>
            <b id="rgb">--</b>
        </div>

        <div class="c">
            <small>WiFi RSSI</small>
            <b id="rssi">--</b>
        </div>
    </div>

    <h2>Quat</h2>
    <div class="row">
        <button onclick="api('fan?on=1')">Bat quat</button>
        <button onclick="api('fan?on=0')">Tat quat</button>
        <button onclick="api('fan_auto?on=1')">Quat tu dong</button>
    </div>

    <h2>Den RGB</h2>
    <div class="row">
        <button onclick="api('rgb?color=ff0000')">Do</button>
        <button onclick="api('rgb?color=00ff00')">Xanh la</button>
        <button onclick="api('rgb?color=0000ff')">Xanh lam</button>
        <input type="color" id="pick" value="#00ff40">
        <button onclick="api('rgb?color='+$('pick').value.slice(1))">Dat mau</button>
        <button onclick="api('rgb?color=auto')">Tu dong</button>
    </div>

    <h2>Dong ho ngoi (Pomodoro)</h2>
    <div class="row">
        <input type="number" id="pomo" min="1" max="240" value="25">
        <button onclick="sendPomo()">Dat so phut</button>
        <button onclick="api('reset')">Reset dong ho ngoi</button>
    </div>

    <h2>Thong diep tren LCD</h2>
    <div class="row">
        <input type="text" id="txt" maxlength="32" placeholder="Toi da 32 ky tu, khong dau">
        <button onclick="sendMsg()">Gui</button>
    </div>

    <div id="note"></div>
    <footer id="foot"></footer>

    <script>
        const $ = i => document.getElementById(i);
        let busy = false;

        function say(t,bad) {
            const e = $('note');
            e.textContent = t;
            e.className = bad ? 'bad' : 'ok'
        }

        async function get(p) {
            const ctl = new AbortController();
            const to = setTimeout(() => ctl.abort(),3000);
            try {
                const r = await fetch('/api/' + p, {cache:'no-store', signal:ctl.signal});
                if (!r.ok) {
                    let m = 'HTTP ' + r.status;
                    try {
                        m = (await r.json()).error||m
                    }
                    catch(e){}
                    throw new Error(m)
                }
                return await r.json();
            }
            finally {clearTimeout(to)}
        }

        async function api(p) {
            try {
                await get(p);
                say('Da gui lenh', false)
            }
            catch(e) {say('Loi: ' + e.message, true)}
            load();
        }

        function sendPomo() {
            const m = parseInt($('pomo').value,10);
            if (!(m >= 1 && m <= 240)) {
                say('Nhap tu 1 den 240 phut', true);
                return
            }
            api('pomodoro?min=' + m);
        }

        function sendMsg() {
            const t = $('txt').value.replace(/[^\x20-\x7E]/g,'').slice(0,32);   // LCD chi hien thi ASCII
            if (!t) {
                say('Nhap noi dung (chi ky tu ASCII)', true);
                return
            }
            api('msg?text=' + encodeURIComponent(t));
        }

        function showAlert(s) {
            const a = $('alert');
            if (s.break_alert) {
                a.textContent = 'Ban da ngoi qua lau - hay nghi giai lao!';
                a.style.background = 'var(--warn)';
                a.style.color = '#111';
                a.style.display = 'block'
            }
            else if (s.posture === 'too_close') {
                a.textContent = 'Ban ngoi qua gan man hinh!';
                a.style.background = 'var(--bad)';
                a.style.color = '#fff';
                a.style.display = 'block'
            }
            else a.style.display = 'none';
        }

        async function load() {
            if (busy) return;
            busy = true;
            try {
                const s=await get('state');
                $('t').textContent = (s.temperature??'--')+' C';
                $('h').textContent = (s.humidity??'--')+' %';
                $('l').textContent = (s.light??'--')+' %';
                $('d').textContent = (s.distance??'--')+' cm';
                $('post').textContent = s.posture;
                $('post').style.color = s.posture === 'good' ? 'var(--ok)': s.posture === 'too_close' ? 'var(--bad)' : 'var(--mut)';
                $('pres').textContent= s.presence ? 'Co' : 'Khong';
                $('pir').textContent= s.motion ? 'Co' : 'Khong';
                $('sit').textContent = s.sit_minutes +'/' + s.pomodoro_min +' ph';
                $('fan').textContent = (s.fan ? 'BAT' : 'TAT') + (s.fan_auto ? ' (tu dong)' : ' (thu cong)');
                $('rgb').textContent = s.rgb_auto ? 'Tu dong' : 'Thu cong';
                $('rssi').textContent = s.rssi + ' dBm';
                $('foot').textContent = 'FW ' + s.fw + '  |  IP ' + s.ip + '  |  Uptime ' + Math.floor(s.uptime/60) + ' ph';
                showAlert(s);
                $('conn').textContent = 'ONLINE';
                $('conn').className = 'ok';
            }
            catch(e){
                $('conn').textContent = 'MAT KET NOI';
                $('conn').className = 'bad';
            }
            finally{busy=false}
        }

        load();
        setInterval(load,2000);
    </script>
</body>
</html>)rawliteral";