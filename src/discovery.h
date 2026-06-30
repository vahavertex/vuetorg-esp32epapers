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

// Actively look for the server at startup instead of relying on a saved IP.
// Broadcasts an "EPAPER_DISCOVER" probe on the local subnet and waits up to
// `timeoutMs` for a reply whose payload begins with "EPAPER_SERVER"
// (optionally followed by " <mqttPort>"). Peer e-paper nodes also answer the
// probe with status JSON, but those replies lack the prefix and are ignored.
// Returns true and fills outServerIP/outMqttPort on success.
//
// NOTE: requires epaper-webserver to listen on this UDP port and reply to
// client probes with the "EPAPER_SERVER" payload.
bool discoverServer(uint16_t port, uint32_t timeoutMs,
                    String& outServerIP, uint16_t& outMqttPort);
