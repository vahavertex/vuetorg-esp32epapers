#include "display_epaper_pico.h"
#include "barcode.h"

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

// Truncate a UTF-8 string with "…" so it fits in `maxPx` pixels in the
// currently-selected u8g2 font.
static String fitToPx(const String& s, int maxPx) {
    if ((int)u8g2.getUTF8Width(s.c_str()) <= maxPx) return s;
    String t = s;
    while (t.length() > 1 &&
           (int)u8g2.getUTF8Width((t + "…").c_str()) > maxPx) {
        t.remove(t.length() - 1);
    }
    return t + "…";
}

// Greedy word-wrap at word boundaries. Calls `emit(line, baselineY)` per line.
template <typename Fn>
static void wrapLines(const String& text, int maxPx, int firstY, int lineH,
                      int maxY, Fn emit) {
    int y = firstY;
    int wstart = 0;
    String current = "";
    while (wstart <= (int)text.length() && y <= maxY) {
        int sp = text.indexOf(' ', wstart);
        String word = (sp >= 0) ? text.substring(wstart, sp)
                                : text.substring(wstart);
        String test = current.length() > 0 ? current + ' ' + word : word;
        if (current.length() > 0 &&
            (int)u8g2.getUTF8Width(test.c_str()) > maxPx) {
            emit(current, y);
            y += lineH;
            current = word;
        } else {
            current = test;
        }
        if (sp < 0) break;
        wstart = sp + 1;
    }
    if (current.length() > 0 && y <= maxY) emit(current, y);
}

// ── Product card ──────────────────────────────────────────────────
void renderProduct(uint8_t num, const ProductInfo& p) {
    selectDisplay(num);
    display.fillScreen(GxEPD_WHITE);

    // Empty product → leave the screen blank.
    if (p.name.length() == 0 && p.price.length() == 0 &&
        p.barcode.length() == 0) {
        display.display(false);
        markUpdated(num, "");
        return;
    }

    const int W = display.width();
    const int H = display.height();
    const int margin = 4;

    u8g2.setBackgroundColor(GxEPD_WHITE);

    // ── 1) Name on top — large cyrillic 10×20 ───────────────────
    u8g2.setFont(u8g2_font_10x20_t_cyrillic);
    u8g2.setForegroundColor(GxEPD_BLACK);
    if (p.name.length() > 0) {
        u8g2.setCursor(margin, 18);
        u8g2.print(fitToPx(p.name, W - margin * 2));
    }

    // ── 2) Barcode (right side) ─────────────────────────────────
    int barcodeY = 24;
    int barcodeH = 22;
    int barcodeRight = W - margin;
    int barcodeLeft  = barcodeRight;
    int actualBarcodeW = 0;
    if (p.barcode.length() > 0) {
        int est = code128Width(p.barcode);
        if (est > 0) {
            int drawX = barcodeRight - est;
            if (drawX < margin) drawX = margin;
            actualBarcodeW = drawCode128(drawX, barcodeY, barcodeH, p.barcode);
            barcodeLeft = drawX;

            u8g2.setFont(u8g2_font_5x7_tr);
            u8g2.setForegroundColor(GxEPD_BLACK);
            int labelW = u8g2.getUTF8Width(p.barcode.c_str());
            int labelX = drawX + (actualBarcodeW - labelW) / 2;
            if (labelX < margin) labelX = margin;
            u8g2.setCursor(labelX, barcodeY + barcodeH + 7);
            u8g2.print(p.barcode);
        }
    }

    // ── 3) Price (left side, large) ─────────────────────────────
    // Number rendered with a bold numeric-only font (guaranteed to
    // contain digits). Currency + unit drawn separately right after,
    // so an unsupported currency glyph (e.g. ₽ U+20BD missing in many
    // fonts) doesn't kill the whole line.
    Serial.printf("[Render] price='%s' cur='%s' unit='%s'\n",
                  p.price.c_str(), p.currency.c_str(), p.unit.c_str());

    if (p.price.length() > 0 || p.currency.length() > 0 || p.unit.length() > 0) {
        const int priceY = 50;          // baseline
        int xCursor = margin;
        const int priceRightLimit = (barcodeLeft > margin + 8) ? (barcodeLeft - 6)
                                                               : (W - margin);

        u8g2.setForegroundColor(GxEPD_BLACK);

        // Big number
        if (p.price.length() > 0) {
            u8g2.setFont(u8g2_font_fub25_tn);
            u8g2.setCursor(xCursor, priceY);
            u8g2.print(p.price);
            xCursor += u8g2.getUTF8Width(p.price.c_str()) + 3;
        }

        // Suffix: " <currency>/<unit>" — small cyrillic font, baseline-aligned
        if (xCursor < priceRightLimit &&
            (p.currency.length() > 0 || p.unit.length() > 0)) {
            String suffix;
            if (p.currency.length() > 0) suffix += p.currency;
            if (p.unit.length() > 0)     suffix += String("/") + p.unit;

            u8g2.setFont(u8g2_font_8x13_t_cyrillic);
            int maxUnitW = priceRightLimit - xCursor;
            u8g2.setCursor(xCursor, priceY);
            u8g2.print(fitToPx(suffix, maxUnitW));
        }
    }

    // ── 4) Origin + item number row ─────────────────────────────
    int yMeta = 78;
    u8g2.setForegroundColor(GxEPD_BLACK);

    if (p.origin.length() > 0) {
        u8g2.setFont(u8g2_font_6x12_t_cyrillic);
        String s = String("Произв-во: ") + p.origin;
        int maxLeftW = (W / 2) - margin - 4;
        u8g2.setCursor(margin, yMeta);
        u8g2.print(fitToPx(s, maxLeftW));
    }
    if (p.itemNumber.length() > 0) {
        u8g2.setFont(u8g2_font_6x12_t_cyrillic);
        String s = String("№ ") + p.itemNumber;
        int xRight = W / 2 + 4;
        int maxRightW = W - xRight - margin;
        u8g2.setCursor(xRight, yMeta);
        u8g2.print(fitToPx(s, maxRightW));
    }

    // ── 5) Description (wrapped at the bottom) ──────────────────
    if (p.description.length() > 0) {
        u8g2.setFont(u8g2_font_6x12_t_cyrillic);
        u8g2.setForegroundColor(GxEPD_BLACK);
        int yStart = yMeta + 13;
        const int lineH = 12;
        wrapLines(p.description, W - margin * 2, yStart, lineH, H - 2,
                  [&](const String& line, int yLine) {
                      u8g2.setCursor(margin, yLine);
                      u8g2.print(line);
                  });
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
