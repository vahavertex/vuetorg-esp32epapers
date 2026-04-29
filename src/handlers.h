#pragma once

#include <ArduinoJson.h>
#include <functional>

#include "display_epaper_pico.h"
#include "config.h"

// Apply a JSON command received over WebSocket (port 81).
// Useful for manual testing without going through the Go server / MQTT.
//
// Supported commands:
//   {"cmd":"text",   "screen":N, "text":"..."}
//   {"cmd":"clear",  "screen":N}
//   {"cmd":"refresh","screen":N}
//   {"cmd":"config", "screen":N, "font":"f8x13",
//                    "xPos":2, "yStart":12, "lineH":13,
//                    "center":false, "wrap":true, "partial":true}
//   {"cmd":"product","screen":N,
//                    "name":"...", "price":"...", "description":"..."}
//
// `screen` may be -1 to apply to all screens (text/clear/refresh only).
inline void handleMessage(String const& json) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {
        Serial.println("[Handler] JSON parse error");
        return;
    }

    const char* cmd = doc["cmd"] | "";
    int screen      = doc["screen"] | 0;
    bool all        = (screen < 0 || screen >= TOTAL_DISPLAYS);

    auto applyConfig = [&](int s) {
        DisplayConfig& cfg = screenConfigs[s];
        if (doc["font"].is<const char*>()) {
            cfg.fontName = doc["font"].as<String>();
            cfg.font     = getFontByName(cfg.fontName);
        }
        if (doc["xPos"].is<int>())     cfg.xPos          = doc["xPos"];
        if (doc["yStart"].is<int>())   cfg.yStart        = doc["yStart"];
        if (doc["lineH"].is<int>())    cfg.lineHeight    = doc["lineH"];
        if (doc["center"].is<bool>())  cfg.centerText    = doc["center"];
        if (doc["wrap"].is<bool>())    cfg.wrapText      = doc["wrap"];
        if (doc["partial"].is<bool>()) cfg.partialUpdate = doc["partial"];
    };

    auto forScreens = [&](std::function<void(int s)> fn) {
        if (all) {
            for (int i = 0; i < TOTAL_DISPLAYS; i++) fn(i);
            return;
        }
        fn(screen);
    };

    if (strcmp(cmd, "text") == 0) {
        const String text = doc["text"] | "";
        forScreens([&](int s) {
            screenConfigs[s].text = text;
            saveScreenText(s, text);
            renderScreen(s);
        });

    } else if (strcmp(cmd, "clear") == 0) {
        forScreens([&](int s) {
            screenConfigs[s].text = "";
            saveScreenText(s, "");
            clearScreen(s);
        });

    } else if (strcmp(cmd, "refresh") == 0) {
        forScreens([&](int s) {
            renderScreen(s);
        });

    } else if (strcmp(cmd, "config") == 0) {
        forScreens([&](int s) {
            applyConfig(s);
            if (screenConfigs[s].text.length() > 0) renderScreen(s);
        });

    } else if (strcmp(cmd, "product") == 0) {
        if (all) {
            Serial.println("[Handler] product requires explicit screen id");
            return;
        }
        ProductInfo p;
        p.name        = doc["name"]        | "";
        p.price       = doc["price"]       | "";
        p.currency    = doc["currency"]    | "";
        p.unit        = doc["unit"]        | "";
        p.description = doc["description"] | "";
        p.barcode     = doc["barcode"]     | "";
        p.origin      = doc["origin"]      | "";
        p.itemNumber  = doc["itemNumber"]  | "";
        renderProduct((uint8_t)screen, p);

    } else {
        Serial.printf("[Handler] Unknown cmd: %s\n", cmd);
    }
}
