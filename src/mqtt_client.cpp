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

    bool hasProduct = doc["product"].is<JsonObject>() &&
                      doc["product"]["name"].is<const char*>() &&
                      String((const char*)doc["product"]["name"]).length() > 0;
    bool hasDisplay = doc["display"].is<JsonObject>() &&
                      doc["display"]["text"].is<const char*>() &&
                      String((const char*)doc["display"]["text"]).length() > 0;

    if (hasProduct) {
        String name  = doc["product"]["name"]        | "";
        String price = doc["product"]["price"]       | "";
        String desc  = doc["product"]["description"] | "";
        // image is currently ignored — the server stores it as an opaque
        // string (URL or base64) and we don't have a decoder yet.
        Serial.printf("[MQTT] product → screen %d: %s\n", screen, name.c_str());
        renderProduct((uint8_t)screen, name, price, desc);
        return;
    }

    if (hasDisplay) {
        String text = doc["display"]["text"] | "";
        // Optional layout overrides
        DisplayConfig& cfg = screenConfigs[screen];
        if (doc["display"]["x"].is<int>())        cfg.xPos       = doc["display"]["x"];
        if (doc["display"]["y"].is<int>())        cfg.yStart     = doc["display"]["y"];
        if (doc["display"]["font"].is<const char*>()) {
            cfg.fontName = doc["display"]["font"].as<String>();
            cfg.font     = getFontByName(cfg.fontName);
        }
        if (doc["display"]["fontSize"].is<int>()) cfg.lineHeight = max(8, doc["display"]["fontSize"].as<int>() + 4);

        cfg.text = text;
        Serial.printf("[MQTT] text → screen %d: %s\n", screen, text.c_str());
        renderScreen((uint8_t)screen);
        return;
    }

    Serial.println("[MQTT] payload had neither product nor display.text");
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
