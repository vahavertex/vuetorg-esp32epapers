#include "web_server.h"

#include <WebServer.h>
#include <WiFi.h>
#include <ArduinoJson.h>

#include "display_epaper_pico.h"
#include "config.h"
#include "mqtt_client.h"

static WebServer* httpServer = nullptr;

// Health/status: matches the Status struct in epaper-webserver/internal/discovery.
// Adds a few extra fields the server ignores, but useful for debugging.
static void handleStatus() {
    JsonDocument doc;
    doc["ip"]            = WiFi.localIP().toString();
    doc["mac"]           = WiFi.macAddress();
    doc["displayCount"]  = TOTAL_DISPLAYS;

    bool wifiOk = WiFi.status() == WL_CONNECTED;
    uint32_t freeHeap = ESP.getFreeHeap();
    uint32_t uptime   = millis() / 1000;
    bool mqttOk = mqttConnected();

    const char* health = "ok";
    if (uptime < 5)             health = "boot";
    else if (!wifiOk)           health = "offline";
    else if (freeHeap < 20000)  health = "degraded";
    else if (!mqttOk)           health = "no-mqtt";
    doc["healthStatus"] = health;

    // No battery hardware on this build — -1 means "not available".
    doc["batteryStatus"] = -1;

    // Extra debug fields (server tolerates extras).
    doc["uptime"]   = uptime;
    doc["rssi"]     = WiFi.RSSI();
    doc["freeHeap"] = freeHeap;
    doc["mqtt"]     = mqttOk;

    JsonArray screens = doc["screens"].to<JsonArray>();
    for (int i = 0; i < TOTAL_DISPLAYS; i++) {
        JsonObject s = screens.add<JsonObject>();
        s["id"]            = i;
        s["text"]          = screenConfigs[i].text;
        s["kind"]          = screenStates[i].kind;
        s["lastUpdateMs"]  = screenStates[i].lastUpdateMs;
        s["updateCount"]   = screenStates[i].updateCount;
    }

    String response;
    serializeJson(doc, response);
    httpServer->send(200, "application/json", response);
}

void initWebServer(uint16_t port) {
    httpServer = new WebServer(port);
    httpServer->on("/",        HTTP_GET, handleStatus);
    httpServer->on("/status",  HTTP_GET, handleStatus);
    httpServer->onNotFound([]() {
        httpServer->send(404, "text/plain", "Not found");
    });
    httpServer->begin();
    Serial.printf("[HTTP] Status server on port %u\n", port);
}

void loopWebServer() {
    if (httpServer) httpServer->handleClient();
}
