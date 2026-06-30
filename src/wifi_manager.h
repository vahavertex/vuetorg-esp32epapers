#pragma once

#include <Arduino.h>

// Подключение по явным кредам (используется при ретраях в loop()).
bool   connectWiFi(const String& ssid, const String& password);

// Пробует подключиться по сохранённым кредам (Preferences "wifi").
// Возвращает true при успехе в пределах WIFI_TIMEOUT_MS.
bool   wifiInit();

// Config portal: поднимает SoftAP "VueTorg XXXX" + captive web UI.
// Блокирует выполнение, пока пользователь не выберет сеть и устройство
// не подключится к ней. Сохраняет креды и возвращает true при подключении.
bool   wifiConfigPortal();

// Сгенерированный SSID точки доступа ("VueTorg XXXX"), стабилен между
// перезагрузками (выводится из MAC чипа).
String wifiApSsid();

bool   isWiFiConnected();
String getLocalIP();
void   wifiReconnect();
