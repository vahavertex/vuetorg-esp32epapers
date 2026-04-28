#pragma once

#include <Arduino.h>

// Connect to MQTT broker `host:port` and subscribe to:
//   esp32/{MAC}/display/+
// On each message, parse the JSON payload sent by epaper-webserver
// (see internal/api/displays.go::handleSendToDisplay) and render the
// requested content on the target display.
//
// Returns true if subscription completed successfully.
bool initMqtt(const String& host, uint16_t port);

// Reconfigure broker on the fly (e.g. when UDP discovery learns the IP).
void setMqttBroker(const String& host, uint16_t port);

// Must be called from loop() — drives MQTT client and reconnect logic.
void loopMqtt();

bool mqttConnected();
