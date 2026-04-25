#include "wifi_manager.h"
#include <WiFi.h>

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
        Serial.printf("[WiFi] Connected. IP: %s\n", WiFi.localIP().toString().c_str());
        return true;
    }

    Serial.println("[WiFi] Failed.");
    return false;
}

bool isWiFiConnected() {
    return WiFi.status() == WL_CONNECTED;
}

String getLocalIP() {
    return WiFi.localIP().toString();
}
