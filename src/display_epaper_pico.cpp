#include "display_epaper_pico.h"

#include <vector>
// #include "fonts/u8g2_font_6x10_tf.c"
// #include "fonts/u8g2_font_helvR10_tf.c"

// ── Hardware objects ──────────────────────────────────────────────
GxEPD2_3C<GxEPD2_213_Z98c, GxEPD2_213_Z98c::HEIGHT> display(
    GxEPD2_213_Z98c(kEpdCs, kEpdDc, kEpdRst, kEpdBusy));

U8G2_FOR_ADAFRUIT_GFX u8g2;

// ── State ─────────────────────────────────────────────────────────
DisplayConfig screenConfigs[TOTAL_DISPLAYS];
unsigned long lastDisplayUpdate = 0;
uint8_t       currentDisplay    = 0;

// ── Font registry ─────────────────────────────────────────────────
// Fonts with _t_cyrillic suffix support UTF-8 Russian text natively.
// Sizes are for the 250×122 px landscape display.
const uint8_t* getFontByName(const String& name) {
    if (name == "f6x10")   return u8g2_font_6x10_tf;
    if (name == "f8x13")   return u8g2_font_8x13_t_cyrillic;
    if (name == "fhelv10") return u8g2_font_helvR10_tf;
    if (name == "fhelv14") return u8g2_font_helvR14_tf;
    return u8g2_font_6x13_t_cyrillic;
}

// ── Init ──────────────────────────────────────────────────────────
void initDisplay() {
    display.init(115200, true, 2, false);
    display.setRotation(1);         // landscape: 250×122
    u8g2.begin(display);

    for (int i = 0; i < TOTAL_DISPLAYS; i++) {
        screenConfigs[i].font = getFontByName(screenConfigs[i].fontName);
    }
}

// ── Select screen via shift register ─────────────────────────────
void selectDisplay(uint8_t num) {
    Serial.printf("seclectDisplay(%d)\n", num);
    currentDisplay = num;

    // auto displays = std::vector<int>{32, 23};
    // for (int i = 0; i < displays.size(); ++i) {
    //     if (i == num) continue;
    //     digitalWrite(displays[i], HIGH);
    // }

    // delayMicroseconds(10);
    // digitalWrite(displays[num], LOW);

    digitalWrite(kSrLatch, LOW);
    for (int i = TOTAL_DISPLAYS - 1; i >= 0; i--) {
        shiftOut(kSrData, kSrClock, MSBFIRST, (i == (int)num) ? 0x01 : 0x02);
    }
    digitalWrite(kSrLatch, HIGH);
}

// ── Clear one screen ──────────────────────────────────────────────
void clearScreen(uint8_t num) {
    selectDisplay(num);
    display.fillScreen(GxEPD_WHITE);
    display.display(false);   // full update for clean clear
}

// ── Render screenConfigs[num] to the physical display ─────────────
void renderScreen(uint8_t num) {
    const DisplayConfig& cfg = screenConfigs[num];
    selectDisplay(num);

    display.fillScreen(cfg.bgColor);

    const uint8_t* f = cfg.font ? cfg.font : u8g2_font_6x13_t_cyrillic;
    u8g2.setFont(f);
    u8g2.setForegroundColor(cfg.textColor);
    u8g2.setBackgroundColor(cfg.bgColor);

    const int maxW  = display.width() - cfg.xPos - 2;
    const int lineH = max(cfg.lineHeight, 8);
    int y = cfg.yStart;

    // UTF-8 / Cyrillic aware pixel width
    auto measureW = [&](const String& s) -> int {
        return (int)u8g2.getUTF8Width(s.c_str());
    };

    // Draw one text line at baseline y, then advance
    auto drawLine = [&](const String& line) {
        if (y >= display.height()) return;
        int drawX = cfg.xPos;
        if (cfg.centerText && line.length() > 0) {
            drawX = max(0, (display.width() - measureW(line)) / 2);
        }
        u8g2.setCursor(drawX, y);
        u8g2.print(line);
        y += lineH;
    };

    // Greedy word-wrap — split by '\n' first, then by spaces
    const String& text = cfg.text;
    int start = 0;
    const int len = (int)text.length();

    while (start <= len && y < display.height()) {
        int nl    = text.indexOf('\n', start);
        if (nl < 0) nl = len;
        String para = text.substring(start, nl);
        start = nl + 1;

        if (!cfg.wrapText || measureW(para) <= maxW) {
            drawLine(para);
            continue;
        }

        String current = "";
        int wstart = 0;
        while (wstart < (int)para.length() && y < display.height()) {
            int sp    = para.indexOf(' ', wstart);
            String word = (sp >= 0) ? para.substring(wstart, sp)
                                    : para.substring(wstart);
            String test = current.length() > 0 ? current + ' ' + word : word;

            if (current.length() > 0 && measureW(test) > maxW) {
                drawLine(current);
                current = word;
            } else {
                current = test;
            }
            wstart = (sp >= 0) ? sp + 1 : (int)para.length();
        }
        if (current.length() > 0) drawLine(current);
    }

    display.display(cfg.partialUpdate);
    lastDisplayUpdate = millis();
}
