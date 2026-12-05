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
  <button id="nav-wiring" onclick="openTab('wiring', this)">Wiring Guide</button>
  <button onclick="openTab('history', this)">Signal History (&lt;1MB)</button>
  <button onclick="openTab('dump', this)">Function Dump</button>
  <button id="nav-wifi" onclick="openTab('wifi', this)">Wi-Fi &amp; Network Setup</button>
  <button onclick="openTab('mqtt', this)">MQTT &amp; HA API</button>
  <button onclick="openTab('backup', this)">Backup &amp; Restore</button>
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
          <button class="btn" onclick="panelAction('arm_instant')">Arm Instant</button>
          <button class="btn" onclick="panelAction('arm_max')">Arm Max</button>
          <button class="btn success" onclick="panelAction('disarm')">Disarm</button>
        </div>
        <div class="row" style="margin-top:6px">
          <button class="btn" onclick="panelAction('toggle_chime')">Toggle Chime</button>
          <input id="bypass-zone" type="number" min="1" max="64" placeholder="Zone #" style="width:85px">
          <button class="btn" onclick="bypassZone()">Bypass Zone</button>
          <button class="btn warn" onclick="resetPasscodes1234()">Disarm &amp; Reset Passcodes &rarr; 1234</button>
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
      <div class="row" style="justify-content:space-between">
        <h2 style="border:none;margin:0;padding:0">Hardware Wiring Self-Test (Boot &amp; Live)</h2>
        <button class="btn primary" onclick="runSelfTest()">Re-Run Self-Test</button>
      </div>
      <div id="selftest-summary" style="margin:8px 0;font-weight:600">Running boot check...</div>
      <div id="selftest-rows" class="mono" style="font-size:0.84rem;line-height:1.6"></div>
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
            <button class="btn danger" onclick="deleteUserPin()">Delete Slot</button>
          </div>
          <div class="row" style="margin-top:8px">
            <input id="reset-inst-pin" maxlength="4" placeholder="Current Inst PIN (or empty if in prog)" style="width:240px">
            <button class="btn warn" onclick="resetPasscodes1234('reset-inst-pin')">Disarm &amp; Reset All Passcodes &rarr; 1234</button>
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

  <!-- TAB 6: CONFIG BACKUP & RESTORE -->
  <section id="tab-backup" class="tab">
    <div class="grid">
      <div class="card">
        <h2>Export Persistent Configuration Backup</h2>
        <p style="font-size:0.84rem;color:var(--muted)">
          All Wi-Fi, mDNS hostname, Home Assistant API password, ECP pin/polarity, relay timing, and MQTT settings are stored in NVS across power cycles with a redundant CRC32-verified snapshot (Active NVS CRC32: <code id="lbl-cfg-crc">--------</code>).
        </p>
        <div class="row">
          <a class="btn primary" href="/api/config/backup?download=1" style="text-decoration:none">Download Backup (.JSON)</a>
          <button class="btn" onclick="loadConfigBackup()">Refresh Preview</button>
          <button class="btn" onclick="copyConfigBackup()">Copy JSON</button>
        </div>
        <label>Serialized Config Backup Preview (<code>vista_ecp_bridge_config_v1</code>)</label>
        <textarea id="backup-preview" class="mono" rows="12" readonly style="width:100%;background:#0d1117;color:var(--text);border:1px solid var(--border);border-radius:6px;padding:10px"></textarea>
      </div>

      <div class="card">
        <h2>Restore Configuration Backup to NVS</h2>
        <p style="font-size:0.84rem;color:var(--muted)">
          Upload a previously downloaded <code>adthack-config-backup.json</code> file or paste backup JSON below. CRC32 and schema are verified before writing to ESP32-C6 NVS flash.
        </p>
        <label>Load from Backup File (.json)</label>
        <input id="restore-file" type="file" accept=".json,application/json" onchange="onBackupFileSelected(this)" style="width:100%">
        <label>Backup JSON Payload</label>
        <textarea id="restore-json" class="mono" rows="9" placeholder='{"schema":"vista_ecp_bridge_config_v1", ...}' style="width:100%;background:#0d1117;color:var(--text);border:1px solid var(--border);border-radius:6px;padding:10px"></textarea>
        <label><input type="checkbox" id="restore-reboot"> Restart ESP32-C6 MCU after saving to NVS</label>
        <div class="row" style="margin-top:12px">
          <button class="btn success" onclick="restoreConfigBackup()">Validate &amp; Restore to NVS</button>
          <button class="btn danger" onclick="resetFactoryConfig()">Reset Factory Defaults</button>
        </div>
        <div id="restore-status" class="mono" style="margin-top:8px;font-size:0.82rem;color:var(--muted)"></div>
      </div>
    </div>

    <div class="card" style="margin-top:16px">
      <h2>Flash Firmware Over Wi-Fi (OTA)</h2>
      <p style="font-size:0.84rem;color:var(--muted)">
        Upload a compiled <code>vista_ecp_bridge.ino.bin</code> file directly over Wi-Fi. Requires the OTA password (<code>X-OTA-Password</code>).
      </p>
      <div class="row">
        <input id="ota-file" type="file" accept=".bin" style="flex:1;min-width:220px">
        <input id="ota-pass" type="password" placeholder="OTA Password" style="width:200px">
        <button class="btn warn" onclick="uploadOta()">Flash Over Wi-Fi</button>
      </div>
      <div id="ota-status" class="mono" style="margin-top:8px;font-size:0.82rem;color:var(--muted)"></div>
    </div>
  </section>

  <!-- TAB 7: WIRING & PINOUT FLOWCHART -->
  <section id="tab-wiring" class="tab">
    <div class="card" style="border-color:var(--amber);background:rgba(210,153,34,0.08)">
      <div class="row" style="justify-content:space-between;margin-bottom:4px">
        <h2 style="border:none;margin:0;padding:0;color:#e3b341">&#9888; Mandatory Pre-Flight Voltage Check (Read Before Wiring Power)</h2>
        <button class="btn" onclick="window.print()">Print Wiring Guide</button>
      </div>
      <p style="margin:6px 0 0;font-size:0.88rem">
        <strong>1. Disconnect ESP32-C6 first:</strong> Wire VISTA Terminal 4 (<code>AUX -</code>) and Terminal 5 (<code>AUX +12V</code>) into the <strong>LM2596</strong> input, measure <code>OUT+</code> to <code>OUT-</code> with a multimeter, and turn the brass <code>W103</code> trimpot counter-clockwise until output reads <strong><code>5.00V &plusmn; 0.05V DC</code></strong> before touching the ESP32-C6 <code>5V</code> pin.<br>
        <strong>2. Common Ground Required:</strong> VISTA Terminal 4 (<code>AUX -</code>), LM2596 <code>IN-/OUT-</code>, <code>2N3904</code> Emitter (Pin 1), Relay <code>GND</code>, and ESP32-C6 <code>GND</code> MUST all share one common ground reference.
      </p>
    </div>

    <div class="card">
      <div class="row" style="justify-content:space-between">
        <h2 style="border:none;margin:0;padding:0">End-to-End Signal &amp; Power Wiring Flowchart</h2>
        <span class="mono" style="color:var(--muted);font-size:0.8rem">12V ECP Bus &rarr; Passive/NPN Level Shift &rarr; 3.3V ESP32-C6</span>
      </div>
      <div style="overflow-x:auto;margin-top:10px">
        <svg viewBox="0 0 1040 530" style="width:100%;min-width:780px;height:auto;display:block" xmlns="http://www.w3.org/2000/svg">
          <defs>
            <marker id="arr-red" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto">
              <path d="M0,1 L10,5 L0,9 z" fill="#f85149"/>
            </marker>
            <marker id="arr-gnd" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto">
              <path d="M0,1 L10,5 L0,9 z" fill="#8b949e"/>
            </marker>
            <marker id="arr-yel" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto">
              <path d="M0,1 L10,5 L0,9 z" fill="#e3b341"/>
            </marker>
            <marker id="arr-grn" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto">
              <path d="M0,1 L10,5 L0,9 z" fill="#3fb950"/>
            </marker>
            <marker id="arr-blu" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto">
              <path d="M0,1 L10,5 L0,9 z" fill="#58a6ff"/>
            </marker>
            <marker id="arr-pur" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto">
              <path d="M0,1 L10,5 L0,9 z" fill="#bc8cff"/>
            </marker>
          </defs>

          <!-- LEFT BOX: VISTA-20P BRAIN BOARD -->
          <rect x="18" y="20" width="262" height="490" rx="10" fill="#111820" stroke="#30363d" stroke-width="2"/>
          <text x="149" y="47" text-anchor="middle" fill="#79c0ff" font-size="14" font-weight="700">VISTA-20P / ADT BRAIN</text>
          <text x="149" y="65" text-anchor="middle" fill="#8b949e" font-size="11">SAVS20P5 &bull; Screw Terminals</text>

          <!-- Screw Terminals -->
          <rect x="34" y="84" width="230" height="52" rx="6" fill="#161b22" stroke="#bc8cff" stroke-width="1.5"/>
          <text x="46" y="106" fill="#e6edf3" font-size="12.5" font-weight="700">Term 1 &amp; 2 &mdash; 16.5V AC</text>
          <text x="46" y="124" fill="#8b949e" font-size="11">Panel Power Input (+ Batt Disc.)</text>

          <rect x="34" y="156" width="230" height="52" rx="6" fill="#161b22" stroke="#f85149" stroke-width="1.5"/>
          <text x="46" y="178" fill="#ffa198" font-size="12.5" font-weight="700">Term 5 &mdash; AUX + (RED)</text>
          <text x="46" y="196" fill="#8b949e" font-size="11">+12.0V to 13.8V DC Bus Supply</text>

          <rect x="34" y="224" width="230" height="52" rx="6" fill="#161b22" stroke="#8b949e" stroke-width="1.5"/>
          <text x="46" y="246" fill="#e6edf3" font-size="12.5" font-weight="700">Term 4 &mdash; AUX &minus; (BLACK)</text>
          <text x="46" y="264" fill="#8b949e" font-size="11">Common System Ground (GND)</text>

          <rect x="34" y="302" width="230" height="54" rx="6" fill="#161b22" stroke="#e3b341" stroke-width="1.5"/>
          <text x="46" y="324" fill="#e3b341" font-size="12.5" font-weight="700">Term 7 &mdash; DATA OUT (YELLOW)</text>
          <text x="46" y="342" fill="#8b949e" font-size="11">Panel TX &rarr; Keypads (12V 4800 8E2)</text>

          <rect x="34" y="392" width="230" height="62" rx="6" fill="#161b22" stroke="#3fb950" stroke-width="1.5"/>
          <text x="46" y="415" fill="#7ee787" font-size="12.5" font-weight="700">Term 6 &mdash; DATA IN (GREEN)</text>
          <text x="46" y="433" fill="#8b949e" font-size="11">Panel RX &larr; Keypads (12V Open-Coll.)</text>
          <text x="46" y="447" fill="#8b949e" font-size="10.5">Splits to 47k&Omega; Monitor + 2N3904 Coll.</text>

          <!-- MIDDLE STAGE COMPONENTS -->
          <!-- 1. Power-Cycle Relay -->
          <rect x="380" y="76" width="275" height="64" rx="8" fill="#161b22" stroke="#bc8cff" stroke-width="1.8"/>
          <text x="517" y="98" text-anchor="middle" fill="#d2a8ff" font-size="12.5" font-weight="700">5V SPDT Power-Cycle Relay</text>
          <text x="517" y="115" text-anchor="middle" fill="#e6edf3" font-size="11">COM &amp; NC inline with Panel Power</text>
          <text x="517" y="131" text-anchor="middle" fill="#8b949e" font-size="10.5">Pulses open 5s for *+# Installer Entry</text>

          <!-- 2. LM2596 Buck -->
          <rect x="380" y="158" width="275" height="78" rx="8" fill="#161b22" stroke="#f85149" stroke-width="1.8"/>
          <text x="517" y="180" text-anchor="middle" fill="#ffa198" font-size="12.5" font-weight="700">LM2596 Buck Converter (HW-411)</text>
          <text x="517" y="198" text-anchor="middle" fill="#e6edf3" font-size="11">IN+ (12V) / IN&minus; (GND) &rarr; OUT+ / OUT&minus;</text>
          <text x="517" y="216" text-anchor="middle" fill="#e3b341" font-size="11" font-weight="700">TRIM W103 TO EXACTLY 5.00V DC!</text>

          <!-- 3. 47k Resistor Yellow RX -->
          <rect x="415" y="307" width="205" height="44" rx="8" fill="#1f242c" stroke="#e3b341" stroke-width="1.8"/>
          <text x="517" y="327" text-anchor="middle" fill="#e3b341" font-size="12.5" font-weight="700">47k&Omega; Resistor (Inline)</text>
          <text x="517" y="343" text-anchor="middle" fill="#8b949e" font-size="10.5">Limits 12V to 0.22mA (Non-Inverted)</text>

          <!-- 4. 47k Resistor Green Monitor -->
          <rect x="415" y="370" width="205" height="44" rx="8" fill="#1f242c" stroke="#3fb950" stroke-width="1.8"/>
          <text x="517" y="390" text-anchor="middle" fill="#7ee787" font-size="12.5" font-weight="700">47k&Omega; Resistor (Inline)</text>
          <text x="517" y="406" text-anchor="middle" fill="#8b949e" font-size="10.5">Monitors Physical Keypad TX</text>

          <!-- 5. 2N3904 + 1k NPN Stage -->
          <rect x="380" y="432" width="275" height="82" rx="8" fill="#161b22" stroke="#58a6ff" stroke-width="1.8"/>
          <text x="517" y="452" text-anchor="middle" fill="#79c0ff" font-size="12.5" font-weight="700">2N3904 NPN + 1k&Omega; Base Resistor</text>
          <text x="517" y="470" text-anchor="middle" fill="#e6edf3" font-size="11">Pin 3 (Collector) &rarr; Term 6 Green Bus</text>
          <text x="517" y="486" text-anchor="middle" fill="#e6edf3" font-size="11">Pin 2 (Base) &larr; [1k&Omega;] &larr; ESP GPIO <tspan id="svg-tx-pin2">5</tspan></text>
          <text x="517" y="502" text-anchor="middle" fill="#8b949e" font-size="10.5">Pin 1 (Emitter) &rarr; Common GND (Term 4)</text>

          <!-- RIGHT BOX: ESP32-C6 BRIDGE -->
          <rect x="758" y="20" width="264" height="490" rx="10" fill="#111820" stroke="#2f81f7" stroke-width="2"/>
          <text x="890" y="47" text-anchor="middle" fill="#79c0ff" font-size="14" font-weight="700">ESP32-C6 BRIDGE (adthack)</text>
          <text x="890" y="65" text-anchor="middle" fill="#8b949e" font-size="11">Dual USB-C &bull; 3.3V Logic</text>

          <!-- ESP32 Pins -->
          <rect x="774" y="84" width="232" height="46" rx="6" fill="#161b22" stroke="#bc8cff" stroke-width="1.5"/>
          <text x="786" y="105" fill="#d2a8ff" font-size="12.5" font-weight="700">GPIO <tspan id="svg-reb-pin">6</tspan> &mdash; Relay IN</text>
          <text x="786" y="121" fill="#8b949e" font-size="10.5">Active-HIGH Reboot Trigger</text>

          <rect x="774" y="156" width="232" height="46" rx="6" fill="#161b22" stroke="#f85149" stroke-width="1.5"/>
          <text x="786" y="177" fill="#ffa198" font-size="12.5" font-weight="700">5V Pin &mdash; Regulated +5.00V</text>
          <text x="786" y="193" fill="#8b949e" font-size="10.5">From Calibrated LM2596 OUT+</text>

          <rect x="774" y="224" width="232" height="46" rx="6" fill="#161b22" stroke="#8b949e" stroke-width="1.5"/>
          <text x="786" y="245" fill="#e6edf3" font-size="12.5" font-weight="700">GND Pin &mdash; Common Ground</text>
          <text x="786" y="261" fill="#8b949e" font-size="10.5">Tied to Term 4, LM2596 &amp; 2N3904-E</text>

          <rect x="774" y="306" width="232" height="46" rx="6" fill="#161b22" stroke="#e3b341" stroke-width="1.5"/>
          <text x="786" y="327" fill="#e3b341" font-size="12.5" font-weight="700">GPIO <tspan id="svg-rx-pin">4</tspan> &mdash; ECP RX</text>
          <text x="786" y="343" fill="#8b949e" font-size="10.5">UART1 RX (4800 8E2, inv=false)</text>

          <rect x="774" y="370" width="232" height="46" rx="6" fill="#161b22" stroke="#3fb950" stroke-width="1.5"/>
          <text x="786" y="391" fill="#7ee787" font-size="12.5" font-weight="700">GPIO <tspan id="svg-mon-pin">10</tspan> &mdash; ECP Monitor</text>
          <text x="786" y="407" fill="#8b949e" font-size="10.5">Edge ISR Sniffer (4800 8E2)</text>

          <rect x="774" y="434" width="232" height="46" rx="6" fill="#161b22" stroke="#58a6ff" stroke-width="1.5"/>
          <text x="786" y="455" fill="#79c0ff" font-size="12.5" font-weight="700">GPIO <tspan id="svg-tx-pin">5</tspan> &mdash; ECP TX (Inv)</text>
          <text x="786" y="471" fill="#8b949e" font-size="10.5">UART1 TX Inverted &rarr; 1k&Omega; &rarr; 2N3904</text>

          <text x="890" y="500" text-anchor="middle" fill="#8b949e" font-size="11">Onboard GPIO <tspan id="svg-led-pin">8</tspan>: WS2812 Status LED</text>

          <!-- WIRES & ARROWS -->
          <!-- Relay wires -->
          <line x1="380" y1="108" x2="266" y2="108" stroke="#bc8cff" stroke-width="2.3" stroke-dasharray="6,4" marker-end="url(#arr-pur)"/>
          <line x1="774" y1="108" x2="657" y2="108" stroke="#bc8cff" stroke-width="2.5" marker-end="url(#arr-pur)"/>

          <!-- +12V -> LM2596 -> +5.00V -->
          <line x1="264" y1="182" x2="378" y2="182" stroke="#f85149" stroke-width="2.8" marker-end="url(#arr-red)"/>
          <text x="321" y="174" text-anchor="middle" fill="#ffa198" font-size="10.5" font-weight="700">+12V</text>
          <line x1="655" y1="180" x2="772" y2="180" stroke="#f85149" stroke-width="2.8" marker-end="url(#arr-red)"/>
          <text x="714" y="172" text-anchor="middle" fill="#ffa198" font-size="10.5" font-weight="700">+5.00V</text>

          <!-- Common GND bus -->
          <line x1="264" y1="248" x2="772" y2="248" stroke="#8b949e" stroke-width="2.4" stroke-dasharray="7,4" marker-end="url(#arr-gnd)"/>
          <line x1="350" y1="248" x2="350" y2="215" stroke="#8b949e" stroke-width="2" stroke-dasharray="4,3"/>
          <line x1="350" y1="215" x2="380" y2="215" stroke="#8b949e" stroke-width="2" stroke-dasharray="4,3"/>
          <line x1="350" y1="248" x2="350" y2="498" stroke="#8b949e" stroke-width="2" stroke-dasharray="4,3"/>
          <line x1="350" y1="498" x2="380" y2="498" stroke="#8b949e" stroke-width="2" stroke-dasharray="4,3"/>
          <circle cx="350" cy="248" r="4" fill="#8b949e"/>

          <!-- Term 7 Yellow -> 47k -> GPIO 4 -->
          <line x1="264" y1="329" x2="413" y2="329" stroke="#e3b341" stroke-width="2.8" marker-end="url(#arr-yel)"/>
          <line x1="620" y1="329" x2="772" y2="329" stroke="#e3b341" stroke-width="2.8" marker-end="url(#arr-yel)"/>

          <!-- Term 6 Green split -> 47k Monitor (GPIO 10) AND 2N3904 Collector -->
          <line x1="264" y1="422" x2="318" y2="422" stroke="#3fb950" stroke-width="2.8"/>
          <circle cx="318" cy="422" r="4.5" fill="#3fb950"/>
          <!-- Branch A up to 47k Monitor -->
          <path d="M318,422 L318,392 L413,392" fill="none" stroke="#3fb950" stroke-width="2.6" marker-end="url(#arr-grn)"/>
          <line x1="620" y1="392" x2="772" y2="392" stroke="#3fb950" stroke-width="2.6" marker-end="url(#arr-grn)"/>
          <!-- Branch B down to 2N3904 Collector -->
          <path d="M380,465 L318,465 L318,422" fill="none" stroke="#3fb950" stroke-width="2.6"/>

          <!-- GPIO 5 TX -> 1k -> 2N3904 Base -->
          <line x1="774" y1="458" x2="657" y2="458" stroke="#58a6ff" stroke-width="2.8" marker-end="url(#arr-blu)"/>
          <text x="715" y="450" text-anchor="middle" fill="#79c0ff" font-size="10.5" font-weight="700">1k&Omega; Base</text>
        </svg>
      </div>
    </div>

    <div class="grid">
      <div class="card">
        <h2>2N3904 Transistor Pinout (Flat Face Toward You)</h2>
        <div style="display:flex;gap:16px;align-items:center;flex-wrap:wrap">
          <svg viewBox="0 0 230 175" style="width:210px;height:auto;flex-shrink:0" xmlns="http://www.w3.org/2000/svg">
            <path d="M55,28 L175,28 L175,78 C175,92 55,92 55,78 Z" fill="#21262d" stroke="#79c0ff" stroke-width="2"/>
            <line x1="55" y1="28" x2="175" y2="28" stroke="#e6edf3" stroke-width="3"/>
            <text x="115" y="54" text-anchor="middle" fill="#e6edf3" font-size="13" font-weight="700">2N3904</text>
            <text x="115" y="70" text-anchor="middle" fill="#8b949e" font-size="10">FLAT FACE FRONT</text>
            <line x1="75" y1="86" x2="75" y2="142" stroke="#8b949e" stroke-width="4"/>
            <line x1="115" y1="88" x2="115" y2="142" stroke="#58a6ff" stroke-width="4"/>
            <line x1="155" y1="86" x2="155" y2="142" stroke="#3fb950" stroke-width="4"/>
            <text x="75" y="158" text-anchor="middle" fill="#e6edf3" font-size="11.5" font-weight="700">1: E</text>
            <text x="75" y="171" text-anchor="middle" fill="#8b949e" font-size="10">GND</text>
            <text x="115" y="158" text-anchor="middle" fill="#79c0ff" font-size="11.5" font-weight="700">2: B</text>
            <text x="115" y="171" text-anchor="middle" fill="#79c0ff" font-size="10">1k&Omega;&rarr;GPIO5</text>
            <text x="155" y="158" text-anchor="middle" fill="#7ee787" font-size="11.5" font-weight="700">3: C</text>
            <text x="155" y="171" text-anchor="middle" fill="#7ee787" font-size="10">T6 Green</text>
          </svg>
          <div style="flex:1;min-width:190px;font-size:0.85rem">
            <p style="margin-top:0">Hold the <strong>2N3904</strong> with the <strong>flat plastic face pointing at you</strong> and the 3 metal legs pointing down:</p>
            <ul style="padding-left:18px;margin:6px 0">
              <li><strong>Left (Pin 1 &mdash; Emitter):</strong> Common <code>GND</code> (VISTA Term 4)</li>
              <li><strong>Middle (Pin 2 &mdash; Base):</strong> <code>1k&Omega;</code> resistor &rarr; ESP32 <code>GPIO 5</code></li>
              <li><strong>Right (Pin 3 &mdash; Collector):</strong> Direct to VISTA <code>Term 6 (Green)</code></li>
            </ul>
          </div>
        </div>
      </div>

      <div class="card">
        <h2>WS2812 LED Diagnostics (GPIO 8) &amp; Build Order</h2>
        <table>
          <thead><tr><th>LED Color</th><th>Meaning</th><th>Action</th></tr></thead>
          <tbody>
            <tr><td><span class="pill blue">Flashing Blue (1 Hz)</span></td><td>No ECP frames seen</td><td>Check Yellow wire (<code>Term 7 &rarr; 47k&Omega; &rarr; GPIO 4</code>) &amp; Common <code>GND</code></td></tr>
            <tr><td><span class="pill ok">Solid 50% Green</span></td><td>ECP Bus Synced</td><td>Valid <code>F7</code>/<code>F6</code> frames decoding cleanly at <code>4800 8E2</code></td></tr>
            <tr><td><span class="pill bad">Flashing Red (4 Hz)</span></td><td>Bus / Parity / Collision</td><td>Verify <code>invert_rx=true</code>, <code>invert_tx=true</code>, and <code>2N3904</code> E/B/C orientation</td></tr>
          </tbody>
        </table>
        <p style="font-size:0.82rem;color:var(--muted);margin:10px 0 0">
          <strong>Tip:</strong> Test ECP decoding safely over USB power first (connect only <code>Term 4 GND</code> + <code>Term 7 &rarr; 47k&Omega; &rarr; GPIO 4</code>) before connecting <code>5V</code> buck power or <code>Term 6</code> TX!
        </p>
      </div>
    </div>

    <div class="card">
      <div class="row" style="justify-content:space-between">
        <h2 style="border:none;margin:0;padding:0">Interactive Wire-by-Wire Bench Checklist</h2>
        <button class="btn" onclick="resetWireChecks()">Clear Checkmarks</button>
      </div>
      <table style="margin-top:8px">
        <thead>
          <tr><th>Done</th><th>Step</th><th>From (Panel / Stage)</th><th>Inline Part</th><th>To (ESP32-C6 / Stage)</th><th>Notes / Polarity</th></tr>
        </thead>
        <tbody id="wire-checklist">
          <tr><td><input type="checkbox" data-wire="w1" onchange="saveWireChecks()"></td><td><strong>1</strong></td><td>VISTA <strong>Term 4</strong> (<code>AUX &minus;</code> Black)</td><td>Direct wire</td><td>LM2596 <code>IN&minus;</code></td><td>Common DC Ground</td></tr>
          <tr><td><input type="checkbox" data-wire="w2" onchange="saveWireChecks()"></td><td><strong>2</strong></td><td>VISTA <strong>Term 5</strong> (<code>AUX +</code> Red)</td><td>Direct wire</td><td>LM2596 <code>IN+</code></td><td>+12V&ndash;13.8V DC input; <strong>trim OUT+ to 5.00V now!</strong></td></tr>
          <tr><td><input type="checkbox" data-wire="w3" onchange="saveWireChecks()"></td><td><strong>3</strong></td><td>LM2596 <code>OUT&minus;</code></td><td>Common GND bus</td><td>ESP32-C6 <code>GND</code> + 2N3904 <code>Pin 1 (E)</code></td><td>Tie all grounds together before powering</td></tr>
          <tr><td><input type="checkbox" data-wire="w4" onchange="saveWireChecks()"></td><td><strong>4</strong></td><td>VISTA <strong>Term 7</strong> (<code>Yellow</code>)</td><td><strong>1&times; 47k&Omega;</strong> resistor</td><td>ESP32-C6 <code>GPIO 4</code> (ECP RX)</td><td>Panel TX data out (<code>invert_rx = true</code>)</td></tr>
          <tr><td><input type="checkbox" data-wire="w5" onchange="saveWireChecks()"></td><td><strong>5</strong></td><td>VISTA <strong>Term 6</strong> (<code>Green</code>)</td><td><strong>1&times; 47k&Omega;</strong> resistor</td><td>ESP32-C6 <code>GPIO 10</code> (Monitor)</td><td>Sniffs physical/ADT keypad keypresses</td></tr>
          <tr><td><input type="checkbox" data-wire="w6" onchange="saveWireChecks()"></td><td><strong>6</strong></td><td>ESP32-C6 <code>GPIO 5</code> (ECP TX)</td><td><strong>1&times; 1k&Omega;</strong> resistor</td><td>2N3904 <code>Pin 2 (Base)</code></td><td>Hardware UART TX inverted (<code>invert_tx = true</code>)</td></tr>
          <tr><td><input type="checkbox" data-wire="w7" onchange="saveWireChecks()"></td><td><strong>7</strong></td><td>2N3904 <code>Pin 3 (Collector)</code></td><td>Direct wire</td><td>VISTA <strong>Term 6</strong> (<code>Green</code>)</td><td>Open-collector pull-down on keypad TX line</td></tr>
          <tr><td><input type="checkbox" data-wire="w8" onchange="saveWireChecks()"></td><td><strong>8</strong></td><td>ESP32-C6 <code>GPIO 6</code> (Reboot)</td><td>Direct wire</td><td>5V Relay <code>IN</code> (<code>COM/NC</code> on Panel Power)</td><td>Optional power-cycle trigger for 50s <code>*+#</code> entry</td></tr>
          <tr><td><input type="checkbox" data-wire="w9" onchange="saveWireChecks()"></td><td><strong>9</strong></td><td>LM2596 <code>OUT+</code> (<strong>Verified 5.00V</strong>)</td><td>Direct wire</td><td>ESP32-C6 <code>5V</code></td><td>Connect last after confirming 5.00V on meter</td></tr>
        </tbody>
      </table>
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
  const sec = document.getElementById('tab-' + name);
  if (!sec) return;
  document.querySelectorAll('.tab').forEach(el => el.classList.remove('active'));
  document.querySelectorAll('nav button').forEach(el => el.classList.remove('active'));
  sec.classList.add('active');
  if (btn) {
    btn.classList.add('active');
  } else {
    document.querySelectorAll('nav button').forEach(b => {
      if ((b.getAttribute('onclick') || '').includes("'" + name + "'")) b.classList.add('active');
    });
  }
  if (location.hash !== '#' + name && !(name === 'dash' && !location.hash)) {
    history.replaceState(null, '', '#' + name);
  }
  if (name === 'history') loadHistory();
  if (name === 'dump') loadFunctionDump();
  if (name === 'backup') loadConfigBackup();
}

