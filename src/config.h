#pragma once

#include <Arduino.h>
#include "display_epaper_pico.h"

struct WiFiCredentials {
    String ssid;
    String password;
};

struct ServerConfig {
    String  mqttBroker;     // "tcp://host:1883" or "host:1883" or "host"
    uint16_t mqttPort;      // default 1883
    String  serverIP;       // last seen discovery probe source IP (informational)
};

WiFiCredentials loadWiFiConfig();
void            saveWiFiConfig(const WiFiCredentials& creds);

ServerConfig    loadServerConfig();
void            saveServerConfig(const ServerConfig& cfg);

void            loadScreenConfigs();   // fills screenConfigs[] from flash
void            saveScreenText(uint8_t num, const String& text);

// Ports kept aligned with the Go server (internal/config/config.go).
static constexpr uint16_t kHealthHttpPort = 7429;
static constexpr uint16_t kDiscoveryUdpPort = 7429;
static constexpr uint16_t kWebSocketPort  = 81;
