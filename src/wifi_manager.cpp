#include "wifi_manager.h"

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ArduinoJson.h>

#include "config.h"

static volatile bool wifiConnected = false;

// --- Состояние config-портала ---
static WebServer*   portalServer = nullptr;
static DNSServer    dnsServer;
static String       apSsid;
static String       pendingSsid;
static String       pendingPass;
static volatile bool pendingConnect = false;
static String       connectStatus = "idle";   // idle | connecting | success | failed

static void WiFiEvent(WiFiEvent_t event) {
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            Serial.printf("[WiFi] Got IP %s\n", WiFi.localIP().toString().c_str());
            wifiConnected = true;
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            Serial.println("[WiFi] Disconnected");
            wifiConnected = false;
            break;
        default:
            break;
    }
}

bool connectWiFi(const String& ssid, const String& password) {
    Serial.printf("[WiFi] Connecting to %s", ssid.c_str());
    char* copy = strdup(ssid.c_str());
    WiFi.begin(copy, password.c_str());
    free(copy);

    for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) {
        delay(500);
        Serial.print('.');
        yield();
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        wifiConnected = true;
        Serial.printf("[WiFi] Connected. IP: %s\n", WiFi.localIP().toString().c_str());
        return true;
    }

    Serial.println("[WiFi] Failed.");
    return false;
}

bool wifiInit() {
    WiFi.onEvent(WiFiEvent);

    WiFiCredentials creds = loadWiFiConfig();
    WiFi.mode(WIFI_STA);

    if (creds.ssid.length() > 0) {
        Serial.printf("[WiFi] Trying saved SSID '%s'\n", creds.ssid.c_str());
        WiFi.begin(creds.ssid.c_str(), creds.password.c_str());

        unsigned long start = millis();
        while (millis() - start < WIFI_TIMEOUT_MS) {
            if (wifiConnected || WiFi.status() == WL_CONNECTED) return true;
            delay(100);
        }
        Serial.println("[WiFi] Saved credentials failed");

        // Останавливаем фоновые попытки переподключения перед запуском портала
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(true);
        delay(100);
    }

    return false;
}

bool isWiFiConnected() {
    return WiFi.status() == WL_CONNECTED;
}

String getLocalIP() {
    return WiFi.localIP().toString();
}

void wifiReconnect() {
    if (!wifiConnected && WiFi.status() != WL_CONNECTED) {
        Serial.println("[WiFi] Reconnecting...");
        WiFi.reconnect();
    }
}

// ==========================================================================
//  CONFIG PORTAL (SoftAP + captive web UI, Material Design 3)
// ==========================================================================

// SSID точки доступа: "VueTorg XXXX", где XXXX выводится из MAC чипа,
// поэтому он стабилен между перезагрузками и уникален для устройства.
String wifiApSsid() {
    if (apSsid.length() == 0) {
        uint16_t id = (uint16_t)(ESP.getEfuseMac() & 0xFFFF);
        char buf[40];
        snprintf(buf, sizeof(buf), "%s %04u", AP_SSID_PREFIX, id % 10000);
        apSsid = String(buf);
    }
    return apSsid;
}

