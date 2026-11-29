#pragma once

#include <Arduino.h>

namespace vista {

static const char kWebUiHtml[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>VISTA-20P &amp; ADT ECP Bridge — adthack</title>
<style>
:root {
  --bg: #0d1117;
  --panel: #161b22;
  --border: #30363d;
  --text: #e6edf3;
  --muted: #8b949e;
  --accent: #2f81f7;
  --green: #2ea043;
  --red: #f85149;
  --amber: #d29922;
  --lcd-bg: #122618;
  --lcd-fg: #7ee787;
}
* { box-sizing: border-box; }
body {
  margin: 0;
  font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, monospace;
  background: var(--bg);
  color: var(--text);
  line-height: 1.45;
}
header {
  background: var(--panel);
  border-bottom: 1px solid var(--border);
  padding: 14px 20px;
  display: flex;
  flex-wrap: wrap;
  justify-content: space-between;
  align-items: center;
  gap: 12px;
}
.brand h1 { margin: 0; font-size: 1.15rem; }
.brand small { color: var(--muted); }
.mac-banner {
  background: #1f2937;
  border: 1px solid var(--accent);
  border-radius: 8px;
  padding: 8px 14px;
  font-size: 0.9rem;
  display: flex;
  align-items: center;
  gap: 10px;
}
.mac-val { font-weight: 700; color: #79c0ff; font-size: 1.02rem; letter-spacing: 0.5px; }
nav {
  display: flex;
  flex-wrap: wrap;
  gap: 6px;
  padding: 10px 20px;
  background: #11161d;
  border-bottom: 1px solid var(--border);
}
nav button {
  background: var(--panel);
  color: var(--text);
  border: 1px solid var(--border);
  padding: 8px 14px;
  border-radius: 6px;
  cursor: pointer;
  font-weight: 600;
}
nav button.active { background: var(--accent); border-color: var(--accent); color: #fff; }
main { max-width: 1240px; margin: 0 auto; padding: 18px; }
.tab { display: none; }
.tab.active { display: block; }
.grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(340px, 1fr)); gap: 16px; }
.card {
  background: var(--panel);
  border: 1px solid var(--border);
  border-radius: 10px;
  padding: 16px;
  margin-bottom: 16px;
}
.card h2 { margin: 0 0 12px 0; font-size: 1.02rem; border-bottom: 1px solid var(--border); padding-bottom: 8px; }
.lcd {
  background: var(--lcd-bg);
  color: var(--lcd-fg);
  border: 2px solid #24492e;
  border-radius: 6px;
  padding: 12px 16px;
  font-family: "Courier New", Courier, monospace;
  font-size: 1.35rem;
  font-weight: 700;
  letter-spacing: 2px;
  white-space: pre;
  margin-bottom: 12px;
  text-shadow: 0 0 6px rgba(126,231,135,0.4);
}
.pills { display: flex; flex-wrap: wrap; gap: 6px; margin-bottom: 12px; }
.pill {
  font-size: 0.78rem;
  padding: 3px 9px;
  border-radius: 999px;
  background: #21262d;
  border: 1px solid var(--border);
}
.pill.ok { background: rgba(46,160,67,0.2); border-color: var(--green); color: #7ee787; }
.pill.warn { background: rgba(210,153,34,0.2); border-color: var(--amber); color: #e3b341; }
.pill.bad { background: rgba(248,81,73,0.22); border-color: var(--red); color: #ffa198; }
.pill.blue { background: rgba(47,129,247,0.22); border-color: var(--accent); color: #79c0ff; }
.keypad {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 8px;
  max-width: 280px;
}
.btn, .keypad button {
  background: #21262d;
  color: var(--text);
  border: 1px solid var(--border);
  border-radius: 6px;
  padding: 9px 12px;
  cursor: pointer;
  font-weight: 600;
  font-size: 0.9rem;
}
.keypad button { padding: 12px; font-size: 1.05rem; }
.btn:hover, .keypad button:hover { border-color: #8b949e; }
.btn.primary { background: var(--accent); border-color: var(--accent); color: #fff; }
.btn.danger { background: #b62324; border-color: var(--red); color: #fff; }
.btn.warn { background: #9e6a03; border-color: var(--amber); color: #fff; }
.btn.success { background: var(--green); border-color: var(--green); color: #fff; }
.row { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin-bottom: 10px; }
input, select {
  background: #0d1117;
  color: var(--text);
  border: 1px solid var(--border);
  border-radius: 6px;
  padding: 8px 10px;
  font-size: 0.9rem;
}
label { display: block; font-size: 0.82rem; color: var(--muted); margin: 8px 0 4px; }
table { width: 100%; border-collapse: collapse; font-size: 0.84rem; }
th, td { text-align: left; padding: 7px 8px; border-bottom: 1px solid var(--border); }
th { color: var(--muted); font-weight: 600; }
.log-box { max-height: 440px; overflow-y: auto; border: 1px solid var(--border); border-radius: 6px; }
.mono { font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 0.8rem; }
.toast {
  position: fixed; bottom: 16px; right: 16px;
  background: #1f6feb; color: #fff; padding: 10px 16px;
  border-radius: 8px; display: none; z-index: 99;
}
</style>
</head>
<body>
<header>
  <div class="brand">
    <h1>VISTA-20P &amp; ADT Panel ECP Bridge <small>(adthack.local:8080)</small></h1>
    <small id="hdr-sub">ESP32-C6 Hardware Controller &bull; 4800 8-E-2 ECP Bus</small>
  </div>
  <div class="mac-banner">
    <span>Wi-Fi MAC:</span>
    <span class="mac-val" id="top-mac">Loading...</span>
    <button class="btn" onclick="copyMac()">Copy MAC</button>
  </div>
</header>

<nav>
  <button class="active" onclick="openTab('dash', this)">Dashboard &amp; Keypad</button>
  <button onclick="openTab('history', this)">Signal History (&lt;1MB)</button>
  <button onclick="openTab('dump', this)">Function Dump</button>
  <button onclick="openTab('wifi', this)">Wi-Fi &amp; Network Setup</button>
  <button onclick="openTab('mqtt', this)">MQTT &amp; HA API</button>
</nav>

<main>
  <!-- TAB 1: DASHBOARD -->
  <section id="tab-dash" class="tab active">
    <div class="grid">
      <div class="card">
        <h2>Live Alpha Keypad &amp; Bus Status</h2>
        <div class="lcd" id="lcd-screen">WAITING FOR ECP &#10;BUS SYNC...     </div>
        <div class="pills" id="status-pills"></div>
        <div class="row">
          <input id="pin-input" type="password" maxlength="6" placeholder="4-digit Code (e.g. 1234)" style="width:180px">
          <button class="btn danger" onclick="panelAction('arm_away')">Arm Away</button>
          <button class="btn warn" onclick="panelAction('arm_stay')">Arm Stay</button>
          <button class="btn primary" onclick="panelAction('arm_night')">Arm Night</button>
          <button class="btn success" onclick="panelAction('disarm')">Disarm</button>
        </div>
        <hr style="border-color:var(--border);margin:14px 0">
        <h2>Panel Power-Cycle &amp; Installer Recovery</h2>
        <p style="font-size:0.83rem;color:var(--muted);margin-top:0">
          Pulses the power-cycle relay (GPIO <span id="lbl-reb-pin">6</span>) to cold-boot the VISTA-20P / ADT panel for Honeywell's 50-second power-up <code>*</code>+<code>#</code> installer entry window.
        </p>
        <div class="row">
          <button class="btn danger" onclick="rebootPanel(false)">Reboot Panel</button>
          <button class="btn warn" onclick="rebootPanel(true)">Reboot + Auto *+# Installer Entry</button>
          <button class="btn" onclick="sendKeys('!')">Send *+# Chord Now</button>
        </div>
      </div>

      <div class="card">
        <h2>Virtual 6160 Keypad (Addr <span id="lbl-kp-addr">17</span>)</h2>
        <div style="display:flex;gap:18px;flex-wrap:wrap;align-items:flex-start">
          <div class="keypad">
            <button onclick="sendKeys('1')">1<br><small>OFF</small></button>
            <button onclick="sendKeys('2')">2<br><small>AWAY</small></button>
            <button onclick="sendKeys('3')">3<br><small>STAY</small></button>
            <button onclick="sendKeys('4')">4<br><small>MAX</small></button>
            <button onclick="sendKeys('5')">5<br><small>TEST</small></button>
            <button onclick="sendKeys('6')">6<br><small>BYPASS</small></button>
            <button onclick="sendKeys('7')">7<br><small>INSTANT</small></button>
            <button onclick="sendKeys('8')">8<br><small>CODE</small></button>
            <button onclick="sendKeys('9')">9<br><small>CHIME</small></button>
            <button onclick="sendKeys('*')">*</button>
            <button onclick="sendKeys('0')">0</button>
            <button onclick="sendKeys('#')">#</button>
          </div>
          <div style="flex:1;min-width:190px">
            <label>Custom Key Sequence</label>
            <div class="row">
              <input id="raw-keys" placeholder="e.g. 4112800 or #20" style="width:100%">
              <button class="btn primary" onclick="sendCustomKeys()">Send Sequence</button>
            </div>
            <small style="color:var(--muted)">Use <code>!</code> for simultaneous <code>*</code>+<code>#</code> chord.</small>
            <div style="margin-top:12px;font-size:0.82rem;color:var(--muted)" id="bus-counters"></div>
          </div>
        </div>
      </div>
    </div>

    <div class="card">
      <h2>Live Zone States (Wired &amp; Expansion/RF)</h2>
      <table>
        <thead><tr><th>Zone</th><th>State</th><th>Flags</th><th>Fault Count</th><th>Last Update</th></tr></thead>
        <tbody id="zones-tbody"></tbody>
      </table>
    </div>
  </section>

  <!-- TAB 2: SIGNAL HISTORY -->
  <section id="tab-history" class="tab">
    <div class="card">
      <h2>ECP Signal History Ring Buffer (&lt;1MB SRAM Cap)</h2>
      <div class="row" style="justify-content:space-between">
        <div class="row">
          <input id="hist-search" placeholder="Search hex, LCD text, tag..." oninput="renderHistory()">
          <select id="hist-src" onchange="renderHistory()">
            <option value="">All Sources</option>
            <option value="RX">RX (Panel)</option>
            <option value="TX">TX (Bridge)</option>
            <option value="MON">MON (Keypad)</option>
            <option value="SYS">SYS (Events)</option>
            <option value="ERR">ERR (Faults)</option>
          </select>
          <button class="btn" onclick="loadHistory()">Refresh</button>
          <button class="btn" onclick="clearHistory()">Clear</button>
        </div>
        <div class="row">
          <span id="hist-stats" style="font-size:0.82rem;color:var(--muted)"></span>
          <a class="btn primary" href="/api/history?format=json&amp;download=1" style="text-decoration:none">Download .JSON</a>
          <a class="btn" href="/api/history?format=txt&amp;download=1" style="text-decoration:none">Download .TXT</a>
        </div>
      </div>
      <div class="log-box">
        <table>
          <thead><tr><th>#</th><th>Time (ms)</th><th>Src</th><th>Tag</th><th>Decoded Summary</th><th>Raw Hex</th></tr></thead>
          <tbody id="hist-tbody" class="mono"></tbody>
        </table>
      </div>
    </div>
  </section>

  <!-- TAB 3: FUNCTION DUMP -->
  <section id="tab-dump" class="tab">
    <div class="card">
      <div class="row" style="justify-content:space-between">
        <h2 style="border:none;margin:0;padding:0">System Capability &amp; Function Dump</h2>
        <div class="row">
          <button class="btn" onclick="loadFunctionDump()">Refresh Dump</button>
          <a class="btn primary" href="/api/function-dump?format=json&amp;download=1" style="text-decoration:none">Download JSON Dump</a>
          <a class="btn success" href="/api/function-dump?format=html&amp;download=1" style="text-decoration:none">Download HTML Report</a>
          <a class="btn" href="/api/function-dump?format=html" target="_blank" style="text-decoration:none">View Printable HTML</a>
        </div>
      </div>
      <p style="font-size:0.85rem;color:var(--muted)">
        Interactive execution &amp; full telemetry dump for VISTA-20P (<code>SAVS20P5 / WA3000-9.12</code>) and connected ADT Command 7" takeover hardware.
      </p>

      <div class="grid">
        <div class="card">
          <h2>1. Dialer Lockout &amp; Call-Out Disablement</h2>
          <p style="font-size:0.82rem;color:var(--muted)">Run while in Installer Programming mode (<code>[Installer]+800</code> or power-up <code>*+#</code>):</p>
          <div class="row">
            <button class="btn warn" onclick="sendKeys('*41*')">Clear Primary Phone (*41*)</button>
            <button class="btn warn" onclick="sendKeys('*42*')">Clear Secondary Phone (*42*)</button>
            <button class="btn warn" onclick="sendKeys('*290')">Disable IP/GSM/LRR (*29 0)</button>
            <button class="btn danger" onclick="panelAction('disable_dialer')">Run Full Call-Out Disable Macro</button>
          </div>
        </div>

        <div class="card">
          <h2>2. Passcode Readback &amp; Management</h2>
          <p style="font-size:0.82rem;color:var(--muted)">
            Captured <code>#20</code> Installer Code: <strong id="dump-inst-code" style="color:#7ee787">Not captured yet</strong>
          </p>
          <div class="row">
            <button class="btn primary" onclick="panelAction('read_installer_code')">Read Installer Code (#20)</button>
            <button class="btn" onclick="panelAction('enable_kp17')">Enable Addr 17 (*190 1 0)</button>
            <button class="btn success" onclick="panelAction('exit_programming')">Safe Exit (*99)</button>
          </div>
          <div class="row" style="margin-top:8px">
            <input id="new-inst-code" maxlength="4" placeholder="New *20 PIN (4 digits)" style="width:170px">
            <button class="btn warn" onclick="setInstallerPin()">Set Installer Code (*20)</button>
          </div>
          <div class="row">
            <input id="master-pin" maxlength="4" placeholder="Master PIN" style="width:105px">
            <input id="slot-num" maxlength="2" placeholder="Slot (03)" style="width:85px">
            <input id="user-pin" maxlength="4" placeholder="User PIN" style="width:105px">
            <button class="btn" onclick="setUserPin()">Set User Code</button>
          </div>
        </div>
      </div>

      <div class="card">
        <h2>3. Live Capability Matrix &amp; Peripheral Metadata JSON</h2>
        <pre id="dump-json" class="mono" style="background:#0d1117;padding:12px;border-radius:6px;overflow-x:auto;max-height:420px">Loading...</pre>
      </div>
    </div>
  </section>

  <!-- TAB 4: WIFI SETUP -->
  <section id="tab-wifi" class="tab">
    <div class="card" style="border-color:var(--accent)">
      <h2>Device Hardware Identity (Record Before Router Setup)</h2>
      <div class="grid">
        <div>
          <label>ESP32-C6 Wi-Fi Station MAC Address (Router Client Table)</label>
          <div class="mac-val" id="setup-sta-mac" style="font-size:1.3rem">--:--:--:--:--:--</div>
        </div>
        <div>
          <label>DHCP Hostname &amp; mDNS</label>
          <div><strong id="setup-hostname">adthack</strong> &bull; <code>http://adthack.local:8080</code></div>
          <small style="color:var(--muted)">SoftAP MAC: <span id="setup-ap-mac"></span> | Current IP: <span id="setup-ip"></span></small>
        </div>
      </div>
    </div>

    <div class="grid">
      <div class="card">
        <h2>Connect to Home Wi-Fi (NVS Persistent)</h2>
        <div class="row">
          <button class="btn primary" onclick="scanWifi()">Scan Nearby Networks</button>
          <span id="scan-status" style="font-size:0.82rem;color:var(--muted)"></span>
        </div>
        <select id="wifi-list" style="width:100%;margin-bottom:8px" onchange="document.getElementById('wifi-ssid').value=this.value">
          <option value="">-- Select scanned network or type below --</option>
        </select>
        <label>Wi-Fi SSID</label>
        <input id="wifi-ssid" style="width:100%" placeholder="Home 2.4GHz Wi-Fi SSID">
        <label>Wi-Fi Password</label>
        <input id="wifi-pass" type="password" style="width:100%" placeholder="Wi-Fi Password">
        <label>Router DHCP Hostname</label>
        <input id="wifi-host" style="width:100%" value="adthack">
        <div class="row" style="margin-top:12px">
          <button class="btn success" onclick="saveWifi()">Save &amp; Connect Wi-Fi</button>
        </div>
      </div>

      <div class="card">
        <h2>ECP Hardware &amp; Relay Settings</h2>
        <label>Virtual Keypad Address (16-23, default 17)</label>
        <input id="cfg-kp-addr" type="number" min="16" max="23" value="17">
        <label>Reboot Relay Pulse Duration (ms)</label>
        <input id="cfg-reb-ms" type="number" min="500" max="30000" value="5000">
        <div class="row" style="margin-top:10px">
          <label><input type="checkbox" id="cfg-inv-rx"> Invert RX (GPIO4)</label>
          <label><input type="checkbox" id="cfg-inv-tx" checked> Invert TX (GPIO5 2N3904)</label>
          <label><input type="checkbox" id="cfg-inv-mon"> Invert MON (GPIO10)</label>
        </div>
        <button class="btn primary" onclick="saveHardwareCfg()">Save Hardware Config</button>
      </div>
    </div>
  </section>

  <!-- TAB 5: MQTT & HA API -->
  <section id="tab-mqtt" class="tab">
    <div class="grid">
      <div class="card">
        <h2>MQTT Broker Configuration</h2>
        <label><input type="checkbox" id="mqtt-en"> Enable MQTT Telemetry &amp; Command Bus</label>
        <label>Broker Host / IP</label>
        <input id="mqtt-host" style="width:100%" placeholder="192.168.1.10">
        <label>Broker Port</label>
        <input id="mqtt-port" type="number" value="1883" style="width:100%">
        <label>Username (optional)</label>
        <input id="mqtt-user" style="width:100%">
        <label>Password (optional)</label>
        <input id="mqtt-pass" type="password" style="width:100%">
        <label>Topic Prefix</label>
        <input id="mqtt-prefix" value="adthack" style="width:100%">
        <div class="row" style="margin-top:12px">
          <button class="btn primary" onclick="saveMqtt()">Save MQTT Settings</button>
        </div>
      </div>

      <div class="card">
        <h2>Home Assistant Custom Integration API</h2>
        <p style="font-size:0.84rem;color:var(--muted)">
          The local Web UI on port 8080 requires no password. Home Assistant's <code>vista_ecp_bridge</code> custom integration authenticates to <code>/api/status?auth=1</code> and <code>/api/command</code> using this API password.
        </p>
        <label>Home Assistant API Password</label>
        <input id="api-pass" type="text" value="adthack" style="width:100%">
        <div class="row" style="margin-top:12px">
          <button class="btn primary" onclick="saveApiPass()">Save API Password</button>
        </div>
      </div>
    </div>
  </section>
</main>

<div class="toast" id="toast"></div>

<script>
let histCache = [];
let statusCache = null;

function notify(msg) {
  const t = document.getElementById('toast');
  t.textContent = msg;
  t.style.display = 'block';
  setTimeout(() => { t.style.display = 'none'; }, 2800);
}

function openTab(name, btn) {
  document.querySelectorAll('.tab').forEach(el => el.classList.remove('active'));
  document.querySelectorAll('nav button').forEach(el => el.classList.remove('active'));
  document.getElementById('tab-' + name).classList.add('active');
  if (btn) btn.classList.add('active');
  if (name === 'history') loadHistory();
  if (name === 'dump') loadFunctionDump();
}

function copyMac() {
  const mac = document.getElementById('top-mac').textContent;
  navigator.clipboard?.writeText(mac);
  notify('Copied MAC: ' + mac);
}

async function fetchStatus() {
  try {
    const r = await fetch('/api/status');
    const d = await r.json();
    statusCache = d;
    document.getElementById('top-mac').textContent = d.network.sta_mac;
    document.getElementById('setup-sta-mac').textContent = d.network.sta_mac;
    document.getElementById('setup-ap-mac').textContent = d.network.ap_mac;
    document.getElementById('setup-ip').textContent = d.network.ip;
    document.getElementById('setup-hostname').textContent = d.network.hostname;
    document.getElementById('lbl-kp-addr').textContent = d.config.keypad_addr;
    document.getElementById('lbl-reb-pin').textContent = d.config.reboot_pin;

    document.getElementById('lcd-screen').textContent =
      (d.panel.line1 || '').padEnd(16, ' ') + '\n' + (d.panel.line2 || '').padEnd(16, ' ');

    const pills = [];
    const ledMap = {
      solid_green: ['ECP SYNCED (LED GREEN)', 'ok'],
      flashing_blue: ['NO ECP SIGNAL (LED BLUE)', 'blue'],
      flashing_red: ['BUS ERROR (LED RED)', 'bad']
    };
    const lm = ledMap[d.led_state] || [d.led_state, ''];
    pills.push(`<span class="pill ${lm[1]}">${lm[0]}</span>`);
    pills.push(`<span class="pill ${d.panel.state==='disarmed'?'ok':'warn'}">STATE: ${d.panel.state.toUpperCase()}</span>`);
    pills.push(`<span class="pill ${d.panel.ready?'ok':'warn'}">${d.panel.ready?'READY':'NOT READY'}</span>`);
    pills.push(`<span class="pill ${d.panel.ac_power?'ok':'bad'}">${d.panel.ac_power?'AC OK':'NO AC'}</span>`);
    pills.push(`<span class="pill ${d.panel.low_battery?'bad':'ok'}">${d.panel.low_battery?'LOW BAT':'BAT OK'}</span>`);
    if (d.panel.chime) pills.push(`<span class="pill blue">CHIME ON</span>`);
    if (d.panel.check_trouble) pills.push(`<span class="pill bad">CHECK/TROUBLE</span>`);
    if (d.panel.in_programming) pills.push(`<span class="pill warn">PROGRAMMING MODE</span>`);
    if (d.rebooting) pills.push(`<span class="pill bad">POWER-CYCLING (${d.reboot_remaining_ms}ms)</span>`);
    pills.push(`<span class="pill ${d.mqtt.connected?'ok':''}">${d.mqtt.connected?'MQTT ONLINE':'MQTT IDLE'}</span>`);
    document.getElementById('status-pills').innerHTML = pills.join('');

    document.getElementById('bus-counters').innerHTML =
      `RX Frames: <b>${d.panel.rx_frames}</b> &bull; TX Sent: <b>${d.panel.tx_frames}</b> &bull; ` +
      `MON Frames: <b>${d.panel.mon_frames}</b><br>` +
      `Errors (Chk/Frm/Par/Col): <b>${d.panel.checksum_errors}/${d.panel.framing_errors}/${d.panel.parity_errors}/${d.panel.collisions}</b>` +
      (d.panel.captured_installer_code ? `<br>Captured #20 PIN: <b style="color:#7ee787">${d.panel.captured_installer_code}</b>` : '');

    const zb = document.getElementById('zones-tbody');
    zb.innerHTML = (d.zones || []).map(z => {
      const st = z.open ? '<span class="pill bad">OPEN / FAULT</span>' : '<span class="pill ok">CLOSED</span>';
      const fl = [z.bypass?'BYPASS':'', z.check?'CHECK':'', z.alarm?'ALARM':''].filter(Boolean).join(', ') || '—';
      return `<tr><td>Zone ${z.zone}</td><td>${st}</td><td>${fl}</td><td>${z.fault_count}</td><td>${z.updated_ms} ms</td></tr>`;
    }).join('');

    if (!window._cfgLoaded) {
      window._cfgLoaded = true;
      document.getElementById('wifi-ssid').value = d.config.wifi_ssid || '';
      document.getElementById('wifi-host').value = d.network.hostname || 'adthack';
      document.getElementById('cfg-kp-addr').value = d.config.keypad_addr;
      document.getElementById('cfg-reb-ms').value = d.config.reboot_pulse_ms;
      document.getElementById('cfg-inv-rx').checked = d.config.invert_rx;
      document.getElementById('cfg-inv-tx').checked = d.config.invert_tx;
      document.getElementById('cfg-inv-mon').checked = d.config.invert_mon;
      document.getElementById('mqtt-en').checked = d.mqtt.enabled;
      document.getElementById('mqtt-host').value = d.mqtt.host || '';
      document.getElementById('mqtt-port').value = d.mqtt.port || 1883;
      document.getElementById('mqtt-user').value = d.mqtt.user || '';
      document.getElementById('mqtt-prefix').value = d.mqtt.prefix || 'adthack';
    }
  } catch (e) {}
}

async function sendKeys(keys) {
  const r = await fetch('/api/command', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({action: 'keypad', keys})
  });
  const j = await r.json();
  notify(j.message || ('Queued: ' + keys));
  fetchStatus();
}

function sendCustomKeys() {
  const v = document.getElementById('raw-keys').value.trim();
  if (v) sendKeys(v);
}

async function panelAction(action) {
  const code = document.getElementById('pin-input').value.trim();
  const r = await fetch('/api/command', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({action, code})
  });
  const j = await r.json();
  notify(j.message || ('Executed ' + action));
  fetchStatus();
}

async function rebootPanel(installerEntry) {
  const r = await fetch('/api/reboot', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({installer_entry: installerEntry})
  });
  const j = await r.json();
  notify(j.message || 'Reboot triggered');
  fetchStatus();
}

async function loadHistory() {
  const r = await fetch('/api/history?format=json');
  const d = await r.json();
  histCache = d.entries || [];
  document.getElementById('hist-stats').textContent =
    `${d.count}/${d.capacity} records (${Math.round(d.buffer_bytes/1024)} KB / <1024 KB cap)`;
  renderHistory();
}

function renderHistory() {
  const q = document.getElementById('hist-search').value.toLowerCase();
  const src = document.getElementById('hist-src').value;
  const rows = histCache.slice().reverse().filter(e => {
    if (src && e.source !== src) return false;
    if (!q) return true;
    return (e.summary || '').toLowerCase().includes(q) ||
           (e.hex || '').toLowerCase().includes(q) ||
           (e.tag || '').toLowerCase().includes(q);
  });
  document.getElementById('hist-tbody').innerHTML = rows.slice(0, 300).map(e =>
    `<tr><td>${e.seq}</td><td>${e.ts}</td><td>${e.source}</td><td>${e.tag}</td><td>${e.summary}</td><td>${e.hex}</td></tr>`
  ).join('');
}

async function clearHistory() {
  await fetch('/api/history/clear', {method: 'POST'});
  loadHistory();
  notify('History cleared');
}

async function loadFunctionDump() {
  const r = await fetch('/api/function-dump?format=json');
  const d = await r.json();
  document.getElementById('dump-inst-code').textContent =
    d.passcode_management.captured_installer_code || 'Not captured yet (run #20 in programming mode)';
  document.getElementById('dump-json').textContent = JSON.stringify(d, null, 2);
}

async function setInstallerPin() {
  const code = document.getElementById('new-inst-code').value.trim();
  if (code.length !== 4) { notify('Enter a 4-digit installer PIN'); return; }
  const r = await fetch('/api/command', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({action: 'set_installer_code', code})
  });
  const j = await r.json();
  notify(j.message || 'Updated *20 installer code');
  loadFunctionDump();
}

async function setUserPin() {
  const m = document.getElementById('master-pin').value.trim();
  const s = document.getElementById('slot-num').value.trim().padStart(2, '0');
  const u = document.getElementById('user-pin').value.trim();
  if (m.length !== 4 || u.length !== 4) { notify('Master and User PINs must be 4 digits'); return; }
  await sendKeys(m + '8' + s + u);
}

async function scanWifi() {
  document.getElementById('scan-status').textContent = 'Scanning 2.4 GHz...';
  const r = await fetch('/api/wifi/scan');
  const d = await r.json();
  const sel = document.getElementById('wifi-list');
  sel.innerHTML = '<option value="">-- Select scanned network --</option>' +
    (d.networks || []).map(n => `<option value="${n.ssid}">${n.ssid} (${n.rssi} dBm, ${n.open?'Open':'Secured'})</option>`).join('');
  document.getElementById('scan-status').textContent = `Found ${(d.networks||[]).length} network(s)`;
}

async function saveWifi() {
  const ssid = document.getElementById('wifi-ssid').value.trim();
  const password = document.getElementById('wifi-pass').value;
  const hostname = document.getElementById('wifi-host').value.trim() || 'adthack';
  const r = await fetch('/api/config/wifi', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({ssid, password, hostname})
  });
  const j = await r.json();
  notify(j.message || 'Wi-Fi saved; connecting...');
}

async function saveHardwareCfg() {
  const body = {
    keypad_addr: parseInt(document.getElementById('cfg-kp-addr').value, 10),
    reboot_pulse_ms: parseInt(document.getElementById('cfg-reb-ms').value, 10),
    invert_rx: document.getElementById('cfg-inv-rx').checked,
    invert_tx: document.getElementById('cfg-inv-tx').checked,
    invert_mon: document.getElementById('cfg-inv-mon').checked
  };
  const r = await fetch('/api/config/hardware', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify(body)
  });
  const j = await r.json();
  notify(j.message || 'Hardware config saved');
}

async function saveMqtt() {
  const body = {
    enabled: document.getElementById('mqtt-en').checked,
    host: document.getElementById('mqtt-host').value.trim(),
    port: parseInt(document.getElementById('mqtt-port').value, 10) || 1883,
    user: document.getElementById('mqtt-user').value.trim(),
    password: document.getElementById('mqtt-pass').value,
    prefix: document.getElementById('mqtt-prefix').value.trim() || 'adthack'
  };
  const r = await fetch('/api/config/mqtt', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify(body)
  });
  const j = await r.json();
  notify(j.message || 'MQTT settings saved');
}

async function saveApiPass() {
  const api_password = document.getElementById('api-pass').value;
  const r = await fetch('/api/config/auth', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({api_password})
  });
  const j = await r.json();
  notify(j.message || 'API password updated');
}

fetchStatus();
setInterval(fetchStatus, 1500);
</script>
</body>
</html>
)rawliteral";

}  // namespace vista
