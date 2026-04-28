#include "web_server.h"
#include <WebServer.h>
#include <ArduinoJson.h>

static WebServer* httpServer = nullptr;

void initWebServer(uint16_t port) {
  httpServer = new WebServer(port);
  httpServer->on("/", HTTP_GET, [](){
        JsonDocument doc;
        doc["mac"] = WiFi.macAddress();
        doc["displayCount"] = 4; // Your display count
        doc["healthStatus"] = "ok";
        doc["batteryStatus"] = 100;
        
        String response;
        serializeJson(doc, response);
        httpServer->send(200, "application/json", response);
    });
  httpServer->onNotFound([]() {
    httpServer->send(404, "text/plain", "Not found");
  });
  httpServer->begin();
  Serial.printf("[HTTP] Web server on port %u\n", port);
}

void loopWebServer() {
  if (httpServer) httpServer->handleClient();
}
