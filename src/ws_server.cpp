#include "ws_server.h"
#include <WebSocketsServer.h>

static WebSocketsServer* wsServer = nullptr;
static WsMessageCallback msgCallback;

static void onWsEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    switch (type) {
        case WStype_DISCONNECTED:
            Serial.printf("[WS] Client %u disconnected\n", num);
            break;

        case WStype_CONNECTED: {
            IPAddress ip = wsServer->remoteIP(num);
            Serial.printf("[WS] Client %u connected from %s\n", num, ip.toString().c_str());
            wsServer->sendTXT(num, "{\"status\":\"connected\"}");
            break;
        }

        case WStype_TEXT:
            if (msgCallback && length > 0) {
                msgCallback(String(reinterpret_cast<const char*>(payload)));
            }
            break;

        default:
            break;
    }
}

void initWebSocket(uint16_t port, WsMessageCallback onMessage) {
    msgCallback = onMessage;
    wsServer = new WebSocketsServer(port);
    wsServer->begin();
    wsServer->onEvent(onWsEvent);
    Serial.printf("[WS] WebSocket server on port %u\n", port);
}

void broadcastWsMessage(const String& msg) {
    String mutableMsg = msg;  // create mutable copy
    if (wsServer) wsServer->broadcastTXT(mutableMsg);
}

void loopWebSocket() {
    if (wsServer) wsServer->loop();
}
