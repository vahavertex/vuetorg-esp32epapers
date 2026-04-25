#include "web_server.h"
#include <WebServer.h>

// ── Embedded HTML UI (stored in flash) ───────────────────────────
static const char WEB_UI[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ePaper</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:monospace;background:#0f0f0f;color:#d0d0d0;padding:12px;max-width:600px;margin:0 auto}
h1{color:#4fc3f7;margin-bottom:12px;font-size:1.3em;letter-spacing:1px}
h2{color:#81c784;font-size:.85em;margin-bottom:8px;text-transform:uppercase;letter-spacing:1px}
.card{background:#1a1a1a;border:1px solid #2a2a2a;border-radius:6px;padding:12px;margin-bottom:10px}
textarea,select{width:100%;background:#222;color:#e0e0e0;border:1px solid #3a3a3a;border-radius:4px;padding:8px;font-family:monospace;font-size:13px}
textarea{height:72px;resize:vertical}
input[type=range]{width:100%;accent-color:#4fc3f7}
input[type=checkbox]{accent-color:#4fc3f7;width:14px;height:14px;cursor:pointer;vertical-align:middle}
.btn{padding:7px 13px;border:none;border-radius:4px;cursor:pointer;font-family:monospace;font-size:12px;background:#0277bd;color:#fff;margin:2px 2px 0 0}
.btn:hover{filter:brightness(1.2)}
.r{background:#7f0000}.g{background:#1b5e20}
.dot{width:8px;height:8px;border-radius:50%;display:inline-block;margin-right:6px}
.on{background:#4caf50}.off{background:#f44336}
#log{height:80px;overflow-y:auto;background:#080808;border:1px solid #1a1a1a;border-radius:3px;padding:6px;font-size:10px;color:#555}
.li{color:#81c784}.lo{color:#4fc3f7}.le{color:#ef5350}
.g2{display:grid;grid-template-columns:1fr 1fr;gap:10px}
lbl{font-size:11px;color:#666;display:block;margin-bottom:3px}
.sv{color:#4fc3f7;font-size:11px}
.cb{display:flex;align-items:center;gap:5px;font-size:12px;cursor:pointer;margin:3px 10px 3px 0;display:inline-flex}
.scrbar{display:flex;gap:6px;margin-bottom:8px}
.scr{flex:1;padding:6px 4px;border:1px solid #333;border-radius:4px;background:#222;color:#aaa;font-family:monospace;font-size:12px;cursor:pointer;text-align:center;transition:.15s}
.scr.on{border-color:#4fc3f7;background:#0d2a3a;color:#4fc3f7;font-weight:bold}
</style>
</head>
<body>
<h1>&#x25A4; ePaper Control</h1>

<div class="card">
  <div style="display:flex;align-items:center;gap:8px">
    <span class="dot off" id="dot"></span>
    <span id="wsl" style="font-size:12px">Подключение...</span>
    <span id="tm" style="margin-left:auto;font-size:11px;color:#555"></span>
  </div>
  <div id="up" style="font-size:10px;color:#444;margin-top:3px;padding-left:14px"></div>
</div>

<div class="card">
  <h2>Экран</h2>
  <div class="scrbar" id="scrbar">
    <div class="scr on" onclick="selScr(0)">Экран 1</div>
    <div class="scr"    onclick="selScr(1)">Экран 2</div>
    <div class="scr"    onclick="selScr(2)">Экран 3</div>
    <div class="scr"    onclick="selScr(-1)">Оба</div>
  </div>
  <lbl>Текст (поддерживается кириллица и перенос строк)</lbl>
  <textarea id="txt" placeholder="Введите текст...&#10;Можно несколько строк"></textarea>
  <div style="margin-top:7px">
    <button class="btn g" onclick="sendText()">Отправить</button>
    <button class="btn r" onclick="doCmd('clear')">Очистить</button>
    <button class="btn"   onclick="doCmd('refresh')">Обновить</button>
  </div>
</div>

<div class="card">
  <h2>Настройки отображения</h2>
  <div class="g2">
    <div>
      <lbl>Шрифт</lbl>
      <select id="font">
        <option value="f6x10" selected>6×10 (компактный)</option>
        <option value="f8x13">8×13 (читаемый)</option>
        <option value="fhelv10">Helvetica 10</option>
        <option value="fhelv14">Helvetica 14</option>
      </select>
    </div>
    <div>
      <lbl>X: <span class="sv" id="xv">2</span> px</lbl>
      <input type="range" id="xPos" min="0" max="200" value="2"
             oninput="document.getElementById('xv').textContent=this.value">
    </div>
    <div>
      <lbl>Y (baseline): <span class="sv" id="yv">12</span> px</lbl>
      <input type="range" id="yStart" min="8" max="115" value="12"
             oninput="document.getElementById('yv').textContent=this.value">
    </div>
    <div>
      <lbl>Интервал строк: <span class="sv" id="lhv">13</span> px</lbl>
      <input type="range" id="lineH" min="8" max="40" value="13"
             oninput="document.getElementById('lhv').textContent=this.value">
    </div>
  </div>
  <div style="margin-top:8px">
    <label class="cb"><input type="checkbox" id="center"> По центру</label>
    <label class="cb"><input type="checkbox" id="wrap" checked> Перенос</label>
    <label class="cb"><input type="checkbox" id="partial" checked> Частичное обновление</label>
  </div>
  <button class="btn" style="margin-top:8px" onclick="sendCfg()">Применить</button>
</div>

<div class="card">
  <h2>Лог</h2>
  <div id="log"></div>
</div>

<script>
var ws, rt, scr = 0;

function selScr(n) {
  scr = n;
  document.querySelectorAll('.scr').forEach(function(el, i) {
    el.className = 'scr' + ([0,1,2,-1][i]===n ? ' on' : '');
  });
}

function log(m, c) {
  var d = document.getElementById('log');
  var el = document.createElement('div');
  if (c) el.className = c;
  el.textContent = new Date().toLocaleTimeString() + ' ' + m;
  d.appendChild(el);
  while (d.children.length > 80) d.removeChild(d.firstChild);
  d.scrollTop = d.scrollHeight;
}

function setConn(on) {
  document.getElementById('dot').className = 'dot ' + (on ? 'on' : 'off');
  document.getElementById('wsl').textContent = on ? 'Подключено' : 'Нет связи';
}

function conn() {
  clearTimeout(rt);
  ws = new WebSocket('ws://' + location.hostname + ':81/');
  ws.onopen    = function() { setConn(true);  log('WebSocket подключён', 'li'); };
  ws.onclose   = function() { setConn(false); log('Отключён', 'le'); rt = setTimeout(conn, 3000); };
  ws.onerror   = function() { log('Ошибка WS', 'le'); };
  ws.onmessage = function(e) {
    try {
      var d = JSON.parse(e.data);
      if (d.time) document.getElementById('tm').textContent = d.time;
      if (d.uptime !== undefined) {
        var s = d.uptime, h = s/3600|0, m = (s%3600)/60|0, ss = s%60;
        document.getElementById('up').textContent =
          'Uptime: ' + h + 'ч ' + m + 'м ' + ss + 'с   IP: ' + (d.ip||'');
      }
    } catch(x) {}
    log('\u2190 ' + e.data, 'li');
  };
}

function send(o) {
  if (!ws || ws.readyState !== 1) { log('Нет подключения', 'le'); return; }
  var m = JSON.stringify(o);
  ws.send(m);
  log('\u2192 ' + m, 'lo');
}

function sendText() {
  var t = document.getElementById('txt').value;
  if (t.trim()) send({ cmd: 'text', text: t, screen: scr });
}

function doCmd(c) { send({ cmd: c, screen: scr }); }

function sendCfg() {
  send({
    cmd:     'config',
    screen:  scr,
    font:    document.getElementById('font').value,
    xPos:    +document.getElementById('xPos').value,
    yStart:  +document.getElementById('yStart').value,
    lineH:   +document.getElementById('lineH').value,
    center:  document.getElementById('center').checked,
    wrap:    document.getElementById('wrap').checked,
    partial: document.getElementById('partial').checked
  });
}

conn();
</script>
</body>
</html>
)rawliteral";

static WebServer* httpServer = nullptr;

void initWebServer(uint16_t port) {
  httpServer = new WebServer(port);
  httpServer->on("/", []() {
    httpServer->send_P(200, "text/html", WEB_UI);
  });
  httpServer->onNotFound([]() {
    httpServer->send(404, "text/plain", "Not found");
  });
  httpServer->begin();
  Serial.printf("[HTTP] Web server on port %u\n", port);
}

void loopWebServer() {
  if (httpServer) httpServer->handleClient();
}
