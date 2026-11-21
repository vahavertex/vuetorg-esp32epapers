#include "config.h"
#include <Preferences.h>

static Preferences prefs;

WiFiCredentials loadWiFiConfig() {
    prefs.begin("wifi", true);
    WiFiCredentials c;
    c.ssid     = prefs.getString("ssid",     "GGNTU-A");
    c.password = prefs.getString("password", "Ak.452894");
    // c.ssid     = prefs.getString("ssid",     "CIR");
    // c.password = prefs.getString("password", "CIR2024GGNTU");
    prefs.end();
    return c;
}

void saveWiFiConfig(const WiFiCredentials& c) {
    prefs.begin("wifi", false);
    prefs.putString("ssid",     c.ssid);
    prefs.putString("password", c.password);
    prefs.end();
}

ServerConfig loadServerConfig() {
    prefs.begin("server", true);
    ServerConfig c;
    c.mqttBroker = prefs.getString("broker",  "");          // empty → derive from discovery probe
    c.mqttPort   = prefs.getUShort("port",    1883);
    c.serverIP   = prefs.getString("ip",      "");
    prefs.end();
    return c;
}

void saveServerConfig(const ServerConfig& c) {
    prefs.begin("server", false);
    prefs.putString("broker", c.mqttBroker);
    prefs.putUShort("port",   c.mqttPort);
    prefs.putString("ip",     c.serverIP);
    prefs.end();
}

void loadScreenConfigs() {
    for (int i = 0; i < TOTAL_DISPLAYS; i++) {
        char key[8];
        snprintf(key, sizeof(key), "s%d", i);
        prefs.begin(key, true);
        screenConfigs[i].text = prefs.getString("text", "");
        prefs.end();
    }
}

void saveScreenText(uint8_t num, const String& text) {
    if (num >= TOTAL_DISPLAYS) return;
    char key[8];
    snprintf(key, sizeof(key), "s%d", (int)num);
    prefs.begin(key, false);
    prefs.putString("text", text);
    prefs.end();
}
