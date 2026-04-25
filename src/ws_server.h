#pragma once

#include <Arduino.h>
#include <functional>

using WsMessageCallback = std::function<void(const String& msg)>;

void initWebSocket(uint16_t port, WsMessageCallback onMessage);
void broadcastWsMessage(const String& msg);
void loopWebSocket();
