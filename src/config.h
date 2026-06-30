#pragma once

#include <Arduino.h>
#include "display_epaper_pico.h"

struct WiFiCredentials {
    String ssid;
    String password;
};

WiFiCredentials loadWiFiConfig();
void            saveWiFiConfig(const WiFiCredentials& creds);

void            loadScreenConfigs();   // fills screenConfigs[] from flash
void            saveScreenText(uint8_t num, const String& text);

// Ports kept aligned with the Go server (internal/config/config.go).
static constexpr uint16_t kHealthHttpPort = 7429;
static constexpr uint16_t kDiscoveryUdpPort = 7429;
static constexpr uint16_t kWebSocketPort  = 81;
static constexpr uint16_t kMqttPort       = 1883;

// WiFi connection timeout for saved credentials.
static constexpr uint32_t WIFI_TIMEOUT_MS = 10000;

// Config portal / access point.
// Fallback on first boot or when the saved WiFi is unreachable: the device
// raises a SoftAP and serves a captive web UI to pick a network.
#define AP_SSID_PREFIX  "VueTorg"   // final SSID becomes "VueTorg XXXX"
#define AP_PASSWORD     ""          // "" = open network, otherwise >= 8 chars
static constexpr uint16_t kApPortalPort = 80;
static constexpr uint16_t kDnsPort      = 53;
