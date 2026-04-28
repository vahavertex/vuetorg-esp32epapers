// ── Pico-ePaper2.13  v04  ─────────────────────────────────────────
// 3 × e-paper 2.13" 3C (B/W/Red) via 74HC595 CS multiplexer.
//
// Server integration (epaper-webserver):
//   • UDP discovery   : listens on :7429, replies with status JSON
//   • Health endpoint : HTTP GET on :7429 (/, /status)
//   • Command channel : MQTT subscriber esp32/{MAC}/display/+
//   • Local control   : WebSocket :81 (legacy ws_server, still useful for tests)
//
// Pinout (ESP32 → Pico-ePaper):
//   MOSI 23 · SCK 18 · CS 5 · DC 17 · RST 16 · BUSY 4
//   74HC595: DATA 27 · CLOCK 26 · LATCH 25
// ─────────────────────────────────────────────────────────────────

#include "display_epaper_pico.h"
#include "config.h"
#include "wifi_manager.h"
#include "ws_server.h"
#include "web_server.h"
#include "discovery.h"
#include "mqtt_client.h"
#include "handlers.h"

#include <NTPClient.h>
#include <WiFi.h>
#include <WiFiUdp.h>

static WiFiUDP   ntpUDP;
static NTPClient timeClient(ntpUDP, "pool.ntp.org", 10800, 60000); // UTC+3

static unsigned long lastHeartbeat   = 0;
static unsigned long lastNtpSync     = 0;
static unsigned long lastWifiAttempt = 0;
static bool          networkReady    = false;
static bool          servicesStarted = false;

static void startNetworkServices();

// Called by discovery.cpp whenever it sees a probe — we use the probe's
// source IP as the MQTT broker address (server runs both).
static void onServerSeen(const String& serverIP) {
    Serial.printf("[Main] discovery saw server at %s\n", serverIP.c_str());
    ServerConfig cfg = loadServerConfig();
    cfg.serverIP = serverIP;
    if (cfg.mqttBroker.length() == 0) {
        // No explicit broker configured — use the discovery source IP.
        setMqttBroker(serverIP, cfg.mqttPort ? cfg.mqttPort : 1883);
    }
    saveServerConfig(cfg);
}

static void renderSplash(const String& msg) {
    DisplayConfig saved = screenConfigs[0];
    DisplayConfig splash = saved;
    splash.text = msg;
    screenConfigs[0] = splash;
    renderScreen(0);
    screenConfigs[0] = saved;
}

void setup() {
    Serial.begin(115200);
    delay(800);
    Serial.println("\n[System] Pico-ePaper v04 starting");

    pinMode(kSrData,  OUTPUT);
    pinMode(kSrClock, OUTPUT);
    pinMode(kSrLatch, OUTPUT);

    initDisplay();

    // Splash: load saved config first so screen-0 splash doesn't trample it.
    loadScreenConfigs();

    selectDisplay(0);
    display.fillScreen(GxEPD_WHITE);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.setForegroundColor(GxEPD_BLACK);
    u8g2.setCursor(4, 20);
    u8g2.print("Подключение к WiFi...");
    display.display(false);

    auto creds = loadWiFiConfig();
    networkReady = connectWiFi(creds.ssid, creds.password);
    lastWifiAttempt = millis();

    if (networkReady) {
        startNetworkServices();
        renderSplash("IP: " + getLocalIP());
        delay(2000);

        for (int i = 0; i < TOTAL_DISPLAYS; i++) {
            if (screenConfigs[i].text.length() > 0) renderScreen(i);
            else                                    clearScreen(i);
        }
    } else {
        renderSplash("WiFi не найден\nПроверьте SSID/пароль");
        Serial.println("[System] Running without network — will keep retrying.");
    }
}

static void startNetworkServices() {
    if (servicesStarted) return;

    initWebSocket(kWebSocketPort, [](String const& msg) {
        String mutableMsg = msg;
        handleMessage(mutableMsg);
    });

    initWebServer(kHealthHttpPort);
    initDiscovery(kDiscoveryUdpPort, onServerSeen);

    // Try a previously-saved broker; if none, MQTT stays idle until
    // discovery reveals the server IP via onServerSeen.
    ServerConfig sc = loadServerConfig();
    if (sc.mqttBroker.length() > 0) {
        initMqtt(sc.mqttBroker, sc.mqttPort);
    } else if (sc.serverIP.length() > 0) {
        initMqtt(sc.serverIP, sc.mqttPort ? sc.mqttPort : 1883);
    }

    timeClient.begin();
    timeClient.update();
    lastNtpSync = millis();

    Serial.println("[System] HTTP/UDP : :7429");
    Serial.println("[System] WebSocket: :81");

    servicesStarted = true;
}

void loop() {
    if (!isWiFiConnected()) {
        networkReady = false;
        if (millis() - lastWifiAttempt > 30000) {
            lastWifiAttempt = millis();
            Serial.println("[WiFi] Not connected — retrying...");
            auto creds = loadWiFiConfig();
            if (connectWiFi(creds.ssid, creds.password)) {
                networkReady = true;
                startNetworkServices();
            }
        }
        return;
    }

    loopWebSocket();
    loopWebServer();
    loopDiscovery();
    loopMqtt();

    if (millis() - lastNtpSync > 60000) {
        timeClient.update();
        lastNtpSync = millis();
    }

    if (millis() - lastHeartbeat > 5000) {
        lastHeartbeat = millis();
        JsonDocument hb;
        hb["time"]   = timeClient.getFormattedTime();
        hb["uptime"] = millis() / 1000;
        hb["ip"]     = getLocalIP();
        hb["rssi"]   = WiFi.RSSI();
        hb["heap"]   = ESP.getFreeHeap();
        hb["mqtt"]   = mqttConnected();
        String out;
        serializeJson(hb, out);
        broadcastWsMessage(out);
    }
}