// Самодостаточная страница (точка доступа без интернета — никаких CDN).
// CSS вручную реализует токены и компоненты Material Design 3.
static const char PORTAL_HTML[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>VueTorg - Wi-Fi setup</title>
<style>
  :root{
    --primary:#006a60; --on-primary:#fff;
    --primary-container:#9ff2e4; --on-primary-container:#00201c;
    --bg:#f4fbf8; --surface:#f4fbf8; --surface-container:#e6efeb;
    --surface-container-high:#e0eae6; --on-surface:#161d1b;
    --on-surface-variant:#3f4946; --outline:#6f7976; --outline-variant:#bec9c5;
    --error:#ba1a1a; --success:#006e1c;
    --r-xl:28px; --r-l:20px; --r-m:14px; --r-full:999px;
  }
  @media (prefers-color-scheme: dark){
    :root{
      --primary:#53dbc9; --on-primary:#00382f;
      --primary-container:#005047; --on-primary-container:#74f8e5;
      --bg:#0e1513; --surface:#0e1513; --surface-container:#1b211f;
      --surface-container-high:#252b29; --on-surface:#dde4e1;
      --on-surface-variant:#bec9c5; --outline:#899390; --outline-variant:#3f4946;
      --error:#ffb4ab; --success:#7cdb87;
    }
  }
  *{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
  body{
    margin:0;min-height:100dvh;background:var(--bg);color:var(--on-surface);
    font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;
    line-height:1.45;
  }
  .appbar{
    position:sticky;top:0;z-index:5;display:flex;align-items:center;gap:14px;
    padding:18px 20px;background:var(--surface);
  }
  .logo{
    width:42px;height:42px;border-radius:var(--r-full);flex:0 0 auto;
    display:grid;place-items:center;background:var(--primary-container);
    color:var(--on-primary-container);
  }
  .appbar h2{margin:0;font-size:1.15rem;font-weight:600;letter-spacing:.1px}
  .appbar small{display:block;color:var(--on-surface-variant);font-size:.78rem;font-weight:400}
  main{max-width:560px;margin:0 auto;padding:8px 16px 48px}
  .hero{padding:14px 8px 22px}
  .hero h1{margin:0 0 6px;font-size:1.7rem;font-weight:600;letter-spacing:-.2px}
  .hero p{margin:0;color:var(--on-surface-variant);font-size:.95rem}
  .card{
    background:var(--surface-container);border-radius:var(--r-xl);
    padding:8px;margin-bottom:18px;overflow:hidden;
  }
  .card-head{
    display:flex;align-items:center;justify-content:space-between;
    padding:12px 12px 8px;
  }
  .card-head .t{font-size:.82rem;font-weight:600;letter-spacing:.6px;
    text-transform:uppercase;color:var(--on-surface-variant)}
  .icon-btn{
    border:0;background:transparent;color:var(--on-surface-variant);
    width:40px;height:40px;border-radius:var(--r-full);cursor:pointer;
    display:grid;place-items:center;transition:background .15s;
  }
  .icon-btn:hover{background:var(--surface-container-high)}
  .icon-btn:active{background:var(--outline-variant)}
  .icon-btn.spin svg{animation:rot .8s linear infinite}
  @keyframes rot{to{transform:rotate(360deg)}}
  .list{display:flex;flex-direction:column}
  .item{
    display:flex;align-items:center;gap:16px;width:100%;border:0;cursor:pointer;
    background:transparent;color:inherit;text-align:left;font:inherit;
    padding:14px 12px;border-radius:var(--r-m);transition:background .15s;
  }
  .item:hover{background:var(--surface-container-high)}
  .item:active{background:var(--outline-variant)}
  .item.sel{background:var(--primary-container);color:var(--on-primary-container)}
  .item .ssid{flex:1;font-size:1rem;font-weight:500;overflow:hidden;
    text-overflow:ellipsis;white-space:nowrap}
  .item .meta{display:flex;align-items:center;gap:10px;color:var(--on-surface-variant)}
  .item.sel .meta{color:var(--on-primary-container)}
  .bars{display:flex;align-items:flex-end;gap:2px;height:18px;width:20px}
  .bars i{flex:1;background:currentColor;border-radius:1px;opacity:.25}
  .bars i.on{opacity:1}
  .bars i:nth-child(1){height:30%}
  .bars i:nth-child(2){height:55%}
  .bars i:nth-child(3){height:78%}
  .bars i:nth-child(4){height:100%}
  .empty,.scanning{padding:26px 12px;text-align:center;color:var(--on-surface-variant);font-size:.92rem}
  .scanning{display:flex;align-items:center;justify-content:center;gap:12px}
  .spinner{width:20px;height:20px;border-radius:50%;border:3px solid var(--outline-variant);
    border-top-color:var(--primary);animation:rot .8s linear infinite}
  .text-btn{
    display:flex;align-items:center;gap:8px;margin:4px auto 6px;border:0;cursor:pointer;
    background:transparent;color:var(--primary);font:inherit;font-weight:600;
    padding:10px 16px;border-radius:var(--r-full);
  }
  .text-btn:hover{background:var(--surface-container-high)}
  .field{position:relative;margin:6px 4px 14px}
  .field input{
    width:100%;padding:24px 48px 8px 16px;border:0;outline:0;font:inherit;
    color:var(--on-surface);background:var(--surface-container-high);
    border-radius:var(--r-m) var(--r-m) 0 0;border-bottom:2px solid var(--outline);
    transition:border-color .15s;
  }
  .field input:focus{border-bottom-color:var(--primary)}
  .field label{
    position:absolute;left:16px;top:16px;color:var(--on-surface-variant);
    font-size:1rem;pointer-events:none;transition:.15s;
  }
  .field input:focus+label,.field input:not(:placeholder-shown)+label{
    top:8px;font-size:.72rem;color:var(--primary)}
  .field .eye{position:absolute;right:6px;top:8px}
  .selchip{
    display:flex;align-items:center;gap:10px;margin:6px 4px 4px;padding:10px 14px;
    border-radius:var(--r-full);background:var(--primary-container);
    color:var(--on-primary-container);font-weight:600;font-size:.92rem;
  }
  .filled{
    width:100%;border:0;cursor:pointer;font:inherit;font-weight:600;font-size:1rem;
    color:var(--on-primary);background:var(--primary);padding:16px;
    border-radius:var(--r-full);margin:8px 0 4px;transition:filter .15s,opacity .15s;
  }
  .filled:hover{filter:brightness(1.08)}
  .filled:active{filter:brightness(.94)}
  .filled:disabled{opacity:.5;cursor:default;filter:none}
  .hidden{display:none!important}
  .snack{
    position:fixed;left:50%;bottom:24px;transform:translate(-50%,140%);
    max-width:90vw;background:var(--surface-container-high);color:var(--on-surface);
    padding:14px 20px;border-radius:var(--r-m);font-size:.92rem;
    box-shadow:0 6px 20px rgba(0,0,0,.28);transition:transform .3s;z-index:20;
    display:flex;align-items:center;gap:10px;
  }
  .snack.show{transform:translate(-50%,0)}
  .snack.err{color:var(--error)} .snack.ok{color:var(--success)}
</style>
</head>
<body>
  <header class="appbar">
    <span class="logo">
      <svg width="22" height="22" viewBox="0 0 24 24" fill="currentColor"><path d="M12 21l11-13a16 16 0 0 0-22 0l11 13z" opacity=".25"/><path d="M12 21l5.5-6.5a8.5 8.5 0 0 0-11 0L12 21z"/></svg>
    </span>
    <div><h2>VueTorg setup<small id="ap"></small></h2></div>
  </header>

  <main>
    <section class="hero">
      <h1>Connect your device</h1>
      <p>Pick the Wi-Fi network your display should join, then enter its password.</p>
    </section>

    <section class="card">
      <div class="card-head">
        <span class="t">Available networks</span>
        <button id="refresh" class="icon-btn" aria-label="Rescan">
          <svg width="22" height="22" viewBox="0 0 24 24" fill="currentColor"><path d="M12 6V3L8 7l4 4V8a4 4 0 1 1-4 4H6a6 6 0 1 0 6-6z"/></svg>
        </button>
      </div>
      <div id="scanning" class="scanning"><span class="spinner"></span>Scanning…</div>
      <div id="list" class="list"></div>
      <button id="other" class="text-btn">
        <svg width="20" height="20" viewBox="0 0 24 24" fill="currentColor"><path d="M11 11V5h2v6h6v2h-6v6h-2v-6H5v-2z"/></svg>
        Other network
      </button>
    </section>

    <section id="form" class="card hidden" style="padding:14px">
      <div id="selchip" class="selchip hidden"></div>
      <div id="ssidField" class="field hidden">
        <input id="ssid" autocomplete="off" placeholder=" ">
        <label for="ssid">Network name (SSID)</label>
      </div>
      <div class="field">
        <input id="pass" type="password" autocomplete="off" placeholder=" ">
        <label for="pass">Password</label>
        <button id="eye" class="icon-btn eye" aria-label="Show password">
          <svg width="22" height="22" viewBox="0 0 24 24" fill="currentColor"><path d="M12 5c-5 0-9 4.5-10 7 1 2.5 5 7 10 7s9-4.5 10-7c-1-2.5-5-7-10-7zm0 11a4 4 0 1 1 0-8 4 4 0 0 1 0 8zm0-2a2 2 0 1 0 0-4 2 2 0 0 0 0 4z"/></svg>
        </button>
      </div>
      <button id="connect" class="filled">Connect</button>
    </section>
  </main>

  <div id="snack" class="snack"></div>

<script>
  var $=function(id){return document.getElementById(id)};
  var selected=null, secure=true, manual=false, snackT;
  $('ap').textContent=' - '+location.hostname;

  function esc(s){return s.replace(/[&<>"']/g,function(c){
    return {'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
  function lvl(r){return r>=-55?4:r>=-65?3:r>=-72?2:1;}
  function bars(l){var s='<div class="bars">';for(var i=1;i<=4;i++)
    s+='<i class="'+(i<=l?'on':'')+'"></i>';return s+'</div>';}
  var LOCK='<svg width="18" height="18" viewBox="0 0 24 24" fill="currentColor"><path d="M12 1a5 5 0 0 0-5 5v3H6a2 2 0 0 0-2 2v9a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-9a2 2 0 0 0-2-2h-1V6a5 5 0 0 0-5-5zm-3 8V6a3 3 0 1 1 6 0v3H9z"/></svg>';

  function snack(msg,kind){
    var s=$('snack');s.className='snack show'+(kind?' '+kind:'');s.textContent=msg;
    clearTimeout(snackT);if(kind!=='ok')snackT=setTimeout(function(){s.classList.remove('show')},4000);
  }

  function scan(){
    var btn=$('refresh');btn.classList.add('spin');
    $('scanning').classList.remove('hidden');$('list').innerHTML='';
    fetch('/scan').then(function(r){return r.json()}).then(function(nets){
      var map={};
      nets.forEach(function(n){if(!n.ssid)return;var e=map[n.ssid];
        if(!e||n.rssi>e.rssi)map[n.ssid]=n;});
      var arr=Object.keys(map).map(function(k){return map[k]}).sort(function(a,b){return b.rssi-a.rssi});
      render(arr);
    }).catch(function(){snack('Scan failed','err');})
      .then(function(){$('scanning').classList.add('hidden');btn.classList.remove('spin');});
  }

  function render(arr){
    var list=$('list');list.innerHTML='';
    if(!arr.length){list.innerHTML='<div class="empty">No networks found. Tap refresh to try again.</div>';return;}
    arr.forEach(function(n){
      var b=document.createElement('button');b.className='item';
      b.innerHTML=bars(lvl(n.rssi))+'<span class="ssid">'+esc(n.ssid)+'</span>'+
        '<span class="meta">'+(n.secure?LOCK:'')+'</span>';
      b.onclick=function(){pick(n.ssid,n.secure,b);};
      list.appendChild(b);
    });
  }

  function pick(ssid,sec,el){
    manual=false;selected=ssid;secure=sec;
    [].forEach.call(document.querySelectorAll('.item'),function(i){i.classList.remove('sel');});
    if(el)el.classList.add('sel');
    $('ssidField').classList.add('hidden');
    var chip=$('selchip');chip.classList.remove('hidden');
    chip.innerHTML=LOCK.replace('18','20')+'<span>'+esc(ssid)+'</span>';
    $('form').classList.remove('hidden');
    if(!sec){$('pass').value='';}
    $('pass').focus();
    $('form').scrollIntoView({behavior:'smooth',block:'center'});
  }

  $('other').onclick=function(){
    manual=true;selected=null;secure=true;
    [].forEach.call(document.querySelectorAll('.item'),function(i){i.classList.remove('sel');});
    $('selchip').classList.add('hidden');
    $('ssidField').classList.remove('hidden');
    $('form').classList.remove('hidden');
    $('ssid').focus();
    $('form').scrollIntoView({behavior:'smooth',block:'center'});
  };

  $('eye').onclick=function(){
    var p=$('pass');p.type=p.type==='password'?'text':'password';
  };
  $('refresh').onclick=scan;

  $('connect').onclick=function(){
    var ssid=manual?$('ssid').value.trim():selected;
    var pass=$('pass').value;
    if(!ssid){snack('Choose or enter a network','err');return;}
    var btn=$('connect');btn.disabled=true;btn.textContent='Connecting…';
    var body='ssid='+encodeURIComponent(ssid)+'&pass='+encodeURIComponent(pass);
    fetch('/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body})
      .then(function(r){return r.json()}).then(function(j){
        if(!j.ok){throw new Error(j.error||'rejected');}
        snack('Connecting to '+ssid+'…');poll(ssid);
      }).catch(function(e){
        snack('Could not start: '+e.message,'err');
        btn.disabled=false;btn.textContent='Connect';
      });
  };

  function poll(ssid){
    fetch('/status').then(function(r){return r.json()}).then(function(j){
      if(j.status==='success'){
        snack('Connected! Device IP '+(j.ip||'')+'. You can disconnect from this hotspot.','ok');
        $('connect').textContent='Connected ✓';
      }else if(j.status==='failed'){
        snack('Wrong password or out of range. Try again.','err');
        var b=$('connect');b.disabled=false;b.textContent='Connect';
      }else{setTimeout(function(){poll(ssid);},1500);}
    }).catch(function(){setTimeout(function(){poll(ssid);},2000);});
  }

  scan();
</script>
</body>
</html>)HTML";

static void handleRoot() {
    portalServer->send_P(200, "text/html", PORTAL_HTML);
}

static void handleScan() {
    WiFi.disconnect(false);
    WiFi.scanDelete();
    delay(100);

    int n = WiFi.scanNetworks(false, true);  // sync, show hidden
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            JsonObject o = arr.add<JsonObject>();
            o["ssid"]   = WiFi.SSID(i);
            o["rssi"]   = WiFi.RSSI(i);
            o["secure"] = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
        }
    }
    String out;
    serializeJson(arr, out);
    WiFi.scanDelete();
    portalServer->send(200, "application/json", out);
}

static void handleConnect() {
    String ssid = portalServer->arg("ssid");
    String pass = portalServer->arg("pass");
    if (ssid.length() == 0) {
        portalServer->send(400, "application/json", "{\"ok\":false,\"error\":\"empty SSID\"}");
        return;
    }
    pendingSsid    = ssid;
    pendingPass    = pass;
    connectStatus  = "connecting";
    pendingConnect = true;
    Serial.printf("[Portal] connect request for '%s'\n", ssid.c_str());
    portalServer->send(200, "application/json", "{\"ok\":true}");
}

static void handleStatus() {
    String json = "{\"status\":\"" + connectStatus + "\"";
    if (connectStatus == "success") json += ",\"ip\":\"" + WiFi.localIP().toString() + "\"";
    json += "}";
    portalServer->send(200, "application/json", json);
}

// Прокачиваем DNS + HTTP, попутно даём WiFiEvent отработать.
static void portalPump(unsigned long ms) {
    unsigned long start = millis();
    do {
        dnsServer.processNextRequest();
        portalServer->handleClient();
        delay(5);
    } while (millis() - start < ms);
}

bool wifiConfigPortal() {
    String ssid = wifiApSsid();
    WiFi.mode(WIFI_AP_STA);
    const char* apPass = (strlen(AP_PASSWORD) >= 8) ? AP_PASSWORD : nullptr;
    WiFi.softAP(ssid.c_str(), apPass);
    delay(200);
    IPAddress apIP = WiFi.softAPIP();
    Serial.printf("[Portal] AP '%s' up, open http://%s\n", ssid.c_str(), apIP.toString().c_str());

    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.start(kDnsPort, "*", apIP);   // captive portal: всё на нашу страницу

    portalServer = new WebServer(kApPortalPort);
    portalServer->on("/", handleRoot);
    portalServer->on("/scan", handleScan);
    portalServer->on("/connect", HTTP_POST, handleConnect);
    portalServer->on("/status", handleStatus);
    // типовые URL детекта captive-portal у ОС
    portalServer->on("/generate_204", handleRoot);
    portalServer->on("/hotspot-detect.html", handleRoot);
    portalServer->onNotFound(handleRoot);
    portalServer->begin();

    bool ok = false;
    while (!ok) {
        dnsServer.processNextRequest();
        portalServer->handleClient();

        if (pendingConnect) {
            pendingConnect = false;
            Serial.printf("[Portal] connecting to '%s'...\n", pendingSsid.c_str());
            wifiConnected = false;
            WiFi.setAutoReconnect(true);
            WiFi.begin(pendingSsid.c_str(), pendingPass.c_str());

            unsigned long start = millis();
            while (!wifiConnected && millis() - start < WIFI_TIMEOUT_MS) {
                portalPump(20);
            }

            if (wifiConnected || WiFi.status() == WL_CONNECTED) {
                connectStatus = "success";
                WiFiCredentials creds;
                creds.ssid     = pendingSsid;
                creds.password = pendingPass;
                saveWiFiConfig(creds);
                Serial.printf("[Portal] connected, saved '%s', IP %s\n",
                              pendingSsid.c_str(), WiFi.localIP().toString().c_str());
                portalPump(3000);  // дать клиенту увидеть статус success
                ok = true;
            } else {
                connectStatus = "failed";
                Serial.println("[Portal] connection failed");
                WiFi.disconnect();
            }
        }
        delay(5);
    }

    // Сворачиваем портал, остаёмся подключёнными в STA
    portalServer->stop();
    delete portalServer;
    portalServer = nullptr;
    dnsServer.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    Serial.println("[Portal] closed, continuing in STA mode");
    return true;
}