function copyMac() {
  const mac = document.getElementById('top-mac').textContent;
  navigator.clipboard?.writeText(mac);
  notify('Copied MAC: ' + mac);
}

let statusInFlight = false;
let uiBusy = false;

async function fetchStatus() {
  if (statusInFlight || uiBusy) return;
  statusInFlight = true;
  const ctrl = new AbortController();
  const tid = setTimeout(() => ctrl.abort(), 3500);
  try {
    const r = await fetch('/api/status', {signal: ctrl.signal});
    const d = await r.json();
    statusCache = d;
    document.getElementById('top-mac').textContent = d.network.sta_mac;
    document.getElementById('setup-sta-mac').textContent = d.network.sta_mac;
    document.getElementById('setup-ap-mac').textContent = d.network.ap_mac;
    document.getElementById('setup-ip').textContent = d.network.ip;
    document.getElementById('setup-hostname').textContent = d.network.hostname;
    document.getElementById('lbl-kp-addr').textContent = d.config.keypad_addr;
    document.getElementById('lbl-reb-pin').textContent = d.config.reboot_pin;
    const pinIds = {
      'svg-rx-pin': d.config.rx_pin,
      'svg-tx-pin': d.config.tx_pin,
      'svg-tx-pin2': d.config.tx_pin,
      'svg-mon-pin': d.config.monitor_pin,
      'svg-led-pin': d.config.led_pin,
      'svg-reb-pin': d.config.reboot_pin
    };
    Object.entries(pinIds).forEach(([id, val]) => {
      const el = document.getElementById(id);
      if (el && val !== undefined) el.textContent = val;
    });
    if (d.config.crc32) document.getElementById('lbl-cfg-crc').textContent = d.config.crc32;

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

    if (d.selftest) {
      const st = d.selftest;
      const badge = (ok) => ok ? '<span class="pill ok">PASS</span>' : '<span class="pill bad">FAIL</span>';
      document.getElementById('selftest-summary').innerHTML = st.completed
        ? `${badge(st.all_ok)} ${st.summary || ''} <span style="color:var(--muted);font-weight:400">(@ ${st.timestamp_ms} ms)</span>`
        : 'Waiting for boot self-test (~3.5s)...';
      document.getElementById('selftest-rows').innerHTML = st.completed ? [
        `${badge(st.rx_ok)} <b>ECP RX (Yellow &rarr; 47k &rarr; GPIO4):</b> ${st.rx_detail || ''}`,
        `${badge(st.mon_ok)} <b>ECP Mon (Green &rarr; 47k &rarr; GPIO10):</b> ${st.mon_detail || ''}`,
        `${badge(st.tx_loopback_ok)} <b>ECP TX / 2N3904 Loopback (GPIO5 &rarr; 1k &rarr; Q1 &rarr; Term 6):</b> ${st.tx_detail || ''}`,
        `${badge(st.ecp_sync_ok)} <b>ECP Bus Sync (4800 8E2):</b> ${st.ecp_sync_ok ? 'PASS (synced)' : 'FAIL (not synced)'}`
      ].join('<br>') : '';
    }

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
      // When connected via provisioning AP ("adt-hack") before home Wi-Fi is configured,
      // open the Wi-Fi & Network Setup tab automatically so settings are front-and-center.
      if (d.network.ap_active && !d.network.sta_connected && !window._apAutoTabDone) {
        window._apAutoTabDone = true;
        openTab('wifi', document.getElementById('nav-wifi'));
      }
    }
  } catch (e) {
    // Ignore transient poll timeout
  } finally {
    clearTimeout(tid);
    statusInFlight = false;
  }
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
  uiBusy = true;
  const ctrl = new AbortController();
  const tid = setTimeout(() => ctrl.abort(), 8000);
  document.getElementById('hist-stats').textContent = 'Loading history...';
  try {
    const r = await fetch('/api/history?format=json&limit=150', {signal: ctrl.signal});
    const d = await r.json();
    histCache = d.entries || [];
    document.getElementById('hist-stats').textContent =
      `${d.count}/${d.capacity} records (${Math.round(d.buffer_bytes/1024)} KB / <1024 KB cap)`;
    renderHistory();
  } catch (e) {
    document.getElementById('hist-stats').textContent = 'History load failed: ' + (e.message || e);
    notify('History load failed');
  } finally {
    clearTimeout(tid);
    uiBusy = false;
  }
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
  uiBusy = true;
  const ctrl = new AbortController();
  const tid = setTimeout(() => ctrl.abort(), 8000);
  document.getElementById('dump-json').textContent = 'Loading function dump...';
  try {
    const r = await fetch('/api/function-dump?format=json', {signal: ctrl.signal});
    const d = await r.json();
    document.getElementById('dump-inst-code').textContent =
      d.passcode_management.captured_installer_code || 'Not captured yet (run #20 in programming mode)';
    document.getElementById('dump-json').textContent = JSON.stringify(d, null, 2);
  } catch (e) {
    document.getElementById('dump-json').textContent = 'Function dump failed: ' + (e.message || e);
    notify('Function dump failed');
  } finally {
    clearTimeout(tid);
    uiBusy = false;
  }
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

