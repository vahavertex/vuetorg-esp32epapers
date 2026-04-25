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
