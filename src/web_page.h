#pragma once
#include <Arduino.h>

// The web app, served at "/". Self-contained (no CDN) so it works without internet.
const char WEB_PAGE[] PROGMEM = R"html(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="theme-color" content="#f2f3f5" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#0c0d10" media="(prefers-color-scheme: dark)">
<title>Smart Door</title>
<style>
:root {
  --bg: #f2f3f5; --card: #ffffff; --raised: #f7f8fa; --text: #111318; --muted: #6b7180; --line: #e3e5ea;
  --locked: #e5484d; --open: #30a46c; --moving: #f5a524; --manual: #8e4ec6; --accent: #3e63dd;
  --on-color: #ffffff; --shadow: 0 1px 2px rgba(16,24,40,.05), 0 4px 16px rgba(16,24,40,.06);
  --term-bg: #0d1117; --term-text: #c9d1d9;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #0c0d10; --card: #16181d; --raised: #1d2027; --text: #eceef2; --muted: #8b91a0; --line: #262a33;
    --locked: #ff6369; --open: #3dd68c; --moving: #ffc53d; --manual: #bf7af0; --accent: #7b9cff;
    --on-color: #0c0d10; --shadow: none;
  }
}
* { box-sizing: border-box; }
html, body { height: 100%; }
body {
  margin: 0; background: var(--bg); color: var(--text);
  font: 16px/1.45 -apple-system, BlinkMacSystemFont, "SF Pro Text", "Segoe UI", Roboto, sans-serif;
  -webkit-font-smoothing: antialiased; -webkit-tap-highlight-color: transparent;
}
.app { max-width: 460px; margin: 0 auto; min-height: 100%; display: flex; flex-direction: column;
  padding: max(14px, env(safe-area-inset-top)) 16px calc(84px + env(safe-area-inset-bottom)); }
header { display: flex; justify-content: space-between; align-items: center; margin: 4px 0 16px; }
h1 { font-size: 26px; letter-spacing: -.02em; margin: 0; }
.pill { display: inline-flex; align-items: center; gap: 6px; font-size: 13px; font-weight: 500; color: var(--muted);
  background: var(--card); border: 1px solid var(--line); border-radius: 999px; padding: 5px 11px; }
.pill i { width: 7px; height: 7px; border-radius: 50%; background: var(--open); }
.pill.off i { background: var(--locked); }
.view { display: grid; gap: 14px; align-content: start; }
[hidden] { display: none !important; }
.card { background: var(--card); border: 1px solid var(--line); border-radius: 20px; padding: 18px; box-shadow: var(--shadow); }
.label { font-size: 12px; font-weight: 600; color: var(--muted); text-transform: uppercase; letter-spacing: .06em; margin: 0; }
.banner { display: flex; gap: 10px; align-items: center; background: var(--accent); color: var(--on-color);
  border-radius: 14px; padding: 12px 14px; font-size: 14px; font-weight: 500; }
svg { display: block; }
.icon { width: 22px; height: 22px; fill: none; stroke: currentColor; stroke-width: 2; stroke-linecap: round; stroke-linejoin: round; }

/* status */
.hero { display: flex; flex-direction: column; align-items: center; text-align: center; padding: 26px 18px 18px; --c: var(--muted); }
.badge { position: relative; width: 112px; height: 112px; border-radius: 50%; display: grid; place-items: center;
  color: var(--c); background: color-mix(in srgb, var(--c) 12%, transparent); transition: color .3s, background .3s; }
.badge::after { content: ""; position: absolute; inset: -6px; border-radius: 50%; border: 2px solid var(--c); opacity: .35; }
.badge.moving::after { animation: pulse 1.2s ease-out infinite; }
@keyframes pulse { from { transform: scale(.92); opacity: .6; } to { transform: scale(1.12); opacity: 0; } }
.badge svg { width: 52px; height: 52px; stroke-width: 1.8; }
.state { font-size: 30px; font-weight: 700; letter-spacing: -.02em; margin-top: 16px; color: var(--c); transition: color .3s; }
.mode { color: var(--muted); font-size: 15px; }
.parts { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; width: 100%; margin-top: 18px; }
.part { background: var(--raised); border-radius: 14px; padding: 10px 12px; text-align: left; }
.part .k { font-size: 12px; color: var(--muted); }
.part .v { font-weight: 600; display: flex; justify-content: space-between; gap: 6px; }
.part .v small { color: var(--muted); font-weight: 500; }

