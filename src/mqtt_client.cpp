#include "mqtt_client.h"

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

#include "display_epaper_pico.h"

static WiFiClient   net;
static PubSubClient mqtt(net);
static String       brokerHost;
static uint16_t     brokerPort     = 1883;
static String       subTopic;
static unsigned long lastReconnect = 0;

// Strip "tcp://" / "mqtt://" prefix and optional ":port" suffix.
static void parseBroker(const String& raw, String& host, uint16_t& port) {
    String s = raw;
    int colon = s.indexOf("://");
    if (colon >= 0) s = s.substring(colon + 3);
    int p = s.indexOf(':');
    if (p >= 0) {
        host = s.substring(0, p);
        port = (uint16_t)s.substring(p + 1).toInt();
        if (port == 0) port = 1883;
    } else {
        host = s;
    }
}

// Render a "send-to-display" payload from the Go server.
//   {"display_id":N,
//    "product":{"name","price","description","image"},
//    "display":{"text","x","y","font","fontSize"}}
static void dispatchPayload(uint8_t* data, unsigned int len, uint8_t topicScreen) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        Serial.printf("[MQTT] JSON parse: %s\n", err.c_str());
        return;
    }

    int screen = topicScreen;
    if (doc["display_id"].is<int>()) screen = doc["display_id"].as<int>();
    if (screen < 0 || screen >= TOTAL_DISPLAYS) {
        Serial.printf("[MQTT] bad screen id %d\n", screen);
        return;
    }

    if (!doc["product"].is<JsonObject>()) {
        Serial.println("[MQTT] payload missing 'product'");
        return;
    }

    ProductInfo p;
    p.name        = doc["product"]["name"]        | "";
    p.price       = doc["product"]["price"]       | "";
    p.currency    = doc["product"]["currency"]    | "";
    p.unit        = doc["product"]["unit"]        | "";
    p.description = doc["product"]["description"] | "";
    p.barcode     = doc["product"]["barcode"]     | "";
    p.origin      = doc["product"]["origin"]      | "";
    p.itemNumber  = doc["product"]["itemNumber"]  | "";
    // image is intentionally ignored — the server stores it as an opaque
    // string (URL or base64) and we don't have a decoder yet.

    Serial.printf("[MQTT] product → screen %d: %s\n", screen, p.name.c_str());
    renderProduct((uint8_t)screen, p);
}

static void onMqttMessage(char* topic, uint8_t* payload, unsigned int len) {
    Serial.printf("[MQTT] msg on %s (%u bytes)\n", topic, len);

    // Topic shape: esp32/{MAC}/display/{N}
    uint8_t screen = 0;
    const char* slash = strrchr(topic, '/');
    if (slash && slash[1] != '\0') {
        int n = atoi(slash + 1);
        if (n >= 0 && n < TOTAL_DISPLAYS) screen = (uint8_t)n;
    }
    dispatchPayload(payload, len, screen);
}

static String topicForThisDevice() {
    String mac = WiFi.macAddress();
    return String("esp32/") + mac + "/display/+";
}

static bool reconnect() {
    if (brokerHost.length() == 0) return false;
    if (mqtt.connected()) return true;

    String clientId = String("esp32-") + WiFi.macAddress();
    Serial.printf("[MQTT] connecting %s:%u as %s ...\n",
                  brokerHost.c_str(), (unsigned)brokerPort, clientId.c_str());

    if (!mqtt.connect(clientId.c_str())) {
        Serial.printf("[MQTT] connect failed, state=%d\n", mqtt.state());
        return false;
    }

    subTopic = topicForThisDevice();
    if (!mqtt.subscribe(subTopic.c_str())) {
        Serial.println("[MQTT] subscribe failed");
        mqtt.disconnect();
        return false;
    }
    Serial.printf("[MQTT] subscribed: %s\n", subTopic.c_str());
    return true;
}

bool initMqtt(const String& brokerRaw, uint16_t portFallback) {
    parseBroker(brokerRaw, brokerHost, brokerPort);
    if (brokerPort == 0) brokerPort = portFallback ? portFallback : 1883;
    if (brokerHost.length() == 0) {
        Serial.println("[MQTT] no broker host configured");
        return false;
    }

    mqtt.setBufferSize(2048);  // products may carry image strings
    mqtt.setServer(brokerHost.c_str(), brokerPort);
    mqtt.setCallback(onMqttMessage);
    return reconnect();
}

void setMqttBroker(const String& host, uint16_t port) {
    if (host == brokerHost && port == brokerPort) return;
    brokerHost = host;
    brokerPort = port ? port : 1883;
    if (mqtt.connected()) mqtt.disconnect();
    mqtt.setServer(brokerHost.c_str(), brokerPort);
    Serial.printf("[MQTT] broker set to %s:%u\n", brokerHost.c_str(), (unsigned)brokerPort);
}

void loopMqtt() {
    if (brokerHost.length() == 0) return;

    if (!mqtt.connected()) {
        unsigned long now = millis();
        if (now - lastReconnect < 5000) return;  // back off
        lastReconnect = now;
        reconnect();
        return;
    }
    mqtt.loop();
}

bool mqttConnected() { return mqtt.connected(); }
