#include "display_epaper_pico.h"

// ── Hardware objects ──────────────────────────────────────────────
GxEPD2_3C<GxEPD2_213_Z98c, GxEPD2_213_Z98c::HEIGHT> display(
    GxEPD2_213_Z98c(kEpdCs, kEpdDc, kEpdRst, kEpdBusy));

U8G2_FOR_ADAFRUIT_GFX u8g2;

// ── State ─────────────────────────────────────────────────────────
DisplayConfig screenConfigs[TOTAL_DISPLAYS];
ScreenState   screenStates[TOTAL_DISPLAYS];
unsigned long lastDisplayUpdate = 0;
uint8_t       currentDisplay    = 0;

// ── Font registry ─────────────────────────────────────────────────
// Fonts with _t_cyrillic suffix support UTF-8 Russian text natively.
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
    Serial.printf("[Display] select(%u)\n", num);
    currentDisplay = num;

    digitalWrite(kSrLatch, LOW);
    for (int i = TOTAL_DISPLAYS - 1; i >= 0; i--) {
        shiftOut(kSrData, kSrClock, MSBFIRST, (i == (int)num) ? 0x01 : 0x02);
    }
    digitalWrite(kSrLatch, HIGH);
}

static void markUpdated(uint8_t num, const char* kind) {
    if (num >= TOTAL_DISPLAYS) return;
    screenStates[num].lastUpdateMs = millis();
    screenStates[num].updateCount++;
    screenStates[num].kind = kind;
    lastDisplayUpdate = millis();
}
 
// ── Clear one screen ──────────────────────────────────────────────
void clearScreen(uint8_t num) {
    selectDisplay(num);
    display.fillScreen(GxEPD_WHITE);
    display.display(false);
    markUpdated(num, "");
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

    auto measureW = [&](const String& s) -> int {
        return (int)u8g2.getUTF8Width(s.c_str());
    };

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

    const String& text = cfg.text;
    int start = 0;
    const int len = (int)text.length();

    while (start <= len && y < display.height()) {
        int nl = text.indexOf('\n', start);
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
            int sp = para.indexOf(' ', wstart);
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
    markUpdated(num, "text");
}

// ── Product card ──────────────────────────────────────────────────
void renderProduct(uint8_t num,
                   const String& name,
                   const String& price,
                   const String& description) {
    selectDisplay(num);
    display.fillScreen(GxEPD_WHITE);

    const int W = display.width();
    const int H = display.height();
    const int margin = 4;

    // Name on top — bold-ish 8x13 cyrillic
    u8g2.setFont(u8g2_font_8x13B_tf);
    u8g2.setForegroundColor(GxEPD_BLACK);
    u8g2.setBackgroundColor(GxEPD_WHITE);
    int yName = 14;
    {
        int maxW = W - margin * 2;
        String shown = name;
        while (shown.length() > 0 &&
               (int)u8g2.getUTF8Width(shown.c_str()) > maxW) {
            shown.remove(shown.length() - 1);
        }
        u8g2.setCursor(margin, yName);
        u8g2.print(shown);
    }

    // Price — large, RED, right-aligned
    u8g2.setFont(u8g2_font_helvB18_tf);
    u8g2.setForegroundColor(GxEPD_RED);
    int priceW = u8g2.getUTF8Width(price.c_str());
    int yPrice = yName + 32;
    if (yPrice > H - 4) yPrice = H - 4;
    int xPrice = max(margin, W - priceW - margin);
    u8g2.setCursor(xPrice, yPrice);
    u8g2.print(price);

    // Description — small, wrapped, below price
    u8g2.setFont(u8g2_font_6x12_t_cyrillic);
    u8g2.setForegroundColor(GxEPD_BLACK);
    int yDesc = yPrice + 14;
    const int lineH = 11;
    const int maxW = W - margin * 2;

    auto measureW = [&](const String& s) {
        return (int)u8g2.getUTF8Width(s.c_str());
    };

    String para = description;
    int wstart = 0;
    String current = "";
    while (wstart <= (int)para.length() && yDesc < H) {
        int sp = para.indexOf(' ', wstart);
        String word = (sp >= 0) ? para.substring(wstart, sp)
                                : para.substring(wstart);
        String test = current.length() > 0 ? current + ' ' + word : word;
        if (current.length() > 0 && measureW(test) > maxW) {
            u8g2.setCursor(margin, yDesc);
            u8g2.print(current);
            yDesc += lineH;
            current = word;
        } else {
            current = test;
        }
        if (sp < 0) break;
        wstart = sp + 1;
    }
    if (current.length() > 0 && yDesc < H) {
        u8g2.setCursor(margin, yDesc);
        u8g2.print(current);
    }

    display.display(false);  // full update — colors involved
    markUpdated(num, "product");
}

// ── Raw bitmap ────────────────────────────────────────────────────
void renderBitmap(uint8_t num,
                  uint16_t w, uint16_t h,
                  const uint8_t* bw,
                  const uint8_t* red) {
    selectDisplay(num);
    display.fillScreen(GxEPD_WHITE);

    const int W = display.width();
    const int H = display.height();
    const int x = (w < W) ? (W - w) / 2 : 0;
    const int y = (h < H) ? (H - h) / 2 : 0;

    if (bw) {
        display.drawBitmap(x, y, bw, w, h, GxEPD_BLACK);
    }
    if (red) {
        display.drawBitmap(x, y, red, w, h, GxEPD_RED);
    }

    display.display(false);
    markUpdated(num, "image");
}
