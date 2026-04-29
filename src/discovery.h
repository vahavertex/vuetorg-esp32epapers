#pragma once

#include <Arduino.h>

// Start a UDP listener on `port`. When a probe with payload "EPAPER_DISCOVER"
// arrives, reply with the device status JSON expected by the Go server's
// internal/discovery package (see discovery.go: Status struct).
//
// On any received probe, the sender's IP is captured as the server IP and
// passed to the optional `onServerSeen` callback (used to bootstrap MQTT).
using DiscoveryServerCallback = void (*)(const String& serverIP);

void initDiscovery(uint16_t port, DiscoveryServerCallback cb);
void loopDiscovery();
