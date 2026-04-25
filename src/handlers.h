#pragma once

#include <ArduinoJson.h>
#include "display_epaper_pico.h"
#include "config.h"
#include <functional>

// Apply a JSON command received over WebSocket.
// Supported commands:
//   {"cmd":"text",   "text":"...", "screen":0}     — display text (screen -1 = both)
//   {"cmd":"clear",  "screen":0}                   — clear screen(s)
//   {"cmd":"refresh","screen":0}                   — force refresh
//   {"cmd":"config", "screen":0, "font":"f8x13",
//          "xPos":2, "yStart":12, "lineH":13,
//          "center":false, "wrap":true, "partial":true}
inline void handleMessage(String const& json) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {
        Serial.println("[Handler] JSON parse error");
        return;
    }

    const char* cmd = doc["cmd"] | "";
    int screen      = doc["screen"] | 0;
    bool all        = (screen < 0 || screen >= TOTAL_DISPLAYS);

    // Helper: update a single screen's config and re-render
    auto applyConfig = [&](int s) {
        DisplayConfig& cfg = screenConfigs[s];
        if (doc["font"].is<const char*>()) {
            cfg.fontName = doc["font"].as<String>();
            cfg.font     = getFontByName(cfg.fontName);
        }
        if (doc["xPos"].is<int>())    cfg.xPos         = doc["xPos"];
        if (doc["yStart"].is<int>())  cfg.yStart        = doc["yStart"];
        if (doc["lineH"].is<int>())   cfg.lineHeight    = doc["lineH"];
        if (doc["center"].is<bool>()) cfg.centerText    = doc["center"];
        if (doc["wrap"].is<bool>())   cfg.wrapText      = doc["wrap"];
        if (doc["partial"].is<bool>())cfg.partialUpdate = doc["partial"];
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
            if (screenConfigs[s].text.length() > 0) {
                renderScreen(s);
            }
        });

    } else {
        Serial.printf("[Handler] Unknown cmd: %s\n", cmd);
    }
}
