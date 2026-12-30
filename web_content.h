#pragma once
#include <pgmspace.h>

// =============================================================================
// web_content.h — Embedded Web App HTML/CSS/JS for Smart Matic Spray
// Generated for ESP32-C3 Arduino project
// =============================================================================

// Login page
static const char LOGIN_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Matic Spray - Login</title>
<style>
:root{--bg:#0f0f1a;--card:#1a1a2e;--accent:#6C63FF;--ok:#4CAF50;--warn:#FF9800;--err:#F44336;--fg:#e0e0e0;--muted:#888;--r:12px}
*{box-sizing:border-box;margin:0;padding:0}
body{background:var(--bg);color:var(--fg);font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;min-height:100vh;display:flex;align-items:center;justify-content:center;padding:16px}
.card{background:var(--card);border-radius:var(--r);padding:40px 32px;width:100%;max-width:380px;box-shadow:0 8px 32px rgba(0,0,0,0.4)}
.logo{text-align:center;font-size:2.5rem;margin-bottom:8px}
h1{text-align:center;font-size:1.4rem;font-weight:600;margin-bottom:4px}
.sub{text-align:center;color:var(--muted);font-size:0.85rem;margin-bottom:32px}
.field{margin-bottom:20px}
label{display:block;font-size:0.85rem;color:var(--muted);margin-bottom:6px}
.pw-wrap{position:relative}
input{width:100%;background:#0f0f1a;border:1px solid #333;border-radius:8px;padding:12px 14px;color:var(--fg);font-size:1rem;outline:none;transition:border-color 0.2s}
input:focus{border-color:var(--accent)}
#p{padding-right:48px}
.eye{position:absolute;right:0;top:0;height:100%;width:44px;background:transparent;border:none;cursor:pointer;color:var(--muted);font-size:0.8rem;font-weight:600;letter-spacing:0}
.btn{width:100%;background:var(--accent);color:#fff;border:none;border-radius:8px;padding:13px;font-size:1rem;font-weight:600;cursor:pointer;margin-top:8px}
.btn:disabled{opacity:0.5;cursor:not-allowed}
.msg{margin-top:16px;padding:10px 14px;border-radius:8px;font-size:0.9rem;display:none;text-align:center}
.msg.e{background:rgba(244,67,54,0.15);color:var(--err);display:block}
.msg.w{background:rgba(255,152,0,0.15);color:var(--warn);display:block}
</style>
</head>
<body>
<div class="card">
  <div class="logo">&#127807;</div>
  <h1>Smart Matic Spray</h1>
  <p class="sub">Masuk untuk melanjutkan</p>
  <div class="field">
    <label for="u">Username</label>
    <input id="u" type="text" autocomplete="username" placeholder="admin">
  </div>
  <div class="field">
    <label for="p">Password</label>
    <div class="pw-wrap">
      <input id="p" type="password" autocomplete="current-password" placeholder="Password">
      <button type="button" class="eye" id="eyeBtn" title="Tampilkan/sembunyikan password">
        <svg id="eyeIcon" xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"/><circle cx="12" cy="12" r="3"/></svg>
      </button>
    </div>
  </div>
  <button class="btn" id="btn">Masuk</button>
  <div class="msg" id="msg"></div>
</div>
<script>
function togglePwd(){
var p=document.getElementById('p');
var icon=document.getElementById('eyeIcon');
if(p.type==='password'){
p.type='text';
icon.innerHTML='<path d="M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94M9.9 4.24A9.12 9.12 0 0 1 12 4c7 0 11 8 11 8a18.5 18.5 0 0 1-2.16 3.19m-6.72-1.07a3 3 0 1 1-4.24-4.24"/><line x1="1" y1="1" x2="23" y2="23"/>';
} else {
p.type='password';
icon.innerHTML='<path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"/><circle cx="12" cy="12" r="3"/>';
}
}
function doLogin(){
var u=document.getElementById('u').value.trim();
var pw=document.getElementById('p').value;
var btn=document.getElementById('btn');
clearMsg();
if(!u||!pw){showMsg('Username dan password wajib diisi.','e');return;}
btn.disabled=true;btn.textContent='Memproses...';
fetch('/api/login',{
method:'POST',
headers:{'Content-Type':'application/json'},
body:JSON.stringify({username:u,password:pw})
}).then(function(r){
return r.json().then(function(d){return{ok:r.ok,status:r.status,data:d};});
}).then(function(res){
btn.disabled=false;btn.textContent='Masuk';
if(res.status===429){showMsg('Terlalu banyak percobaan. Coba lagi nanti.','w');return;}
if(!res.ok){showMsg(res.data.error||'Login gagal. Periksa username/password.','e');return;}
var tok=res.data.token;
try{localStorage.setItem('token',tok);}catch(ex){}
try{sessionStorage.setItem('token',tok);}catch(ex){}
window.location.href='/app?t='+encodeURIComponent(tok);
}).catch(function(err){
btn.disabled=false;btn.textContent='Masuk';
showMsg('Gagal terhubung: '+(err&&err.message?err.message:'unknown'),'e');
});
}
function showMsg(t,c){var m=document.getElementById('msg');m.textContent=t;m.className='msg '+c;}
function clearMsg(){var m=document.getElementById('msg');m.className='msg';m.textContent='';}
window.addEventListener('load',function(){
document.getElementById('btn').addEventListener('click',doLogin);
document.getElementById('eyeBtn').addEventListener('click',togglePwd);
document.addEventListener('keydown',function(e){if(e.key==='Enter')doLogin();});
});
</script>
</body>
</html>
)rawliteral";
static const size_t LOGIN_HTML_LEN = sizeof(LOGIN_HTML) - 1;

// Main App page
static const char APP_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Matic Spray</title>
<style>
:root{--bg-primary:#0f0f1a;--bg-card:#1a1a2e;--color-accent:#6C63FF;--color-success:#4CAF50;--color-warning:#FF9800;--color-danger:#F44336;--text-primary:#e0e0e0;--text-muted:#888;--radius:12px;--transition:0.2s ease}
*{box-sizing:border-box;margin:0;padding:0}
body{background:var(--bg-primary);color:var(--text-primary);font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;min-height:100vh;padding-bottom:32px}
a{color:var(--color-accent);text-decoration:none}
button{cursor:pointer;font-family:inherit}
.header{background:var(--bg-card);padding:14px 20px;display:flex;align-items:center;justify-content:space-between;box-shadow:0 2px 12px rgba(0,0,0,0.3);position:sticky;top:0;z-index:100}
.header-left{display:flex;align-items:center;gap:10px}
.header-title{font-size:1.15rem;font-weight:700}
.header-time{font-size:0.78rem;color:var(--text-muted);margin-top:2px}
.btn-logout{background:transparent;border:1px solid #444;color:var(--text-muted);border-radius:8px;padding:6px 14px;font-size:0.82rem;transition:all var(--transition)}
.btn-logout:hover{border-color:var(--color-danger);color:var(--color-danger)}
.status-bar{display:flex;gap:8px;padding:10px 20px;flex-wrap:wrap;align-items:center}
.badge{display:inline-flex;align-items:center;gap:5px;padding:4px 10px;border-radius:20px;font-size:0.78rem;font-weight:500}
.badge-wifi-on{background:rgba(76,175,80,0.15);color:var(--color-success)}
.badge-wifi-off{background:rgba(244,67,54,0.15);color:var(--color-danger)}
.badge-ntp-on{background:rgba(76,175,80,0.15);color:var(--color-success)}
.badge-ntp-off{background:rgba(136,136,136,0.15);color:var(--text-muted)}
.badge-power{background:rgba(108,99,255,0.15);color:var(--color-accent)}
.dot{width:7px;height:7px;border-radius:50%;background:currentColor}
.container{max-width:720px;margin:0 auto;padding:16px 16px 0}
.card{background:var(--bg-card);border-radius:var(--radius);padding:20px;margin-bottom:14px}
.card-title{font-size:0.78rem;text-transform:uppercase;letter-spacing:0.08em;color:var(--text-muted);margin-bottom:14px;font-weight:600}
.master-row{display:flex;align-items:center;justify-content:space-between;gap:16px;flex-wrap:wrap}
.master-label{font-size:1.05rem;font-weight:600}
.master-sub{font-size:0.82rem;color:var(--text-muted);margin-top:2px}
.toggle-wrap{display:flex;align-items:center;gap:14px}
.toggle{position:relative;width:56px;height:30px;flex-shrink:0}
.toggle input{opacity:0;width:0;height:0;position:absolute}
.slider{position:absolute;inset:0;background:#333;border-radius:30px;transition:background var(--transition);cursor:pointer}
.slider:before{content:'';position:absolute;width:22px;height:22px;left:4px;top:4px;background:#fff;border-radius:50%;transition:transform var(--transition)}
.toggle input:checked+.slider{background:var(--color-accent)}
.toggle input:checked+.slider:before{transform:translateX(26px)}
.btn-spray{background:var(--color-accent);color:#fff;border:none;border-radius:8px;padding:10px 22px;font-size:0.95rem;font-weight:600;transition:opacity var(--transition)}
.btn-spray:hover{opacity:0.85}
.btn-spray:disabled{opacity:0.4;cursor:not-allowed}
.spray-indicator{display:none;align-items:center;gap:10px;background:rgba(108,99,255,0.12);border:1px solid rgba(108,99,255,0.3);border-radius:8px;padding:10px 16px;margin-top:12px;font-size:0.9rem;color:var(--color-accent)}
.spray-indicator.active{display:flex}
.spin{animation:spin 1s linear infinite;display:inline-block}
@keyframes spin{to{transform:rotate(360deg)}}
.stat-grid{display:grid;grid-template-columns:1fr 1fr;gap:14px}
@media(max-width:480px){.stat-grid{grid-template-columns:1fr}}
.stat-val{font-size:1.6rem;font-weight:700;line-height:1}
.stat-sub{font-size:0.78rem;color:var(--text-muted);margin-top:4px}
.progress-wrap{margin-top:12px}
.progress-bg{background:#0f0f1a;border-radius:6px;height:8px;overflow:hidden}
.progress-bar{height:100%;border-radius:6px;transition:width 0.5s ease,background 0.5s ease}
.progress-label{display:flex;justify-content:space-between;font-size:0.75rem;color:var(--text-muted);margin-top:4px}
.btn-sm{background:transparent;border:1px solid #444;color:var(--text-muted);border-radius:6px;padding:5px 12px;font-size:0.78rem;margin-top:12px;transition:all var(--transition)}
.btn-sm:hover{border-color:var(--color-accent);color:var(--color-accent)}
.warn-badge{display:none;align-items:center;gap:6px;background:rgba(244,67,54,0.12);border:1px solid rgba(244,67,54,0.3);border-radius:6px;padding:5px 10px;font-size:0.75rem;color:var(--color-danger);margin-top:8px}
.warn-badge.show{display:flex}
.last-spray{font-size:0.88rem;color:var(--text-muted)}
.last-spray span{color:var(--text-primary);font-weight:500}
.sched-header{display:flex;align-items:center;justify-content:space-between;margin-bottom:14px}
.btn-add{background:var(--color-accent);color:#fff;border:none;border-radius:8px;padding:7px 16px;font-size:0.85rem;font-weight:600;transition:opacity var(--transition)}
.btn-add:hover{opacity:0.85}
.sched-list{display:flex;flex-direction:column;gap:10px}
.sched-item{background:#0f0f1a;border-radius:8px;padding:12px 14px;display:flex;align-items:flex-start;justify-content:space-between;gap:10px;flex-wrap:wrap}
.sched-info{flex:1;min-width:0}
.sched-label{font-weight:600;font-size:0.92rem;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.sched-meta{font-size:0.75rem;color:var(--text-muted);margin-top:3px}
.sched-actions{display:flex;align-items:center;gap:6px;flex-shrink:0}
.sched-status{background:#1a1a2e;border:1px solid #333;color:var(--text-primary);border-radius:6px;padding:4px 8px;font-size:0.75rem;outline:none;cursor:pointer}
.btn-icon{background:transparent;border:1px solid #333;border-radius:6px;padding:4px 8px;font-size:0.82rem;transition:all var(--transition)}
.btn-icon:hover{border-color:var(--color-accent);color:var(--color-accent)}
.btn-icon.del:hover{border-color:var(--color-danger);color:var(--color-danger)}
.sched-empty{text-align:center;color:var(--text-muted);font-size:0.88rem;padding:20px 0}
.di-row{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
.di-label{font-size:0.95rem;font-weight:500}
.di-sub{font-size:0.78rem;color:var(--text-muted);margin-top:2px}
.di-controls{display:flex;align-items:center;gap:10px}
.di-input-wrap{display:flex;align-items:center;gap:6px}
.di-input{width:70px;background:#0f0f1a;border:1px solid #333;border-radius:6px;padding:6px 10px;color:var(--text-primary);font-size:0.9rem;outline:none;text-align:center}
.di-input:focus{border-color:var(--color-accent)}
.di-unit{font-size:0.8rem;color:var(--text-muted)}
.collapsible-header{display:flex;align-items:center;justify-content:space-between;cursor:pointer;user-select:none}
.collapsible-header h2{font-size:0.78rem;text-transform:uppercase;letter-spacing:0.08em;color:var(--text-muted);font-weight:600}
.chevron{color:var(--text-muted);font-size:0.85rem;transition:transform var(--transition)}
.chevron.open{transform:rotate(180deg)}
.collapsible-body{overflow:hidden;max-height:0;transition:max-height 0.3s ease}
.collapsible-body.open{max-height:2000px}
.settings-grid{display:flex;flex-direction:column;gap:14px;padding-top:14px}
.setting-row{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
.setting-label{font-size:0.88rem;color:var(--text-muted)}
.setting-input{background:#0f0f1a;border:1px solid #333;border-radius:6px;padding:6px 10px;color:var(--text-primary);font-size:0.88rem;outline:none;min-width:80px}
.setting-input:focus{border-color:var(--color-accent)}
.setting-select{background:#0f0f1a;border:1px solid #333;border-radius:6px;padding:6px 10px;color:var(--text-primary);font-size:0.88rem;outline:none;cursor:pointer}
.btn-save{background:var(--color-accent);color:#fff;border:none;border-radius:8px;padding:9px 20px;font-size:0.88rem;font-weight:600;margin-top:6px;transition:opacity var(--transition)}
.btn-save:hover{opacity:0.85}
.btn-danger{background:transparent;border:1px solid var(--color-danger);color:var(--color-danger);border-radius:8px;padding:7px 16px;font-size:0.82rem;transition:all var(--transition)}
.btn-danger:hover{background:rgba(244,67,54,0.1)}
.eye-btn{background:transparent;border:1px solid #444;border-radius:6px;padding:4px 8px;color:var(--text-muted);cursor:pointer;font-size:1rem;line-height:1;flex-shrink:0}
.eye-btn:hover{border-color:var(--color-accent);color:var(--color-accent)}
.log-list{display:flex;flex-direction:column;gap:6px;padding-top:14px}
.log-item{display:flex;align-items:center;justify-content:space-between;padding:8px 12px;background:#0f0f1a;border-radius:6px;font-size:0.82rem}
.log-source{color:var(--color-accent);font-weight:500}
.log-time{color:var(--text-muted)}
.log-empty{text-align:center;color:var(--text-muted);font-size:0.85rem;padding:16px 0}
.log-footer{display:flex;justify-content:flex-end;padding-top:10px}
.modal-overlay{position:fixed;inset:0;background:rgba(0,0,0,0.7);z-index:200;display:none;align-items:center;justify-content:center;padding:16px}
.modal-overlay.active{display:flex}
.modal{background:var(--bg-card);border-radius:var(--radius);padding:24px;width:100%;max-width:480px;max-height:90vh;overflow-y:auto}
.modal-title{font-size:1.05rem;font-weight:700;margin-bottom:20px}
.modal-field{margin-bottom:16px}
.modal-field label{display:block;font-size:0.82rem;color:var(--text-muted);margin-bottom:6px}
.modal-field input,.modal-field select{width:100%;background:#0f0f1a;border:1px solid #333;border-radius:8px;padding:10px 12px;color:var(--text-primary);font-size:0.9rem;outline:none}
.modal-field input:focus,.modal-field select:focus{border-color:var(--color-accent)}
.days-grid{display:grid;grid-template-columns:repeat(7,1fr);gap:6px}
.day-btn{background:#0f0f1a;border:1px solid #333;border-radius:6px;padding:6px 2px;font-size:0.75rem;color:var(--text-muted);text-align:center;cursor:pointer;transition:all var(--transition)}
.day-btn.sel{background:rgba(108,99,255,0.2);border-color:var(--color-accent);color:var(--color-accent)}
.time-row{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.modal-footer{display:flex;gap:10px;justify-content:flex-end;margin-top:20px}
.btn-cancel{background:transparent;border:1px solid #444;color:var(--text-muted);border-radius:8px;padding:9px 18px;font-size:0.9rem;transition:all var(--transition)}
.btn-cancel:hover{border-color:var(--text-primary);color:var(--text-primary)}
.btn-primary{background:var(--color-accent);color:#fff;border:none;border-radius:8px;padding:9px 20px;font-size:0.9rem;font-weight:600;transition:opacity var(--transition)}
.btn-primary:hover{opacity:0.85}
.toast{position:fixed;bottom:24px;left:50%;transform:translateX(-50%) translateY(80px);background:#2a2a3e;color:var(--text-primary);padding:10px 20px;border-radius:8px;font-size:0.88rem;z-index:300;transition:transform 0.3s ease;box-shadow:0 4px 16px rgba(0,0,0,0.4);white-space:nowrap;max-width:90vw;overflow:hidden;text-overflow:ellipsis}
.toast.show{transform:translateX(-50%) translateY(0)}
.toast.success{border-left:3px solid var(--color-success)}
.toast.error{border-left:3px solid var(--color-danger)}
.toast.warn{border-left:3px solid var(--color-warning)}
</style>
</head>
<body>

<header class="header">
  <div class="header-left">
    <span style="font-size:1.5rem">🌿</span>
    <div>
      <div class="header-title">Smart Matic Spray</div>
      <div class="header-time" id="hdrTime">--:--:--</div>
    </div>
  </div>
  <button class="btn-logout" onclick="doLogout()">Keluar</button>
</header>

<div class="status-bar">
  <span class="badge badge-wifi-off" id="badgeWifi" title="Status koneksi WiFi ke jaringan rumah"><span class="dot"></span><span id="wifiTxt">WiFi Off</span></span>
  <span class="badge badge-ntp-off" id="badgeNtp" title="Sinkronisasi waktu otomatis via internet (NTP). Jika Off, waktu diambil dari perangkat Anda saat buka halaman ini."><span class="dot"></span><span id="ntpTxt">NTP Off</span></span>
  <span class="badge badge-power" id="badgePower" title="Active: WiFi selalu on. Balanced: WiFi Modem Sleep, hemat daya. Max Save: WiFi mati otomatis setelah tidak aktif, nyala lagi saat ada jadwal atau akses web.">&#9889; <span id="powerTxt">Normal</span></span>
</div>

<div class="container">

  <div class="card">
    <div class="card-title">Kontrol Utama</div>
    <div class="master-row">
      <div>
        <div class="master-label">Master Switch</div>
        <div class="master-sub" id="masterSub">Sistem nonaktif</div>
      </div>
      <div class="toggle-wrap">
        <label class="toggle">
          <input type="checkbox" id="masterToggle" onchange="setMaster(this.checked)">
          <span class="slider"></span>
        </label>
        <button class="btn-spray" id="btnSpray" onclick="doSpray()">💨 Semprot</button>
      </div>
    </div>
    <div class="spray-indicator" id="sprayIndicator">
      <span class="spin">⏳</span> Menyemprot...
    </div>
  </div>

  <div class="card" style="padding:14px 20px">
    <div class="last-spray">🕐 Semprot terakhir: <span id="lastSprayTxt">—</span></div>
  </div>

  <div class="stat-grid">
    <div class="card">
      <div class="card-title">🔋 Baterai</div>
      <div class="stat-val" id="battPct">—%</div>
      <div class="stat-sub" id="battVolt">— V</div>
      <div class="stat-sub" id="battHours" style="margin-top:2px">— jam tersisa</div>
      <div class="progress-wrap">
        <div class="progress-bg"><div class="progress-bar" id="battBar" style="width:0%;background:var(--color-success)"></div></div>
        <div class="progress-label"><span>0%</span><span>100%</span></div>
      </div>
      <div class="warn-badge" id="battWarn">⚠️ Baterai rendah!</div>
    </div>
    <div class="card">
      <div class="card-title">🧴 Refill</div>
      <div class="stat-val" id="refillPct">—%</div>
      <div class="stat-sub" id="refillCount">— semprot tersisa</div>
      <div class="progress-wrap">
        <div class="progress-bg"><div class="progress-bar" id="refillBar" style="width:0%;background:var(--color-success)"></div></div>
        <div class="progress-label"><span>0%</span><span>100%</span></div>
      </div>
      <div class="warn-badge" id="refillWarn">⚠️ Refill hampir habis!</div>
      <button class="btn-sm" onclick="doRefillReset()">🔄 Reset Refill</button>
    </div>
  </div>

  <div class="card">
    <div class="sched-header">
      <div class="card-title" style="margin-bottom:0">📅 Jadwal</div>
      <button class="btn-add" onclick="openModal(null)">+ Tambah</button>
    </div>
    <div class="sched-list" id="schedList">
      <div class="sched-empty">Belum ada jadwal</div>
    </div>
  </div>

  <div class="card">
    <div class="card-title">&#9201; Interval Default</div>
    <div class="di-row">
      <div>
        <div class="di-label">Aktifkan Interval Default</div>
        <div class="di-sub">Semprot otomatis jika tidak ada jadwal aktif</div>
      </div>
      <div class="di-controls">
        <div class="di-input-wrap">
          <select class="di-input" id="diInterval" style="width:auto;padding:6px 10px;cursor:pointer">
            <option value="5">5 menit</option>
            <option value="10">10 menit</option>
            <option value="15">15 menit</option>
            <option value="20">20 menit</option>
            <option value="30" selected>30 menit</option>
            <option value="45">45 menit</option>
            <option value="60">1 jam</option>
            <option value="90">1,5 jam (90 menit)</option>
            <option value="120">2 jam (120 menit)</option>
            <option value="180">3 jam</option>
            <option value="240">4 jam</option>
            <option value="360">6 jam</option>
            <option value="720">12 jam</option>
            <option value="1440">24 jam</option>
          </select>
        </div>
        <label class="toggle">
          <input type="checkbox" id="diToggle">
          <span class="slider"></span>
        </label>
        <button class="btn-save" id="btnSaveDI" style="padding:6px 14px;font-size:0.82rem;margin-top:0">Simpan</button>
      </div>
    </div>
  </div>

  <div class="card">
    <div class="collapsible-header" onclick="toggleCollapse('settings')">
      <h2>⚙️ Pengaturan</h2>
      <span class="chevron" id="chevron-settings">▼</span>
    </div>
    <div class="collapsible-body" id="body-settings">
      <div class="settings-grid">
        <div class="setting-row">
          <span class="setting-label" title="Normal: WiFi selalu on. Balanced: WiFi hemat daya. Max Save: WiFi mati otomatis saat tidak dipakai.">Mode Daya &#9432;</span>
          <select class="setting-select" id="setPowerMode">
            <option value="0">Normal (WiFi selalu on)</option>
            <option value="1">Balanced (WiFi hemat, respons sedikit lambat)</option>
            <option value="2">Max Save (WiFi auto-off, paling hemat)</option>
          </select>
        </div>
        <div class="setting-row">
          <span class="setting-label">Durasi Semprot</span>
          <select class="setting-select" id="setSprayMs" title="Berapa lama motor aktif saat semprot. Sesuaikan dengan pewangi Anda.">
            <option value="50">Sangat Singkat (50ms)</option>
            <option value="100">Singkat (100ms)</option>
            <option value="150">Agak Singkat (150ms)</option>
            <option value="200">Pendek (200ms)</option>
            <option value="350">Sedang-Pendek (350ms)</option>
            <option value="500">Normal (500ms)</option>
            <option value="750">Sedang-Panjang (750ms)</option>
            <option value="1000" selected>Panjang (1 detik)</option>
            <option value="1500">Sangat Panjang (1.5 detik)</option>
          </select>
        </div>
        <div class="setting-row">
          <span class="setting-label" title="Berapa kali semprot per siklus. Jarak antar semprot otomatis 8 detik.">Jumlah Semprot per Siklus</span>
          <select class="setting-select" id="setSprayRepeat">
            <option value="1" selected>1× (sekali)</option>
            <option value="2">2× (dua kali, jeda 8 detik)</option>
            <option value="3">3× (tiga kali, jeda 8 detik)</option>
            <option value="4">4× (empat kali, jeda 8 detik)</option>
            <option value="5">5× (lima kali, jeda 8 detik)</option>
          </select>
        </div>
        <div class="setting-row">
          <span class="setting-label">Timezone (UTC+)</span>
          <input type="number" class="setting-input" id="setTz" min="-12" max="14" value="7">
        </div>
        <div class="setting-row">
          <span class="setting-label" title="Berapa menit tanpa aktivitas sebelum WiFi dimatikan (hanya berlaku di mode Max Save)">WiFi Auto-Off (menit)</span>
          <input type="number" class="setting-input" id="setWifiTimeout" min="1" max="60" value="5">
        </div>
        <div class="setting-row">
          <span class="setting-label">Username Baru</span>
          <input type="text" class="setting-input" id="setNewUsername" placeholder="Kosongkan jika tidak diubah" style="min-width:160px">
        </div>
        <div class="setting-row">
          <span class="setting-label">Password Baru</span>
          <div style="display:flex;gap:6px;align-items:center">
            <input type="password" class="setting-input" id="setNewPassword" placeholder="Kosongkan jika tidak diubah" style="min-width:140px">
            <button type="button" id="eyeNewPwd" class="eye-btn">&#128065;</button>
          </div>
        </div>
        <hr style="border:none;border-top:1px solid #2a2a3e;margin:4px 0">
        <div class="setting-row">
          <span class="setting-label" title="Nama hotspot WiFi saat mode setup">Nama Hotspot (SSID)</span>
          <input type="text" class="setting-input" id="setApSsid" placeholder="SmartSpray-Setup" maxlength="32" style="min-width:160px">
        </div>
        <div class="setting-row">
          <span class="setting-label" title="Password hotspot (min 8 karakter, kosongkan = tanpa password)">Password Hotspot</span>
          <div style="display:flex;gap:6px;align-items:center">
            <input type="password" class="setting-input" id="setApPassword" placeholder="Min 8 karakter / kosong=open" maxlength="64" style="min-width:140px">
            <button type="button" id="eyeApPwd" class="eye-btn">&#128065;</button>
          </div>
        </div>
        <div style="display:flex;gap:10px;flex-wrap:wrap">
          <button class="btn-save" id="btnSaveSettings">Simpan Pengaturan</button>
        </div>
        <hr style="border:none;border-top:1px solid #333;margin:4px 0">
        <div>
          <div style="font-size:0.82rem;color:var(--text-muted);margin-bottom:10px">Hubungkan ESP32 ke WiFi rumah. Setelah disimpan, ESP32 akan restart dan terhubung ke WiFi tersebut.</div>
          <div class="setting-row" style="margin-bottom:8px">
            <span class="setting-label">Nama WiFi Rumah (SSID)</span>
            <input type="text" class="setting-input" id="setHomeSsid" placeholder="Nama WiFi rumah" maxlength="32" style="min-width:160px">
          </div>
          <div class="setting-row" style="margin-bottom:12px">
            <span class="setting-label">Password WiFi Rumah</span>
            <div style="display:flex;gap:6px;align-items:center">
              <input type="password" class="setting-input" id="setHomePassword" placeholder="Password WiFi rumah" maxlength="64" style="min-width:140px">
              <button type="button" id="eyeHomePwd" class="eye-btn">&#128065;</button>
            </div>
          </div>
          <button class="btn-save" id="btnConnectHome" style="background:#4CAF50">&#128246; Simpan &amp; Hubungkan ke WiFi Rumah</button>
        </div>
      </div>
    </div>
  </div>

  <div class="card">
    <div class="collapsible-header" onclick="toggleCollapse('log')">
      <h2>📋 Log Aktivitas</h2>
      <span class="chevron" id="chevron-log">▼</span>
    </div>
    <div class="collapsible-body" id="body-log">
      <div class="log-list" id="logList">
        <div class="log-empty">Belum ada aktivitas</div>
      </div>
      <div class="log-footer">
        <button class="btn-danger" onclick="doClearLog()">🗑 Hapus Log</button>
      </div>
    </div>
  </div>

</div>

<div class="modal-overlay" id="modalOverlay" onclick="overlayClick(event)">
  <div class="modal">
    <div class="modal-title" id="modalTitle">Tambah Jadwal</div>
    <div class="modal-field">
      <label>Label (opsional, maks 32 karakter)</label>
      <input type="text" id="mLabel" placeholder="Contoh: Pagi Hari" maxlength="32">
    </div>
    <div class="modal-field">
      <label>Hari Aktif</label>
      <div class="days-grid" id="daysGrid">
        <div class="day-btn" data-day="0">Min</div>
        <div class="day-btn" data-day="1">Sen</div>
        <div class="day-btn" data-day="2">Sel</div>
        <div class="day-btn" data-day="3">Rab</div>
        <div class="day-btn" data-day="4">Kam</div>
        <div class="day-btn" data-day="5">Jum</div>
        <div class="day-btn" data-day="6">Sab</div>
      </div>
    </div>
    <div class="time-row">
      <div class="modal-field">
        <label>Jam Mulai</label>
        <input type="time" id="mStart" value="07:00">
      </div>
      <div class="modal-field">
        <label>Jam Selesai</label>
        <input type="time" id="mEnd" value="09:00">
      </div>
    </div>
    <div class="modal-field">
      <label>Interval Semprot</label>
      <select id="mInterval" style="width:100%;background:#0f0f1a;border:1px solid #333;border-radius:8px;padding:10px 12px;color:var(--text-primary);font-size:0.9rem;outline:none;cursor:pointer">
        <option value="5">5 menit</option>
        <option value="10">10 menit</option>
        <option value="15">15 menit</option>
        <option value="20">20 menit</option>
        <option value="30" selected>30 menit</option>
        <option value="45">45 menit</option>
        <option value="60">1 jam</option>
        <option value="90">1,5 jam (90 menit)</option>
        <option value="120">2 jam (120 menit)</option>
        <option value="180">3 jam</option>
        <option value="240">4 jam</option>
        <option value="360">6 jam</option>
        <option value="720">12 jam</option>
        <option value="1440">24 jam</option>
      </select>
    </div>
    <div class="modal-footer">
      <button class="btn-cancel" onclick="closeModal()">Batal</button>
      <button class="btn-primary" id="btnSaveSchedule" onclick="saveSchedule()">Simpan</button>
    </div>
  </div>
</div>

<div class="toast" id="toast"></div>

<script>
var schedules = [];
var editId = null;
var pollTimer = null;
var _clockBase = 0;
var _clockOffset = 0;
var token = '';
(function() {
try {
var _p = new URLSearchParams(window.location.search);
var _t = _p.get('t');
if (_t) {
token = _t;
try { localStorage.setItem('token', token); } catch(e) {}
try { sessionStorage.setItem('token', token); } catch(e) {}
history.replaceState(null, '', '/app');
} else {
token = (function(){ try { return localStorage.getItem('token') || ''; } catch(e) { return ''; } })()
|| (function(){ try { return sessionStorage.getItem('token') || ''; } catch(e) { return ''; } })();
}
} catch(e) { token = ''; }
if (!token) { window.location.href = '/login'; }
})();
window.addEventListener('DOMContentLoaded', function() {
syncTime();
fetchStatus();
fetchSchedules();
fetchDI();
fetchSettings();
fetchLog();
pollTimer = setInterval(fetchStatus, 5000);
setInterval(tickClock, 1000);
document.querySelectorAll('#daysGrid .day-btn').forEach(function(b) {
b.addEventListener('click', function() { b.classList.toggle('sel'); });
});
var btnDI = document.getElementById('btnSaveDI');
if (btnDI) btnDI.addEventListener('click', saveDI);
var btnSS = document.getElementById('btnSaveSettings');
if (btnSS) btnSS.addEventListener('click', saveSettings);
var btnWR = document.getElementById('btnWifiReset');
if (btnWR) btnWR.addEventListener('click', doWifiReset);
var btnCH = document.getElementById('btnConnectHome');
if (btnCH) btnCH.addEventListener('click', doConnectHome);
function makeEyeToggle(btnId, inputId) {
var btn = document.getElementById(btnId);
var inp = document.getElementById(inputId);
if (btn && inp) btn.addEventListener('click', function() {
if (inp.type === 'password') { inp.type = 'text'; btn.style.color = 'var(--color-accent)'; }
else { inp.type = 'password'; btn.style.color = ''; }
});
}
makeEyeToggle('eyeNewPwd', 'setNewPassword');
makeEyeToggle('eyeApPwd', 'setApPassword');
makeEyeToggle('eyeHomePwd', 'setHomePassword');
});
function tickClock() {
var now;
if (_clockBase > 0) {
now = new Date((_clockBase + Math.floor((Date.now() - _clockOffset) / 1000)) * 1000);
} else {
now = new Date();
}
var el = document.getElementById('hdrTime');
if (el) el.textContent = now.toLocaleTimeString('id-ID');
}
function syncTime() {
var unix = Math.floor(Date.now() / 1000);
var tz = -(new Date().getTimezoneOffset() / 60);
apiFetch('/api/sync-time', 'POST', { unix: unix, tzOffset: tz })
.then(function(d) {
if (d && d.unix) {
_clockBase = d.unix;
_clockOffset = Date.now();
}
})
.catch(function() {});
}
function apiFetch(url, method, body) {
var opts = {
method: method || 'GET',
headers: {
'Authorization': 'Bearer ' + token,
'Content-Type': 'application/json'
}
};
if (body !== undefined && body !== null) opts.body = JSON.stringify(body);
return fetch(url, opts).then(function(r) {
if (r.status === 401) {
localStorage.removeItem('token');
window.location.href = '/login';
return null;
}
return r.json().then(function(d) {
return { status: r.status, ok: r.ok, data: d };
});
}).then(function(res) {
if (!res) return null;
if (!res.ok) throw new Error((res.data && res.data.error) ? res.data.error : 'Error ' + res.status);
return res.data;
});
}
var _prevWifiConnected = null;
function fetchStatus() {
apiFetch('/api/status').then(function(d) {
if (!d) return;
var nowWifi = !!(d.wifi && d.wifi.connected);
if (_prevWifiConnected === false && nowWifi === true) {
syncTime();
}
_prevWifiConnected = nowWifi;
updateStatus(d);
}).catch(function() {});
}
function updateStatus(d) {
if (d.time && d.time.unix && d.time.unix > 1577836800) {
_clockBase = d.time.unix;
_clockOffset = Date.now();
} else if (d.time && (!d.time.unix || d.time.unix < 1577836800)) {
syncTime();
}
var wifiOn = d.wifi && d.wifi.connected;
var bw = document.getElementById('badgeWifi');
var wt = document.getElementById('wifiTxt');
if (bw) { bw.className = 'badge ' + (wifiOn ? 'badge-wifi-on' : 'badge-wifi-off'); }
if (wt) wt.textContent = wifiOn ? 'WiFi ' + (d.wifi.ip || 'On') : 'WiFi Off';
var ntpOn   = d.time && d.time.ntpSynced;
var timeSynced = d.time && d.time.synced;
var bn = document.getElementById('badgeNtp');
var nt = document.getElementById('ntpTxt');
if (bn) {
bn.className = 'badge ' + (ntpOn ? 'badge-ntp-on' : (timeSynced ? 'badge-ntp-on' : 'badge-ntp-off'));
}
if (nt) {
nt.textContent = ntpOn ? 'NTP Aktif' : (timeSynced ? 'Jam Tersinkron' : 'Jam Belum Set');
}
var pmNames = ['Active', 'Balanced', 'Max Save'];
var pmIdx = (d.power && d.power.mode !== undefined) ? d.power.mode : 1;
var pt = document.getElementById('powerTxt');
if (pt) pt.textContent = pmNames[pmIdx] || 'Balanced';
var mt = document.getElementById('masterToggle');
var ms = document.getElementById('masterSub');
if (mt) mt.checked = !!d.master;
if (ms) ms.textContent = d.master ? 'Semua jadwal aktif' : 'Sistem nonaktif';
var si = document.getElementById('sprayIndicator');
var bs = document.getElementById('btnSpray');
var isSpraying = d.spray && d.spray.isSpraying;
if (si) { si.className = 'spray-indicator' + (isSpraying ? ' active' : ''); }
if (bs) bs.disabled = !!isSpraying;
var bpct = (d.battery && d.battery.percent !== undefined) ? d.battery.percent : -1;
var bpctEl = document.getElementById('battPct');
var bvEl = document.getElementById('battVolt');
var bhEl = document.getElementById('battHours');
var bbEl = document.getElementById('battBar');
var bwEl = document.getElementById('battWarn');
if (bpctEl) bpctEl.textContent = bpct >= 0 ? bpct + '%' : 'N/A';
if (bvEl) bvEl.textContent = (d.battery && d.battery.voltage) ? d.battery.voltage.toFixed(2) + ' V' : '— V';
if (bhEl) bhEl.textContent = (d.battery && d.battery.estHours !== undefined) ? '~' + d.battery.estHours + ' jam tersisa' : '— jam tersisa';
if (bbEl) {
var bw2 = bpct >= 0 ? bpct : 0;
bbEl.style.width = bw2 + '%';
bbEl.style.background = bpct < 20 ? 'var(--color-danger)' : bpct < 40 ? 'var(--color-warning)' : 'var(--color-success)';
}
if (bwEl) { bwEl.className = 'warn-badge' + (bpct >= 0 && bpct < 20 ? ' show' : ''); }
var rpct = (d.refill && d.refill.percent !== undefined) ? d.refill.percent : -1;
var rpctEl = document.getElementById('refillPct');
var rcEl = document.getElementById('refillCount');
var rbEl = document.getElementById('refillBar');
var rwEl = document.getElementById('refillWarn');
if (rpctEl) rpctEl.textContent = rpct >= 0 ? rpct + '%' : '—%';
if (rcEl) rcEl.textContent = (d.refill && d.refill.remainingCount !== undefined) ? d.refill.remainingCount + ' semprot tersisa' : '— semprot tersisa';
if (rbEl) {
var rw2 = rpct >= 0 ? rpct : 0;
rbEl.style.width = rw2 + '%';
rbEl.style.background = rpct < 15 ? 'var(--color-danger)' : rpct < 30 ? 'var(--color-warning)' : 'var(--color-success)';
}
if (rwEl) { rwEl.className = 'warn-badge' + (rpct >= 0 && rpct < 15 ? ' show' : ''); }
var lsEl = document.getElementById('lastSprayTxt');
if (lsEl) {
var lts = d.spray && d.spray.lastSprayTs;
if (lts && lts > 0) {
var diff = Math.floor(Date.now() / 1000) - lts;
if (diff < 60) lsEl.textContent = diff + ' detik lalu';
else if (diff < 3600) lsEl.textContent = Math.floor(diff / 60) + ' menit lalu';
else if (diff < 86400) lsEl.textContent = Math.floor(diff / 3600) + ' jam lalu';
else lsEl.textContent = Math.floor(diff / 86400) + ' hari lalu';
} else {
lsEl.textContent = '—';
}
}
}
function doLogout() {
apiFetch('/api/logout', 'POST').catch(function() {}).finally(function() {
try { localStorage.removeItem('token'); } catch(e) {}
try { sessionStorage.removeItem('token'); } catch(e) {}
token = '';
window.location.href = '/login';
});
}
function setMaster(val) {
apiFetch('/api/master', 'POST', { master: val }).then(function(d) {
if (!d) return;
var ms = document.getElementById('masterSub');
if (ms) ms.textContent = val ? 'Semua jadwal aktif' : 'Sistem nonaktif';
showToast(val ? 'Master ON' : 'Master OFF', 'success');
}).catch(function(e) {
showToast(e.message || 'Gagal mengubah master', 'error');
var mt = document.getElementById('masterToggle');
if (mt) mt.checked = !val;
});
}
function doSpray() {
var bs = document.getElementById('btnSpray');
if (bs) bs.disabled = true;
apiFetch('/api/spray', 'POST').then(function(d) {
if (!d) return;
showToast('Menyemprot...', 'success');
var si = document.getElementById('sprayIndicator');
if (si) si.className = 'spray-indicator active';
setTimeout(fetchStatus, 1000);
}).catch(function(e) {
showToast(e.message || 'Gagal menyemprot', 'error');
if (bs) bs.disabled = false;
});
}
function doRefillReset() {
if (!confirm('Reset refill? Pilih kapasitas refill yang baru dipasang.\n\n[OK] = 225ml\n[Batal] = Batalkan')) return;
var cap = 225;
if (!confirm('Gunakan 225ml?\n[OK] = 225ml\n[Batal] = 160ml')) cap = 160;
apiFetch('/api/refill-reset', 'POST', { capacity_ml: cap }).then(function(d) {
if (!d) return;
showToast('Refill direset ke ' + cap + 'ml', 'success');
fetchStatus();
}).catch(function(e) {
showToast(e.message || 'Gagal reset refill', 'error');
});
}
var DAY_NAMES = ['Min','Sen','Sel','Rab','Kam','Jum','Sab'];
var STATUS_LABELS = { 0: 'Aktif', 1: 'Skip Hari Ini', 2: 'Nonaktif' };
var STATUS_VALUES = ['active', 'skip_once', 'disabled'];
function fetchSchedules() {
apiFetch('/api/schedules').then(function(d) {
if (!d) return;
schedules = Array.isArray(d) ? d : [];
renderSchedules();
}).catch(function() {});
}
function renderSchedules() {
var el = document.getElementById('schedList');
if (!el) return;
if (!schedules.length) {
el.innerHTML = '<div class="sched-empty">Belum ada jadwal</div>';
return;
}
el.innerHTML = '';
schedules.forEach(function(s) {
var days = [];
if (s.days) {
for (var i = 0; i < 7; i++) {
if (s.days[i]) days.push(DAY_NAMES[i]);
}
}
var daysStr = days.length === 7 ? 'Setiap hari' : (days.length === 0 ? 'Tidak ada hari' : days.join(', '));
var sh = pad2(s.startHour != null ? s.startHour : 0) + ':' + pad2(s.startMin != null ? s.startMin : 0);
var eh = pad2(s.endHour   != null ? s.endHour   : 23) + ':' + pad2(s.endMin  != null ? s.endMin   : 59);
var label = s.label || (daysStr + ' ' + sh + '–' + eh);
var statusIdx = typeof s.status === 'number' ? s.status : 0;
var intMin = s.intervalMin || 30;
var intStr = intMin >= 1440 ? '24 jam' : intMin >= 60 ? (intMin % 60 === 0 ? (intMin/60) + ' jam' : Math.floor(intMin/60) + 'j ' + (intMin%60) + 'm') : intMin + ' menit';
var item = document.createElement('div');
item.className = 'sched-item';
item.innerHTML =
'<div class="sched-info">' +
'<div class="sched-label">' + escHtml(label) + '</div>' +
'<div class="sched-meta">' + escHtml(daysStr) + ' &nbsp;|&nbsp; ' + sh + '–' + eh + ' &nbsp;|&nbsp; Setiap ' + intStr + '</div>' +
'</div>' +
'<div class="sched-actions">' +
'<select class="sched-status" onchange="setSchedStatus(\'' + s.id + '\',this.value)">' +
'<option value="0"' + (statusIdx===0?' selected':'') + '>Aktif</option>' +
'<option value="1"' + (statusIdx===1?' selected':'') + '>Skip Hari Ini</option>' +
'<option value="2"' + (statusIdx===2?' selected':'') + '>Nonaktif</option>' +
'</select>' +
'<button class="btn-icon" onclick="openModal(\'' + s.id + '\')">✏️</button>' +
'<button class="btn-icon del" onclick="deleteSchedule(\'' + s.id + '\')">🗑️</button>' +
'</div>';
el.appendChild(item);
});
}
function setSchedStatus(id, val) {
var statusMap = { '0': 'active', '1': 'skip_once', '2': 'disabled' };
apiFetch('/api/schedule-op', 'POST', { action: 'set_status', id: id, status: statusMap[val] || 'active' })
.then(function(d) {
if (!d) return;
showToast('Status jadwal diperbarui', 'success');
for (var i = 0; i < schedules.length; i++) {
if (schedules[i].id === id) { schedules[i].status = parseInt(val); break; }
}
}).catch(function(e) {
showToast(e.message || 'Gagal mengubah status', 'error');
fetchSchedules();
});
}
function deleteSchedule(id) {
if (!confirm('Hapus jadwal ini?')) return;
schedules = schedules.filter(function(s) { return s.id !== id; });
renderSchedules();
apiFetch('/api/schedule-op', 'POST', { action: 'delete', id: id }).then(function(d) {
if (!d) return;
showToast('Jadwal dihapus', 'success');
}).catch(function(e) {
fetchSchedules();
showToast(e.message || 'Gagal menghapus jadwal', 'error');
});
}
function openModal(id) {
editId = id || null;
var overlay = document.getElementById('modalOverlay');
var title = document.getElementById('modalTitle');
if (!overlay) return;
document.getElementById('mLabel').value = '';
document.getElementById('mStart').value = '07:00';
document.getElementById('mEnd').value = '09:00';
document.getElementById('mInterval').value = '30';
document.querySelectorAll('#daysGrid .day-btn').forEach(function(b) {
b.classList.remove('sel');
});
if (editId) {
var s = null;
for (var i = 0; i < schedules.length; i++) {
if (schedules[i].id === editId) { s = schedules[i]; break; }
}
if (s) {
title.textContent = 'Edit Jadwal';
document.getElementById('mLabel').value = s.label || '';
var sH = (s.startHour !== undefined && s.startHour !== null) ? s.startHour : 0;
var sM = (s.startMin  !== undefined && s.startMin  !== null) ? s.startMin  : 0;
var eH = (s.endHour   !== undefined && s.endHour   !== null) ? s.endHour   : 23;
var eM = (s.endMin    !== undefined && s.endMin    !== null) ? s.endMin    : 59;
document.getElementById('mStart').value = pad2(sH) + ':' + pad2(sM);
document.getElementById('mEnd').value   = pad2(eH) + ':' + pad2(eM);
var intSel = document.getElementById('mInterval');
var intVal = String(s.intervalMin || 30);
var optFound = false;
for (var oi = 0; oi < intSel.options.length; oi++) {
if (intSel.options[oi].value === intVal) { optFound = true; break; }
}
if (!optFound) {
var tmpOpt = document.createElement('option');
tmpOpt.value = intVal;
var iv = parseInt(intVal);
tmpOpt.textContent = iv >= 1440 ? '24 jam' : iv >= 60 ? (iv % 60 === 0 ? (iv/60)+' jam' : Math.floor(iv/60)+'j '+(iv%60)+'m') : iv+' menit';
intSel.appendChild(tmpOpt);
}
intSel.value = intVal;
if (s.days) {
document.querySelectorAll('#daysGrid .day-btn').forEach(function(b) {
var day = parseInt(b.getAttribute('data-day'));
if (s.days[day]) b.classList.add('sel');
});
}
}
} else {
title.textContent = 'Tambah Jadwal';
document.querySelectorAll('#daysGrid .day-btn').forEach(function(b) {
b.classList.add('sel');
});
}
overlay.className = 'modal-overlay active';
}
function closeModal() {
var overlay = document.getElementById('modalOverlay');
if (overlay) overlay.className = 'modal-overlay';
editId = null;
}
function overlayClick(e) {
if (e.target === document.getElementById('modalOverlay')) closeModal();
}
function saveSchedule() {
var label = document.getElementById('mLabel').value.trim();
var startVal = document.getElementById('mStart').value;
var endVal = document.getElementById('mEnd').value;
var intervalVal = parseInt(document.getElementById('mInterval').value);
if (!startVal || !endVal) { showToast('Jam mulai dan selesai wajib diisi', 'error'); return; }
if (isNaN(intervalVal) || intervalVal < 1 || intervalVal > 1440) {
showToast('Interval harus antara 1–1440 menit', 'error'); return;
}
var startParts = startVal.split(':');
var endParts = endVal.split(':');
var days = [0,0,0,0,0,0,0];
document.querySelectorAll('#daysGrid .day-btn').forEach(function(b) {
var day = parseInt(b.getAttribute('data-day'));
if (b.classList.contains('sel')) days[day] = 1;
});
var payload = {
label: label,
days: days,
startHour: parseInt(startParts[0]),
startMin: parseInt(startParts[1]),
endHour: parseInt(endParts[0]),
endMin: parseInt(endParts[1]),
intervalMin: intervalVal
};
var method = 'POST';
var url = '/api/schedule-op';
var actionPayload = editId
? Object.assign({}, payload, { action: 'edit', id: editId })
: Object.assign({}, payload, { action: 'add' });
var saveBtn = document.getElementById('btnSaveSchedule');
if (saveBtn) { saveBtn.disabled = true; saveBtn.textContent = 'Menyimpan...'; }
apiFetch(url, method, actionPayload).then(function(d) {
if (!d) return;
closeModal();
if (editId) {
for (var i = 0; i < schedules.length; i++) {
if (schedules[i].id === editId) {
schedules[i] = Object.assign({}, schedules[i], payload, { id: editId, status: schedules[i].status });
break;
}
}
showToast('Jadwal diperbarui', 'success');
} else {
var newId = (d && d.id) ? d.id : ('tmp-' + Date.now());
schedules.push(Object.assign({}, payload, { id: newId, status: 0 }));
showToast('Jadwal ditambahkan', 'success');
}
renderSchedules();
}).catch(function(e) {
showToast(e.message || 'Gagal menyimpan jadwal', 'error');
}).finally(function() {
if (saveBtn) { saveBtn.disabled = false; saveBtn.textContent = 'Simpan'; }
});
}
function fetchDI() {
apiFetch('/api/default-interval').then(function(d) {
if (!d) return;
var tog = document.getElementById('diToggle');
var inp = document.getElementById('diInterval');
if (tog) tog.checked = !!d.enabled;
if (inp) {
var intVal = String(d.intervalMin || 30);
var optFound = false;
for (var oi = 0; oi < inp.options.length; oi++) {
if (inp.options[oi].value === intVal) { optFound = true; break; }
}
if (!optFound) {
var tmpOpt = document.createElement('option');
tmpOpt.value = intVal;
var iv = parseInt(intVal);
tmpOpt.textContent = iv >= 1440 ? '24 jam' : iv >= 60 ? (iv % 60 === 0 ? (iv/60)+' jam' : Math.floor(iv/60)+'j '+(iv%60)+'m') : iv+' menit';
inp.appendChild(tmpOpt);
}
inp.value = intVal;
}
}).catch(function() {});
}
function saveDI() {
var tog = document.getElementById('diToggle');
var inp = document.getElementById('diInterval');
var enabled = tog ? tog.checked : false;
var interval = inp ? parseInt(inp.value) : 30;
if (isNaN(interval) || interval < 1 || interval > 1440) {
showToast('Interval harus antara 1–1440 menit', 'error'); return;
}
apiFetch('/api/default-interval', 'POST', { enabled: enabled, intervalMin: interval })
.then(function(d) {
if (!d) return;
showToast('Interval default disimpan', 'success');
}).catch(function(e) {
showToast(e.message || 'Gagal menyimpan interval', 'error');
});
}
function fetchSettings() {
apiFetch('/api/settings').then(function(d) {
if (!d) return;
var pm = document.getElementById('setPowerMode');
var sm = document.getElementById('setSprayMs');
var sr = document.getElementById('setSprayRepeat');
var tz = document.getElementById('setTz');
var wt = document.getElementById('setWifiTimeout');
var as = document.getElementById('setApSsid');
if (pm && d.powerMode !== undefined) pm.value = d.powerMode;
if (sm && d.sprayMs !== undefined) {
var smVal = String(d.sprayMs);
var found = false;
for (var oi = 0; oi < sm.options.length; oi++) {
if (sm.options[oi].value === smVal) { found = true; break; }
}
if (!found) {
var opt = document.createElement('option');
opt.value = smVal; opt.textContent = d.sprayMs + 'ms';
sm.appendChild(opt);
}
sm.value = smVal;
}
if (sr && d.sprayRepeat !== undefined) sr.value = String(d.sprayRepeat);
if (tz && d.tzOffset !== undefined) tz.value = d.tzOffset;
if (wt && d.wifiTimeoutMin !== undefined) wt.value = d.wifiTimeoutMin;
if (as && d.apSsid) as.value = d.apSsid;
}).catch(function() {});
}
function toggleSettingPwd() {
var p = document.getElementById('setNewPassword');
var b = document.getElementById('eyeBtnSetting');
if (!p) return;
if (p.type === 'password') { p.type = 'text'; b.textContent = 'SEMBUNYIKAN'; }
else { p.type = 'password'; b.textContent = 'LIHAT'; }
}
function saveSettings() {
var pm = document.getElementById('setPowerMode');
var sm = document.getElementById('setSprayMs');
var tz = document.getElementById('setTz');
var wt = document.getElementById('setWifiTimeout');
var np = document.getElementById('setNewPassword');
var nu = document.getElementById('setNewUsername');
var sprayMs = parseInt(sm ? sm.value : 500);
if (isNaN(sprayMs) || sprayMs < 50 || sprayMs > 5000) {
showToast('Durasi semprot tidak valid (50–5000ms)', 'error'); return;
}
var tzVal = parseInt(tz ? tz.value : 7);
if (isNaN(tzVal) || tzVal < -12 || tzVal > 14) {
showToast('Timezone harus -12 hingga +14', 'error'); return;
}
var wtVal = parseInt(wt ? wt.value : 5);
if (isNaN(wtVal) || wtVal < 1 || wtVal > 60) {
showToast('WiFi Auto-Off harus 1–60 menit', 'error'); return;
}
var payload = {
powerMode: pm ? parseInt(pm.value) : 1,
sprayMs: sprayMs,
sprayRepeat: (function(){ var sr=document.getElementById('setSprayRepeat'); return sr?parseInt(sr.value):1; })(),
tzOffset: tzVal,
wifiTimeoutMin: wtVal
};
var newPwd = np ? np.value.trim() : '';
if (newPwd.length > 0) {
if (newPwd.length < 8) { showToast('Password minimal 8 karakter', 'error'); return; }
payload.password = newPwd;
}
var newUser = nu ? nu.value.trim() : '';
if (newUser.length > 0) {
if (newUser.length < 3) { showToast('Username minimal 3 karakter', 'error'); return; }
payload.username = newUser;
}
var apSsid = document.getElementById('setApSsid');
var apPass = document.getElementById('setApPassword');
var newApSsid = apSsid ? apSsid.value.trim() : '';
var newApPass = apPass ? apPass.value : '';
if (newApSsid.length > 0) payload.apSsid = newApSsid;
if (newApPass.length > 0) payload.apPassword = newApPass;
apiFetch('/api/settings', 'POST', payload).then(function(d) {
if (!d) return;
if (np) np.value = '';
if (nu) nu.value = '';
showToast('Pengaturan disimpan', 'success');
fetchStatus();
}).catch(function(e) {
showToast(e.message || 'Gagal menyimpan pengaturan', 'error');
});
}
function doConnectHome() {
var ssid = document.getElementById('setHomeSsid').value.trim();
var pass = document.getElementById('setHomePassword').value;
if (!ssid) { showToast('Nama WiFi rumah wajib diisi', 'error'); return; }
if (!confirm('Hubungkan ke WiFi "' + ssid + '"?\n\nESP32 akan restart dan mencoba terhubung. Setelah berhasil, akses web via http://smartspray.local')) return;
if (pollTimer) { clearInterval(pollTimer); pollTimer = null; }
var instruksi = '<div style="background:#0f0f1a;color:#e0e0e0;font-family:sans-serif;min-height:100vh;display:flex;align-items:center;justify-content:center;padding:20px"><div style="background:#1a1a2e;border-radius:12px;padding:32px;max-width:420px;text-align:center"><div style="font-size:2.5rem;margin-bottom:16px">&#128246;</div><h2 style="margin-bottom:12px;color:#4CAF50">Menghubungkan ke WiFi</h2><p style="color:#888;margin-bottom:24px;line-height:1.6">ESP32 sedang restart dan mencoba terhubung ke <b style="color:#e0e0e0">' + ssid + '</b></p><div style="background:#0f0f1a;border-radius:8px;padding:20px;text-align:left;font-size:0.92rem;line-height:2.2"><span style="color:#4CAF50;font-weight:600">1.</span> Tunggu 15-30 detik<br><span style="color:#4CAF50;font-weight:600">2.</span> Hubungkan HP/laptop ke WiFi <b style="color:#e0e0e0">' + ssid + '</b><br><span style="color:#4CAF50;font-weight:600">3.</span> Buka browser, akses <a href="http://smartspray.local" style="color:#6C63FF">http://smartspray.local</a></div></div></div>';
fetch('/api/wifi-connect', {
method: 'POST',
headers: { 'Authorization': 'Bearer ' + token, 'Content-Type': 'application/json' },
body: JSON.stringify({ ssid: ssid, password: pass })
}).then(function(r) {
if (r.status === 401) {
if (pollTimer === null) pollTimer = setInterval(fetchStatus, 5000);
alert('Sesi login sudah habis. Silakan login ulang terlebih dahulu.');
return;
}
document.body.innerHTML = instruksi;
}).catch(function() {
document.body.innerHTML = instruksi;
});
}
function doWifiReset() {
if (!confirm('Ganti WiFi?\n\nSetelah klik OK:\n1. Perangkat akan restart\n2. Hubungkan HP/laptop ke hotspot "SmartSpray-Setup"\n3. Buka browser dan ikuti instruksi setup')) return;
if (pollTimer) { clearInterval(pollTimer); pollTimer = null; }
fetch('/api/wifi-reset', {
method: 'POST',
headers: { 'Authorization': 'Bearer ' + token, 'Content-Type': 'application/json' }
}).then(function(r) {
if (r.status === 401) {
pollTimer = setInterval(fetchStatus, 5000);
alert('Sesi login sudah habis. Silakan login ulang terlebih dahulu, lalu coba lagi.');
return;
}
showWifiResetPage();
}).catch(function() {
showWifiResetPage();
});
}
function showWifiResetPage() {
document.body.innerHTML = '<div style="background:#0f0f1a;color:#e0e0e0;font-family:sans-serif;min-height:100vh;display:flex;align-items:center;justify-content:center;padding:20px"><div style="background:#1a1a2e;border-radius:12px;padding:32px;max-width:420px;text-align:center"><div style="font-size:2.5rem;margin-bottom:16px">&#128246;</div><h2 style="margin-bottom:12px;color:#6C63FF">Perangkat Restart</h2><p style="color:#888;margin-bottom:24px;line-height:1.6">ESP32 sedang restart ke mode setup WiFi. Ikuti langkah berikut:</p><div style="background:#0f0f1a;border-radius:8px;padding:20px;text-align:left;font-size:0.92rem;line-height:2"><span style="color:#6C63FF;font-weight:600">1.</span> Tunggu 10-15 detik<br><span style="color:#6C63FF;font-weight:600">2.</span> Buka pengaturan WiFi di HP/laptop<br><span style="color:#6C63FF;font-weight:600">3.</span> Hubungkan ke hotspot <b style="color:#e0e0e0">SmartSpray-Setup</b><br><span style="color:#6C63FF;font-weight:600">4.</span> Buka browser, akses <b style="color:#e0e0e0">192.168.4.1</b><br><span style="color:#6C63FF;font-weight:600">5.</span> Masukkan nama dan password WiFi rumah</div></div></div>';
}
function fetchLog() {
apiFetch('/api/activity-log').then(function(d) {
if (!d) return;
renderLog(d.entries || []);
}).catch(function() {});
}
function renderLog(entries) {
var el = document.getElementById('logList');
if (!el) return;
if (!entries.length) {
el.innerHTML = '<div class="log-empty">Belum ada aktivitas</div>';
return;
}
el.innerHTML = '';
var show = entries.slice(0, 20);
show.forEach(function(e) {
var dt = e.ts ? new Date(e.ts * 1000) : null;
var timeStr = dt ? dt.toLocaleString('id-ID', { hour: '2-digit', minute: '2-digit', day: '2-digit', month: '2-digit' }) : '—';
var src = e.src || 'unknown';
var srcLabel = src === 'manual' ? 'Manual' :
src === 'default_interval' ? 'Interval Default' :
src.startsWith('schedule:') ? 'Jadwal: ' + src.substring(9) : src;
var item = document.createElement('div');
item.className = 'log-item';
item.innerHTML =
'<span class="log-source">' + escHtml(srcLabel) + '</span>' +
'<span class="log-time">' + timeStr + '</span>';
el.appendChild(item);
});
}
function doClearLog() {
if (!confirm('Hapus semua log aktivitas? Tindakan ini tidak dapat dibatalkan.')) return;
apiFetch('/api/activity-log', 'DELETE').then(function(d) {
if (!d) return;
showToast('Log aktivitas dihapus', 'success');
fetchLog();
}).catch(function(e) {
showToast(e.message || 'Gagal menghapus log', 'error');
});
}
function toggleCollapse(id) {
var body = document.getElementById('body-' + id);
var chev = document.getElementById('chevron-' + id);
if (!body) return;
var isOpen = body.classList.contains('open');
body.className = 'collapsible-body' + (isOpen ? '' : ' open');
if (chev) chev.className = 'chevron' + (isOpen ? '' : ' open');
if (!isOpen && id === 'log') fetchLog();
}
var _toastTimer = null;
function showToast(msg, type) {
var el = document.getElementById('toast');
if (!el) return;
el.textContent = msg;
el.className = 'toast show' + (type ? ' ' + type : '');
if (_toastTimer) clearTimeout(_toastTimer);
_toastTimer = setTimeout(function() {
el.className = 'toast';
}, 3000);
}
function pad2(n) { return n < 10 ? '0' + n : '' + n; }
function escHtml(s) {
return String(s)
.replace(/&/g,'&amp;')
.replace(/</g,'&lt;')
.replace(/>/g,'&gt;')
.replace(/"/g,'&quot;');
}
</script>
</body>
</html>
)rawliteral";
static const size_t APP_HTML_LEN = sizeof(APP_HTML) - 1;
