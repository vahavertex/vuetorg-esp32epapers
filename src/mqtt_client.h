#pragma once

#include <Arduino.h>

// Configure the MQTT client once at startup (buffer size + message callback).
// No broker is known yet — call setMqttBroker() once discovery finds the
// server. On each message we parse the JSON payload sent by epaper-webserver
// (see internal/api/displays.go::handleSendToDisplay) and render the
// requested content on the target display, subscribing to:
//   esp32/{MAC}/display/+
void setupMqtt();

// Set/replace the broker `host:port` (called when UDP discovery learns the
// server IP). The actual (re)connect is driven by loopMqtt().
void setMqttBroker(const String& host, uint16_t port);

// Must be called from loop() — drives MQTT client and reconnect logic.
void loopMqtt();

bool mqttConnected();
