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

// "EPAPER_SERVER" or "EPAPER_SERVER 1883" → broker port (or fallback).
static uint16_t parseReplyPort(const char* reply, uint16_t fallback) {
    const char* sp = strchr(reply, ' ');
    if (!sp) return fallback;
    int p = atoi(sp + 1);
    return (p > 0 && p <= 65535) ? (uint16_t)p : fallback;
}

bool discoverServer(uint16_t port, uint32_t timeoutMs,
                    String& outServerIP, uint16_t& outMqttPort) {
    WiFiUDP probe;
    if (!probe.begin(0)) {                       // ephemeral source port
        Serial.println("[Discovery] active probe: UDP begin failed");
        return false;
    }

    // Directed subnet broadcast (e.g. 192.168.1.255) — more reliable on Wi-Fi
    // than the limited 255.255.255.255 broadcast.
    uint32_t ip   = (uint32_t)WiFi.localIP();
    uint32_t mask = (uint32_t)WiFi.subnetMask();
    IPAddress bcast(ip | ~mask);

    Serial.printf("[Discovery] active probe → %s:%u (timeout %ums)\n",
                  bcast.toString().c_str(), port, (unsigned)timeoutMs);

    const char* req = "EPAPER_DISCOVER";
    char buf[128];
    unsigned long start    = millis();
    unsigned long lastSend = 0;

    while (millis() - start < timeoutMs) {
        if (lastSend == 0 || millis() - lastSend > 400) {   // resend; UDP can drop
            probe.beginPacket(bcast, port);
            probe.write(reinterpret_cast<const uint8_t*>(req), strlen(req));
            probe.endPacket();
            lastSend = millis();
        }

        int sz = probe.parsePacket();
        if (sz > 0) {
            int n = probe.read(buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = '\0';
                // Only the server uses this prefix; peer e-paper nodes reply
                // with status JSON, which we ignore here.
                if (strncmp(buf, "EPAPER_SERVER", 13) == 0) {
                    outServerIP = probe.remoteIP().toString();
                    outMqttPort = parseReplyPort(buf, kMqttPort);
                    Serial.printf("[Discovery] server replied from %s (mqtt %u)\n",
                                  outServerIP.c_str(), (unsigned)outMqttPort);
                    probe.stop();
                    return true;
                }
            }
        }
        delay(10);
        yield();
    }

    probe.stop();
    return false;
}