async function deleteUserPin() {
  const m = document.getElementById('master-pin').value.trim();
  const s = parseInt(document.getElementById('slot-num').value.trim(), 10);
  if (m.length !== 4 || isNaN(s) || s < 3 || s > 33) { notify('Enter 4-digit Master PIN and slot 3..33'); return; }
  const r = await fetch('/api/command', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({action: 'delete_user_code', code: m, slot: s})
  });
  const j = await r.json();
  notify(j.message || j.error || 'Delete user queued');
}

async function bypassZone() {
  const code = document.getElementById('pin-input').value.trim();
  const z = parseInt(document.getElementById('bypass-zone').value.trim(), 10);
  if (code.length < 4 || isNaN(z) || z < 1 || z > 64) { notify('Enter 4-digit PIN and zone 1..64'); return; }
  const r = await fetch('/api/command', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({action: 'bypass_zone', code, zone: z})
  });
  const j = await r.json();
  notify(j.message || j.error || 'Bypass queued');
}

async function runSelfTest() {
  const r = await fetch('/api/selftest', {method: 'POST'});
  const j = await r.json();
  notify(j.summary || 'Self-test complete');
  fetchStatus();
}

async function resetPasscodes1234(inputId) {
  const el = document.getElementById(inputId || 'pin-input');
  const code = el ? el.value.trim() : '';
  const r = await fetch('/api/command', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({action: 'reset_passcodes_1234', code})
  });
  const j = await r.json();
  notify(j.message || j.error || 'Reset passcodes -> 1234 queued');
  fetchStatus();
}

