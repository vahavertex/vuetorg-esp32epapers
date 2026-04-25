#pragma once

#include <Arduino.h>

bool   connectWiFi(const String& ssid, const String& password);
bool   isWiFiConnected();
String getLocalIP();
