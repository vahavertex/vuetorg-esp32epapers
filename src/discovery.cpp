#include "discovery.h"

#include <WiFi.h>
#include <WiFiUdp.h>
#include <ArduinoJson.h>

#include "config.h"
#include "display_epaper_pico.h"

static WiFiUDP                 udp;
static DiscoveryServerCallback serverCb     = nullptr;
static bool                    udpStarted   = false;
static String                  lastServerIP;

static String buildStatusJson() {
    JsonDocument doc;
    doc["ip"]  = WiFi.localIP().toString();
    doc["mac"] = WiFi.macAddress();
    doc["displayCount"]  = TOTAL_DISPLAYS;
    doc["healthStatus"]  = WiFi.status() == WL_CONNECTED ? "ok" : "degraded";
    // ESP32 dev boards in this project run on USB; we don't track battery yet.
    // Sending -1 lets the server distinguish "no battery" from "100% charged".
    doc["batteryStatus"] = -1;
    String out;
    serializeJson(doc, out);
    return out;
}

void initDiscovery(uint16_t port, DiscoveryServerCallback cb) {
    serverCb = cb;
    if (udp.begin(port)) {
        udpStarted = true;
        Serial.printf("[Discovery] UDP listener on port %u\n", port);
    } else {
        Serial.printf("[Discovery] UDP bind FAILED on port %u\n", port);
    }
}

void loopDiscovery() {
    if (!udpStarted) return;

    int packetSize = udp.parsePacket();
    if (packetSize <= 0) return;

    char buf[64];
    int n = udp.read(buf, sizeof(buf) - 1);
    if (n <= 0) return;
    buf[n] = '\0';

    IPAddress remote = udp.remoteIP();
    Serial.printf("[Discovery] probe %d bytes from %s: %s\n",
                  n, remote.toString().c_str(), buf);

    // Server's probe payload is "EPAPER_DISCOVER" (see discovery.go).
    if (strncmp(buf, "EPAPER_DISCOVER", 15) != 0) return;

    String reply = buildStatusJson();
    udp.beginPacket(remote, udp.remotePort());
    udp.write(reinterpret_cast<const uint8_t*>(reply.c_str()), reply.length());
    udp.endPacket();
    Serial.printf("[Discovery] replied %u bytes\n", (unsigned)reply.length());

    String serverIP = remote.toString();
    if (serverIP != lastServerIP) {
        lastServerIP = serverIP;
        if (serverCb) serverCb(serverIP);
    }
}