async function uploadOta() {
  const f = document.getElementById('ota-file').files[0];
  const pw = document.getElementById('ota-pass').value;
  const st = document.getElementById('ota-status');
  if (!f) { notify('Select a compiled .bin file first'); return; }
  if (!pw) { notify('Enter OTA password'); return; }
  uiBusy = true;
  st.textContent = 'Uploading ' + f.name + ' (' + Math.round(f.size / 1024) + ' KB)...';
  try {
    const fd = new FormData();
    fd.append('firmware', f, f.name);
    const r = await fetch('/api/ota', {
      method: 'POST',
      headers: {'X-OTA-Password': pw},
      body: fd
    });
    const j = await r.json();
    st.textContent = j.message || j.error || 'Done';
    notify(j.ok ? 'OTA flashed! Rebooting...' : ('OTA failed: ' + (j.error || r.status)));
  } catch (e) {
    st.textContent = 'OTA error: ' + (e.message || e);
    notify('OTA upload failed');
  } finally {
    uiBusy = false;
  }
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

async function loadConfigBackup() {
  const r = await fetch('/api/config/backup');
  const txt = await r.text();
  document.getElementById('backup-preview').value = txt;
}

function copyConfigBackup() {
  const txt = document.getElementById('backup-preview').value;
  navigator.clipboard?.writeText(txt);
  notify('Copied config backup JSON');
}

function onBackupFileSelected(inp) {
  const f = inp.files && inp.files[0];
  if (!f) return;
  const reader = new FileReader();
  reader.onload = () => {
    document.getElementById('restore-json').value = String(reader.result || '');
    notify('Loaded ' + f.name + ' (' + f.size + ' B)');
  };
  reader.readAsText(f);
}

async function restoreConfigBackup() {
  const payload = document.getElementById('restore-json').value.trim();
  if (!payload) { notify('Select a backup file or paste backup JSON first'); return; }
  const reboot = document.getElementById('restore-reboot').checked ? '1' : '0';
  const r = await fetch('/api/config/restore?reboot=' + reboot, {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: payload
  });
  const j = await r.json();
  const st = document.getElementById('restore-status');
  if (j.ok) {
    st.style.color = '#7ee787';
    st.textContent = `Restored OK (CRC32 ${j.crc32}, Hostname ${j.hostname}, Keypad ${j.keypad_addr})`;
    window._cfgLoaded = false;
    notify(j.message || 'Config restored');
    if (!j.rebooting_mcu) { fetchStatus(); loadConfigBackup(); }
  } else {
    st.style.color = '#ffa198';
    st.textContent = 'Restore rejected: ' + (j.error || 'validation error');
    notify('Restore failed: ' + (j.error || 'invalid backup'));
  }
}

async function resetFactoryConfig() {
  const r = await fetch('/api/config/reset', {method: 'POST'});
  const j = await r.json();
  window._cfgLoaded = false;
  notify(j.message || 'Factory defaults restored');
  fetchStatus();
  loadConfigBackup();
}
function saveWireChecks() {
  const state = {};
  document.querySelectorAll('#wire-checklist input[type="checkbox"]').forEach(cb => {
    state[cb.dataset.wire] = cb.checked;
  });
  try { localStorage.setItem('adthack_wire_checks', JSON.stringify(state)); } catch (e) {}
}

function loadWireChecks() {
  try {
    const state = JSON.parse(localStorage.getItem('adthack_wire_checks') || '{}');
    document.querySelectorAll('#wire-checklist input[type="checkbox"]').forEach(cb => {
      if (state[cb.dataset.wire]) cb.checked = true;
    });
  } catch (e) {}
}

function resetWireChecks() {
  document.querySelectorAll('#wire-checklist input[type="checkbox"]').forEach(cb => { cb.checked = false; });
  try { localStorage.removeItem('adthack_wire_checks'); } catch (e) {}
  notify('Wiring checklist cleared');
}

loadWireChecks();
if (location.pathname === '/wiring' || location.hash === '#wiring') {
  window._apAutoTabDone = true;
  openTab('wiring', document.getElementById('nav-wiring'));
} else if (location.hash && location.hash.length > 1) {
  window._apAutoTabDone = true;
  openTab(location.hash.substring(1));
}
fetchStatus();
setInterval(fetchStatus, 2000);
</script>
</body>
</html>
)rawliteral";

}  // namespace vista