/* actions */
.actions { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; }
.action { font: inherit; display: flex; flex-direction: column; align-items: flex-start; gap: 18px; text-align: left;
  padding: 16px; border-radius: 20px; border: 1px solid var(--line); background: var(--card); color: var(--text);
  box-shadow: var(--shadow); cursor: pointer; transition: transform .1s, border-color .2s, background .2s; }
.action:active { transform: scale(.97); }
.action .ic { width: 40px; height: 40px; border-radius: 12px; display: grid; place-items: center; color: var(--on-color); background: var(--c); }
.action b { display: block; font-size: 16px; }
.action span { font-size: 13px; color: var(--muted); }
.action[aria-pressed="true"] { border-color: var(--c); background: color-mix(in srgb, var(--c) 9%, var(--card)); }
.action:disabled { opacity: .6; }
.toggle { display: flex; align-items: center; gap: 14px; cursor: pointer; }
.toggle .ic { width: 40px; height: 40px; border-radius: 12px; display: grid; place-items: center; color: var(--on-color); background: var(--accent); flex: none; }
.toggle .txt { flex: 1; }
.toggle b { display: block; }
.toggle span { font-size: 13px; color: var(--muted); }
.switch { position: relative; width: 52px; height: 32px; flex: none; }
.switch input { position: absolute; opacity: 0; inset: 0; margin: 0; cursor: pointer; }
.switch i { position: absolute; inset: 0; border-radius: 999px; background: var(--line); transition: background .2s; pointer-events: none; }
.switch i::after { content: ""; position: absolute; top: 3px; left: 3px; width: 26px; height: 26px; border-radius: 50%;
  background: #fff; box-shadow: 0 1px 3px rgba(0,0,0,.3); transition: transform .2s; }
.switch input:checked + i { background: var(--open); }
.switch input:checked + i::after { transform: translateX(20px); }
.switch input:focus-visible + i { outline: 2px solid var(--accent); outline-offset: 2px; }

/* signal */
.sig-head { display: flex; justify-content: space-between; align-items: baseline; margin-bottom: 12px; }
.sig-val { font-size: 28px; font-weight: 700; letter-spacing: -.02em; font-variant-numeric: tabular-nums; }
.sig-val small { font-size: 14px; color: var(--muted); font-weight: 500; }
.chip { font-size: 12px; font-weight: 600; padding: 4px 10px; border-radius: 999px; color: var(--c);
  background: color-mix(in srgb, var(--c) 14%, transparent); }
.spark { width: 100%; height: 110px; }
.legend { display: flex; gap: 14px; font-size: 12px; color: var(--muted); margin-top: 8px; }
.legend i { display: inline-block; width: 14px; border-top: 2px dashed; vertical-align: middle; margin-right: 5px; }

/* settings */
details summary { list-style: none; display: flex; justify-content: space-between; align-items: center; cursor: pointer; }
details summary::-webkit-details-marker { display: none; }
details summary .icon { transition: transform .2s; color: var(--muted); }
details[open] summary .icon { transform: rotate(180deg); }
.fields { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 16px; }
.fields label { font-size: 13px; color: var(--muted); display: grid; gap: 6px; }
.fields .hint { grid-column: 1 / -1; font-size: 13px; color: var(--muted); margin: 0; }
input[type=number], .cmd input {
  font: inherit; width: 100%; padding: 11px 12px; border-radius: 12px; border: 1px solid var(--line);
  background: var(--raised); color: var(--text); font-variant-numeric: tabular-nums;
}
.btn { font: inherit; font-weight: 600; border: 0; border-radius: 12px; padding: 12px 16px; cursor: pointer;
  background: var(--text); color: var(--bg); }
.btn:active { transform: scale(.97); }
.fields .btn { grid-column: 1 / -1; }
.msg { font-size: 13px; min-height: 18px; margin: 8px 0 0; }

/* call to open */
.call-addr { font: 600 15px/1.4 ui-monospace, "SF Mono", Menlo, monospace; margin: 10px 0 2px; overflow-wrap: anywhere; }
.list { list-style: none; margin: 12px 0 0; padding: 0; display: grid; gap: 8px; }
.list li { display: flex; align-items: center; justify-content: space-between; gap: 10px; background: var(--raised);
  border-radius: 12px; padding: 8px 8px 8px 12px; font-size: 14px; overflow-wrap: anywhere; }
.list li.empty { color: var(--muted); justify-content: flex-start; padding: 10px 12px; }
.small { font: inherit; font-size: 13px; font-weight: 600; border: 0; border-radius: 9px; padding: 7px 11px; cursor: pointer;
  background: var(--card); color: var(--text); flex: none; }
.small.go { background: var(--open); color: var(--on-color); }
.addrow { display: flex; gap: 8px; margin-top: 10px; }
.addrow input { font: inherit; flex: 1; min-width: 0; padding: 10px 12px; border-radius: 12px; border: 1px solid var(--line);
  background: var(--raised); color: var(--text); }

/* network */
.net-head { display: flex; justify-content: space-between; align-items: center; }
.net-main { font-weight: 600; margin: 10px 0 2px; overflow-wrap: anywhere; }
.net-sub { font-size: 13px; color: var(--muted); margin: 0; }
.row { display: flex; align-items: center; gap: 14px; margin-top: 16px; padding-top: 16px; border-top: 1px solid var(--line); cursor: pointer; }
.row .txt { flex: 1; }
.row b { display: block; font-size: 15px; }
.row span { font-size: 13px; color: var(--muted); }
.btn.ghost { width: 100%; margin-top: 14px; background: var(--raised); color: var(--text); border: 1px solid var(--line); }
.note { font-size: 13px; color: var(--muted); background: var(--raised); border-radius: 12px; padding: 10px 12px; margin: 12px 0 0; }

/* console */
.term { background: var(--term-bg); color: var(--term-text); border-radius: 20px; overflow: hidden; display: flex; flex-direction: column;
  height: calc(100dvh - 300px - env(safe-area-inset-bottom)); min-height: 280px; border: 1px solid var(--line); }
.term-bar { display: flex; justify-content: space-between; align-items: center; padding: 10px 14px; border-bottom: 1px solid #21262d;
  font-size: 12px; color: #8b949e; }
.term-bar button { font: inherit; color: #c9d1d9; background: #21262d; border: 0; border-radius: 8px; padding: 4px 10px; cursor: pointer; }
.term pre { flex: 1; margin: 0; padding: 12px 14px; overflow: auto; white-space: pre-wrap; word-break: break-word;
  font: 12.5px/1.55 ui-monospace, "SF Mono", Menlo, Consolas, monospace; -webkit-overflow-scrolling: touch; }
.l-cmd { color: #79c0ff; font-weight: 600; }
.l-door { color: #e3b341; } .l-ble { color: #a5d6ff; } .l-wifi { color: #7ee787; } .l-prox { color: #d2a8ff; }
.l-err { color: #ff7b72; } .l-dim { color: #8b949e; }
.chips { display: flex; gap: 8px; overflow-x: auto; padding-bottom: 2px; scrollbar-width: none; }
.chips::-webkit-scrollbar { display: none; }
.chips button { font: 13px/1 ui-monospace, "SF Mono", Menlo, monospace; white-space: nowrap; padding: 9px 12px; border-radius: 999px;
  border: 1px solid var(--line); background: var(--card); color: var(--text); cursor: pointer; }
.cmd { display: flex; gap: 8px; }
.cmd input { font-family: ui-monospace, "SF Mono", Menlo, monospace; font-size: 15px; }

/* tab bar */
nav { position: fixed; left: 0; right: 0; bottom: 0; display: flex; justify-content: center;
  background: color-mix(in srgb, var(--card) 85%, transparent); backdrop-filter: blur(16px); -webkit-backdrop-filter: blur(16px);
  border-top: 1px solid var(--line); padding: 8px 16px calc(8px + env(safe-area-inset-bottom)); }
nav div { display: grid; grid-template-columns: 1fr 1fr; width: 100%; max-width: 460px; }
nav button { font-family: inherit; font-size: 11px; font-weight: 500; line-height: 1.2; display: flex; flex-direction: column; align-items: center; gap: 4px;
  background: none; border: 0; color: var(--muted); padding: 4px; cursor: pointer; }
nav button[aria-selected="true"] { color: var(--accent); }
</style>
</head>
<body>
<div class="app">
  <header>
    <h1 id="title">Smart Door</h1>
    <span class="pill" id="conn"><i></i><span>Connecting…</span></span>
  </header>

  <!-- ===== Door view ===== -->
  <section class="view" id="v-door">
    <div class="banner" id="pairing" hidden>
      <svg class="icon" viewBox="0 0 24 24"><path d="M7 7l10 10-5 5V2l5 5L7 17"/></svg>
      Pairing mode: pair your phone in nRF Connect
    </div>

    <div class="card hero" id="hero">
      <div class="badge" id="badge">
        <svg class="icon" viewBox="0 0 24 24"><rect x="4" y="11" width="16" height="10" rx="2.5"/><path id="shackle" d="M8 11V7a4 4 0 0 1 8 0v4"/><path d="M12 15.5v2"/></svg>
      </div>
      <div class="state" id="state">—</div>
      <div class="mode" id="mode">&nbsp;</div>
      <div class="parts">
        <div class="part"><div class="k">Bolt</div><div class="v"><span id="boltTxt">—</span><small id="boltDeg"></small></div></div>
        <div class="part"><div class="k">Door</div><div class="v"><span id="doorTxt">—</span><small id="doorDeg"></small></div></div>
      </div>
    </div>

    <div class="actions">
      <button class="action" data-mode="open" style="--c: var(--open)">
        <div class="ic"><svg class="icon" viewBox="0 0 24 24"><rect x="4" y="11" width="16" height="10" rx="2.5"/><path d="M8 11V7a4 4 0 0 1 7.6-1.8"/></svg></div>
        <div><b>Open</b><span>Unlock &amp; open</span></div>
      </button>
      <button class="action" data-mode="close" style="--c: var(--locked)">
        <div class="ic"><svg class="icon" viewBox="0 0 24 24"><rect x="4" y="11" width="16" height="10" rx="2.5"/><path d="M8 11V7a4 4 0 0 1 8 0v4"/></svg></div>
        <div><b>Lock</b><span>Close &amp; lock</span></div>
      </button>
    </div>

    <label class="card toggle">
      <div class="ic"><svg class="icon" viewBox="0 0 24 24"><rect x="7" y="2" width="10" height="20" rx="2.5"/><path d="M11 18h2"/></svg></div>
      <div class="txt"><b>Phone key</b><span id="autoHint">Opens when your phone comes close</span></div>
      <span class="switch"><input type="checkbox" id="auto" role="switch" aria-label="Phone key"><i></i></span>
    </label>

    <div class="card" id="callcard" hidden>
      <div class="net-head"><p class="label">Call to open</p><span class="chip" id="callchip">—</span></div>
      <p class="call-addr" id="calladdr"></p>
      <p class="net-sub">Call this address from an allowed Linphone account. The door declines the call and opens.</p>
      <div class="note" id="lastcall" hidden></div>
      <p class="label" style="margin-top:16px">Allowed callers</p>
      <ul class="list" id="allowed"></ul>
      <form class="addrow" id="allowform">
        <input id="allowwho" placeholder="username or name@domain" autocapitalize="off" autocorrect="off" spellcheck="false">
        <button class="btn">Allow</button>
      </form>
    </div>

    <div class="card">
      <div class="sig-head">
        <div>
          <p class="label">Phone signal</p>
          <div class="sig-val" id="rssi">—</div>
        </div>
        <span class="chip" id="near">—</span>
      </div>
      <svg class="spark" id="spark" viewBox="0 0 300 110" preserveAspectRatio="none" aria-label="Signal history, last minute"></svg>
      <div class="legend"><span><i style="color: var(--open)"></i>unlock</span><span><i style="color: var(--locked)"></i>lock</span><span style="margin-left:auto">last 60 s</span></div>
    </div>

    <details class="card">
      <summary><p class="label">Thresholds</p><svg class="icon" viewBox="0 0 24 24"><path d="M6 9l6 6 6-6"/></svg></summary>
      <form class="fields" id="thr">
        <label>Unlock above (dBm)<input id="tnear" type="number" inputmode="numeric" max="-20" min="-100"></label>
        <label>Lock below (dBm)<input id="tfar" type="number" inputmode="numeric" max="-20" min="-100"></label>
        <p class="hint">Closer to 0 = phone must be closer. Keep 10–15 dB between them.</p>
        <button class="btn">Save thresholds</button>
      </form>
      <p class="msg" id="msg"></p>
    </details>

    <div class="card" id="netcard">
      <div class="net-head"><p class="label">Network</p><span class="chip" id="netchip">—</span></div>
      <p class="net-main" id="netmain">—</p>
      <p class="net-sub" id="netsub"></p>
      <button class="btn ghost" id="retry" hidden>Retry hotspot now</button>
      <p class="note" id="retrynote" hidden></p>
      <label class="row" id="autorow">
        <div class="txt"><b>Auto-retry hotspot</b><span id="autoretryhint">While on its own network</span></div>
        <span class="switch"><input type="checkbox" id="autoretry" role="switch" aria-label="Auto-retry hotspot"><i></i></span>
      </label>
    </div>
  </section>

  <!-- ===== Console view ===== -->
  <section class="view" id="v-console" hidden>
    <div class="term">
      <div class="term-bar"><span>Serial output</span><button id="clear">Clear</button></div>
      <pre id="log"></pre>
    </div>
    <div class="chips">
      <button data-cmd="status">status</button>
      <button data-cmd="rssi">rssi</button>
      <button data-cmd="wifi">wifi</button>
      <button data-cmd="wifi retry">wifi retry</button>
      <button data-cmd="lock 90">lock 90</button>
      <button data-cmd="lock 0">lock 0</button>
      <button data-cmd="door 90">door 90</button>
      <button data-cmd="door 0">door 0</button>
      <button data-cmd="call">call</button>
      <button data-cmd="pair">pair</button>
      <button data-cmd="help">help</button>
    </div>
    <form class="cmd" id="cmdform">
      <input id="cmd" autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false" placeholder="Type a command…" enterkeyhint="send">
      <button class="btn">Send</button>
    </form>
  </section>
</div>

<nav><div role="tablist">
  <button role="tab" data-view="door" aria-selected="true">
    <svg class="icon" viewBox="0 0 24 24"><path d="M5 21V4a1 1 0 0 1 1-1h12a1 1 0 0 1 1 1v17M3 21h18M15 12h.01"/></svg>Door
  </button>
  <button role="tab" data-view="console" aria-selected="false">
    <svg class="icon" viewBox="0 0 24 24"><path d="M4 17l6-5-6-5M12 19h8"/></svg>Console
  </button>
</div></nav>

<script>
const $ = (id) => document.getElementById(id);
const STATES = {
  LOCKED:    { label: 'Locked',     color: '--locked', bolt: 'Locked',   door: 'Closed' },
  UNLOCKING: { label: 'Unlocking',  color: '--moving', bolt: 'Moving',   door: 'Closed', moving: true },
  OPENING:   { label: 'Opening',    color: '--moving', bolt: 'Unlocked', door: 'Moving', moving: true },
  OPEN:      { label: 'Open',       color: '--open',   bolt: 'Unlocked', door: 'Open' },
  CLOSING:   { label: 'Closing',    color: '--moving', bolt: 'Unlocked', door: 'Moving', moving: true },
  LOCKING:   { label: 'Locking',    color: '--moving', bolt: 'Moving',   door: 'Closed', moving: true },
  RESETTING: { label: 'Resetting',  color: '--moving', bolt: 'Moving',   door: '—',      moving: true },
};
const MODES = { auto: 'Following your phone', 'force open': 'Held open', 'force closed': 'Held locked' };
const MODE_KEYS = { auto: 'auto', 'force open': 'open', 'force closed': 'close' };
let last = null;
let thresholdsLoaded = false;
const samples = [];  // one RSSI sample per status poll (null = not detected)

// ---------- Door view ----------
function render(s) {
  last = s;
  const st = STATES[s.state] || { label: s.state, color: '--muted', bolt: '—', door: '—' };
  const color = s.manual ? '--manual' : st.color;
  $('hero').style.setProperty('--c', `var(${color})`);
  $('badge').classList.toggle('moving', !!st.moving);
  $('state').textContent = s.manual ? 'Servo test' : st.label;
  $('mode').textContent = s.manual ? 'Controlled from the console' : MODES[s.mode];
  const unlocked = !['LOCKED', 'LOCKING'].includes(s.state);
  $('shackle').setAttribute('d', unlocked ? 'M8 11V7a4 4 0 0 1 7.6-1.8' : 'M8 11V7a4 4 0 0 1 8 0v4');
  $('boltTxt').textContent = s.manual ? 'Manual' : st.bolt;
  $('doorTxt').textContent = s.manual ? 'Manual' : st.door;
  $('boltDeg').textContent = s.lockAngle + '°';
  $('doorDeg').textContent = s.doorAngle + '°';

  const forced = !s.manual && MODE_KEYS[s.mode];
  document.querySelectorAll('[data-mode]').forEach((b) => b.setAttribute('aria-pressed', forced === b.dataset.mode));
  $('auto').checked = !s.manual && s.mode === 'auto';
  $('autoHint').textContent = s.phones ? 'Opens when your phone comes close' : 'No phone paired yet';

  const detected = s.rssi !== null;
  $('rssi').innerHTML = detected ? `${s.rssi} <small>dBm</small>` : '—';
  const chip = $('near');
  chip.textContent = !detected ? 'Not detected' : s.phoneNear ? 'Near' : 'Far';
  chip.style.setProperty('--c', `var(${!detected ? '--muted' : s.phoneNear ? '--open' : '--accent'})`);
  samples.push(detected ? s.rssi : null);
  if (samples.length > 60) samples.shift();
  drawSpark(s.near, s.far);

  if (!thresholdsLoaded) { $('tnear').value = s.near; $('tfar').value = s.far; thresholdsLoaded = true; }
  $('pairing').hidden = !s.pairing;
  if (s.wifi) renderWifi(s.wifi);
  if (s.call) renderCall(s.call);
}

function esc(t) { const d = document.createElement('div'); d.textContent = t; return d.innerHTML; }

let allowedKey = '';
function renderCall(c) {
  $('callcard').hidden = !c.enabled;
  if (!c.enabled) return;
  const ready = c.registered;
  $('callchip').textContent = ready ? 'Ready' : 'Offline';
  $('callchip').style.setProperty('--c', `var(${ready ? '--open' : '--muted'})`);
  $('calladdr').textContent = 'sip:' + c.address;

  const last = $('lastcall');
  last.hidden = !c.lastCaller;
  if (c.lastCaller) {
    last.innerHTML = c.lastAllowed
      ? `Last call: <b>${esc(c.lastCaller)}</b>, allowed`
      : `Last call: <b>${esc(c.lastCaller)}</b>, not allowed <button class="small go" data-allow="${esc(c.lastCaller)}">Allow</button>`;
  }

  // Only rebuild the list when it changed, so buttons don't flicker every second.
  const key = c.allowed.join('\n');
  if (key === allowedKey) return;
  allowedKey = key;
  $('allowed').innerHTML = c.allowed.length
    ? c.allowed.map((w) => `<li><span>${esc(w)}</span><button class="small" data-remove="${esc(w)}">Remove</button></li>`).join('')
    : '<li class="empty">Nobody yet. Call the door once, then tap Allow.</li>';
}

function renderWifi(w) {
  const NET = {
    hotspot:    ['Hotspot', '--open', `Connected to “${w.ssid}”`, `http://${w.ip} · smartdoor.local`],
    connecting: ['Connecting', '--moving', `Joining “${w.ssid}”…`, 'Falls back to its own network after 20 s'],
    own:        ['Own network', '--accent', `Own WiFi “${w.ownSsid}”`, `http://${w.ip}`],
  };
  const [chip, color, main, sub] = NET[w.net] || [w.net, '--muted', '', ''];
  $('netchip').textContent = chip;
  $('netchip').style.setProperty('--c', `var(${color})`);
  $('netmain').textContent = w.ssid ? main : 'No hotspot configured';
  $('netsub').textContent = sub;
  $('retry').hidden = !w.ssid || w.net === 'hotspot';
  if (w.net === 'hotspot') $('retrynote').hidden = true;
  $('autorow').hidden = !w.ssid;
  $('autoretry').checked = w.autoRetry;
  $('autoretryhint').textContent = `Looks for “${w.ssid}” every 30 s while on its own network`;
}

function drawSpark(near, far) {
  const W = 300, H = 110, MIN = -100, MAX = -25;
  const y = (v) => H - 6 - (Math.min(MAX, Math.max(MIN, v)) - MIN) / (MAX - MIN) * (H - 12);
  const x = (i) => (i / 59) * W;
  let d = '', pen = false;
  samples.forEach((v, i) => {
    const xi = x(i + 60 - samples.length);
    if (v === null) { pen = false; return; }
    d += `${pen ? 'L' : 'M'}${xi.toFixed(1)},${y(v).toFixed(1)}`;
    pen = true;
  });
  $('spark').innerHTML = `
    <rect x="0" y="${y(near)}" width="${W}" height="${y(far) - y(near)}" fill="var(--moving)" opacity=".08"/>
    <line x1="0" x2="${W}" y1="${y(near)}" y2="${y(near)}" stroke="var(--open)" stroke-width="1.5" stroke-dasharray="4 4" vector-effect="non-scaling-stroke"/>
    <line x1="0" x2="${W}" y1="${y(far)}" y2="${y(far)}" stroke="var(--locked)" stroke-width="1.5" stroke-dasharray="4 4" vector-effect="non-scaling-stroke"/>
    <path d="${d}" fill="none" stroke="var(--accent)" stroke-width="2.5" stroke-linejoin="round" stroke-linecap="round" vector-effect="non-scaling-stroke"/>`;
}

function setOnline(ok) {
  $('conn').classList.toggle('off', !ok);
  $('conn').querySelector('span').textContent = ok ? 'Connected' : 'Offline';
}

async function refresh() {
  try {
    const r = await fetch('/api/status', { cache: 'no-store' });
    render(await r.json());
    setOnline(true);
  } catch (e) { setOnline(false); }
}

async function post(url, body) {
  const r = await fetch(url, { method: 'POST', body: new URLSearchParams(body) });
  if (!r.ok) throw new Error(await r.text());
  return r.status === 204 ? null : r.json();
}

async function setMode(m) {
  try { render(await post('/api/mode', { m })); } catch (e) { setOnline(false); }
}

document.querySelectorAll('[data-mode]').forEach((b) => b.addEventListener('click', async () => {
  b.disabled = true;
  await setMode(b.dataset.mode);
  b.disabled = false;
}));

// Turning the phone key off keeps the door where it is.
$('auto').addEventListener('change', (e) =>
  setMode(e.target.checked ? 'auto' : (last && ['OPEN', 'OPENING'].includes(last.state) ? 'open' : 'close')));

$('thr').addEventListener('submit', async (e) => {
  e.preventDefault();
  const msg = $('msg');
  try {
    render(await post('/api/thresholds', { near: $('tnear').value, far: $('tfar').value }));
    msg.style.color = 'var(--open)'; msg.textContent = 'Saved on the door';
  } catch (err) {
    msg.style.color = 'var(--locked)'; msg.textContent = err.message;
  }
});

$('retry').addEventListener('click', async () => {
  const onOwn = last && last.wifi && last.wifi.net === 'own';
  $('retry').disabled = true;
  try { await post('/api/wifi', { action: 'retry' }); } catch (e) { /* connection drops on purpose */ }
  const note = $('retrynote');
  note.hidden = false;
  note.textContent = onOwn
    ? `The door is leaving its own network to join “${last.wifi.ssid}”. Connect this phone to that hotspot, then open smartdoor.local.`
    : 'Retrying…';
  setTimeout(() => { $('retry').disabled = false; note.hidden = true; }, 20000);
});

$('autoretry').addEventListener('change', async (e) => {
  try { render(await post('/api/wifi', { autoRetry: e.target.checked ? '1' : '0' })); } catch (err) { setOnline(false); }
});

async function callAction(action, who) {
  try { render(await post('/api/call', { action, who })); } catch (e) { setOnline(false); }
}
document.addEventListener('click', (e) => {
  const allow = e.target.closest('[data-allow]');
  const remove = e.target.closest('[data-remove]');
  if (allow) callAction('allow', allow.dataset.allow);
  if (remove) callAction('remove', remove.dataset.remove);
});
$('allowform').addEventListener('submit', (e) => {
  e.preventDefault();
  if ($('allowwho').value.trim()) callAction('allow', $('allowwho').value.trim());
  $('allowwho').value = '';
});

// ---------- Console view ----------
let logPos = 0, logTimer = null;
const logEl = $('log');
const cls = (line) =>
  line.startsWith('> ') ? 'l-cmd' : /error|warning|failed/i.test(line) ? 'l-err' :
  line.startsWith('[door]') ? 'l-door' : line.startsWith('[ble]') ? 'l-ble' :
  line.startsWith('[wifi]') ? 'l-wifi' : line.startsWith('[prox]') ? 'l-prox' :
  /^(phone\d|scan:)/.test(line) ? 'l-dim' : '';

function appendLog(text) {
  const atBottom = logEl.scrollHeight - logEl.scrollTop - logEl.clientHeight < 40;
  const frag = document.createDocumentFragment();
  text.split('\n').forEach((line, i, all) => {
    if (i === all.length - 1 && line === '') return;
    const span = document.createElement('span');
    span.className = cls(line);
    span.textContent = line + (i < all.length - 1 ? '\n' : '');
    frag.appendChild(span);
  });
  logEl.appendChild(frag);
  while (logEl.childNodes.length > 1500) logEl.removeChild(logEl.firstChild);
  if (atBottom) logEl.scrollTop = logEl.scrollHeight;
}

async function pollLog() {
  try {
    const r = await fetch('/api/log?since=' + logPos, { cache: 'no-store' });
    const next = parseInt(r.headers.get('X-Next') || '0', 10);
    if (next < logPos) appendLog('\n--- door restarted ---\n');
    logPos = next;
    const text = await r.text();
    if (text) appendLog(text);
  } catch (e) { setOnline(false); }
}

const cmdHistory = [];
let histIdx = 0;
async function send(cmd) {
  cmd = cmd.trim();
  if (!cmd) return;
  cmdHistory.push(cmd); histIdx = cmdHistory.length;
  try { await post('/api/cmd', { c: cmd }); } catch (e) { appendLog(`! could not send "${cmd}"\n`); }
  setTimeout(pollLog, 150);
}

$('cmdform').addEventListener('submit', (e) => { e.preventDefault(); send($('cmd').value); $('cmd').value = ''; });
$('cmd').addEventListener('keydown', (e) => {
  if (e.key !== 'ArrowUp' && e.key !== 'ArrowDown') return;
  e.preventDefault();
  histIdx = Math.max(0, Math.min(cmdHistory.length, histIdx + (e.key === 'ArrowUp' ? -1 : 1)));
  $('cmd').value = cmdHistory[histIdx] || '';
});
document.querySelectorAll('[data-cmd]').forEach((b) => b.addEventListener('click', () => send(b.dataset.cmd)));
$('clear').addEventListener('click', () => { logEl.textContent = ''; });

// ---------- Tabs ----------
function show(view) {
  document.querySelectorAll('[data-view]').forEach((b) => b.setAttribute('aria-selected', b.dataset.view === view));
  $('v-door').hidden = view !== 'door';
  $('v-console').hidden = view !== 'console';
  $('title').textContent = view === 'console' ? 'Console' : 'Smart Door';
  clearInterval(logTimer);
  if (view === 'console') { pollLog(); logTimer = setInterval(pollLog, 600); }
  history.replaceState(null, '', '#' + view);
}
document.querySelectorAll('[data-view]').forEach((b) => b.addEventListener('click', () => show(b.dataset.view)));

show(location.hash === '#console' ? 'console' : 'door');
refresh();
setInterval(refresh, 1000);
</script>
</body>
</html>
)html";
