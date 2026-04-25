#include "config.h"
#include <Preferences.h>

static Preferences prefs;

WiFiCredentials loadWiFiConfig() {
    prefs.begin("wifi", true);
    WiFiCredentials c;
    c.ssid     = prefs.getString("ssid",     "CIR");
    c.password = prefs.getString("password", "CIR2024GGNTU");
    prefs.end();
    return c;
}

void saveWiFiConfig(const WiFiCredentials& c) {
    prefs.begin("wifi", false);
    prefs.putString("ssid",     c.ssid);
    prefs.putString("password", c.password);
    prefs.end();
}

// Restore last displayed text for each screen (so reboot shows previous content)
void loadScreenConfigs() {
    for (int i = 0; i < TOTAL_DISPLAYS; i++) {
        char key[8];
        snprintf(key, sizeof(key), "s%d", i);
        prefs.begin(key, true);
        screenConfigs[i].text = prefs.getString("text", "");
        prefs.end();
        // font and layout keep their defaults from initDisplay()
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
