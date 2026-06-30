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
// Layout goal: name + price must be legible from across the aisle, so they
// get almost the whole panel. The barcode and fine print (origin / item №)
// are squeezed into a thin strip along the bottom edge.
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
    const int nameMaxW = W - margin * 2;

    u8g2.setBackgroundColor(GxEPD_WHITE);

    // ── 1) Name on top — biggest cyrillic font that fits in ≤2 lines ──
    // Auto-size: try large fonts first and step down until the (optionally
    // wrapped) name fits the width and the upper ~55% of the panel. Short
    // names stay huge; long names shrink/wrap instead of being clipped.
    u8g2.setForegroundColor(GxEPD_BLACK);
    int nameBottom = margin;
    if (p.name.length() > 0) {
        const uint8_t* nameCands[] = {
            u8g2_font_inr30_t_cyrillic, u8g2_font_inr24_t_cyrillic,
            u8g2_font_10x20_t_cyrillic, u8g2_font_8x13_t_cyrillic,
        };
        const int nNameCand     = sizeof(nameCands) / sizeof(nameCands[0]);
        const int nameZoneMaxH  = ((H - 32) - margin) * 11 / 20;  // ~55% of panel

        const uint8_t* nf = nameCands[nNameCand - 1];
        String l1, l2;
        int nAsc = 0, nLineH = 0;
        for (int i = 0; i < nNameCand; i++) {
            u8g2.setFont(nameCands[i]);
            const int asc   = u8g2.getFontAscent();
            const int lineH = asc - u8g2.getFontDescent() + 3;

            // Greedily pack words onto line 1; whatever is left goes to line 2.
            String first = "", second = "";
            int pos = 0; String curw = "";
            while (pos < (int)p.name.length()) {
                int sp   = p.name.indexOf(' ', pos);
                int wend = (sp >= 0) ? sp : (int)p.name.length();
                String word = p.name.substring(pos, wend);
                String test = curw.length() ? curw + " " + word : word;
                if (curw.length() && (int)u8g2.getUTF8Width(test.c_str()) > nameMaxW)
                    break;                 // word starts the next line
                curw = test;
                pos  = wend + 1;
            }
            first = curw;
            if (pos < (int)p.name.length()) second = p.name.substring(pos);

            const int  lines = second.length() > 0 ? 2 : 1;
            const bool fitsW = (int)u8g2.getUTF8Width(first.c_str())  <= nameMaxW &&
                               (int)u8g2.getUTF8Width(second.c_str()) <= nameMaxW;
            const bool last  = (i == nNameCand - 1);
            if (last || (fitsW && lines * lineH <= nameZoneMaxH)) {
                nf = nameCands[i]; nAsc = asc; nLineH = lineH;
                l1 = first; l2 = second;
                break;
            }
        }

        u8g2.setFont(nf);
        const int lines = l2.length() > 0 ? 2 : 1;
        int y = margin + nAsc;
        String s1 = fitToPx(l1, nameMaxW);
        u8g2.setCursor(max(margin, (W - (int)u8g2.getUTF8Width(s1.c_str())) / 2), y);
        u8g2.print(s1);
        if (l2.length() > 0) {
            y += nLineH;
            String s2 = fitToPx(l2, nameMaxW);
            u8g2.setCursor(max(margin, (W - (int)u8g2.getUTF8Width(s2.c_str())) / 2), y);
            u8g2.print(s2);
        }
        nameBottom = margin + lines * nLineH;
    }

    // ── 2) Bottom strip: barcode (right) + fine print (left) ────
    const int barH       = 22;
    const int barLabelY  = H - 2;          // digit label baseline
    const int barBottom  = barLabelY - 8;
    const int barTop     = barBottom - barH;
    const int stripTop   = barTop;         // top of the bottom strip
    int barcodeLeft = W;                   // updated when a barcode is drawn

    if (p.barcode.length() > 0) {
        int est = code128Width(p.barcode);
        if (est > 0) {
            int drawX = W - margin - est;
            if (drawX < margin) drawX = margin;
            int actualW = drawCode128(drawX, barTop, barH, p.barcode);
            barcodeLeft = drawX;

            u8g2.setFont(u8g2_font_5x7_tr);
            u8g2.setForegroundColor(GxEPD_BLACK);
            int labelW = u8g2.getUTF8Width(p.barcode.c_str());
            int labelX = drawX + (actualW - labelW) / 2;
            if (labelX < margin) labelX = margin;
            u8g2.setCursor(labelX, barLabelY);
            u8g2.print(p.barcode);
        }
    }

    // Origin + item number, stacked to the left of the barcode.
    int metaMaxX = (barcodeLeft < W) ? (barcodeLeft - 6) : (W - margin);
    int metaW    = metaMaxX - margin;
    if (metaW > 24) {
        u8g2.setFont(u8g2_font_6x12_t_cyrillic);
        u8g2.setForegroundColor(GxEPD_BLACK);
        int my = barTop + 10;
        if (p.origin.length() > 0) {
            u8g2.setCursor(margin, my);
            u8g2.print(fitToPx(String("Произв-во: ") + p.origin, metaW));
            my += 12;
        }
        if (p.itemNumber.length() > 0 && my <= H - 2) {
            u8g2.setCursor(margin, my);
            u8g2.print(fitToPx(String("№ ") + p.itemNumber, metaW));
        }
    }

    // ── 3) Price — the headline: as big as fits ─────────────────
    // Drawn in BLACK: the red plane of this panel doesn't render reliably, so
    // a red price came out invisible. Black is high-contrast on white anyway.
    // Number uses a bold numeric-only font (guaranteed to contain digits +
    // decimal point). Currency + unit are drawn separately right after, so an
    // unsupported currency glyph (e.g. ₽ U+20BD) can't kill the whole line.
    Serial.printf("[Render] price='%s' cur='%s' unit='%s'\n",
                  p.price.c_str(), p.currency.c_str(), p.unit.c_str());

    int priceBlockBottom = nameBottom;     // for optional description below
    if (p.price.length() > 0 || p.currency.length() > 0 || p.unit.length() > 0) {
        const int priceTop = nameBottom + 4;
        const int avail    = (stripTop - 2) - priceTop;

        // Suffix " <currency>/<unit>" in a bold cyrillic font.
        String suffix;
        if (p.currency.length() > 0) suffix += p.currency;
        if (p.unit.length() > 0)     suffix += String("/") + p.unit;
        const uint8_t* sufFont = u8g2_font_10x20_t_cyrillic;
        int sufW = 0;
        if (suffix.length() > 0) {
            u8g2.setFont(sufFont);
            sufW = u8g2.getUTF8Width(suffix.c_str());
        }
        const int gap = (p.price.length() > 0 && suffix.length() > 0) ? 6 : 0;

        // Pick the biggest numeric font that fits both height and width.
        const uint8_t* candidates[] = {
            u8g2_font_fub42_tn, u8g2_font_fub35_tn, u8g2_font_fub30_tn,
            u8g2_font_fub25_tn, u8g2_font_fub20_tn, u8g2_font_fub17_tn,
        };
        const int nCand = sizeof(candidates) / sizeof(candidates[0]);
        const uint8_t* pf = candidates[nCand - 1];
        int numW = 0, pAscent = 0, pH = 0;
        for (int i = 0; i < nCand; i++) {
            u8g2.setFont(candidates[i]);
            // The Adafruit-GFX u8g2 wrapper has no getMaxCharHeight(); derive
            // total height from ascent − descent (descent is negative).
            int asc = u8g2.getFontAscent();
            int h   = asc - u8g2.getFontDescent();
            int nw  = p.price.length() > 0 ? u8g2.getUTF8Width(p.price.c_str()) : 0;
            bool last = (i == nCand - 1);
            if (last || (h <= avail && nw + gap + sufW <= nameMaxW)) {
                pf = candidates[i];
                numW = nw;
                pH = h;
                pAscent = asc;
                break;
            }
        }

        const int baseY = priceTop + pAscent + 2;
        const int total = numW + gap + sufW;
        int startX = (W - total) / 2;
        if (startX < margin) startX = margin;

        u8g2.setForegroundColor(GxEPD_BLACK);
        if (p.price.length() > 0) {
            u8g2.setFont(pf);
            u8g2.setCursor(startX, baseY);
            u8g2.print(p.price);
        }
        if (suffix.length() > 0) {
            u8g2.setFont(sufFont);
            u8g2.setCursor(startX + numW + gap, baseY);  // baseline-aligned
            u8g2.print(suffix);
        }
        priceBlockBottom = baseY + (pH - pAscent);
    }

    // ── 4) Description — only if there is room above the strip ──
    if (p.description.length() > 0 && priceBlockBottom + 14 <= stripTop) {
        u8g2.setFont(u8g2_font_6x12_t_cyrillic);
        u8g2.setForegroundColor(GxEPD_BLACK);
        wrapLines(p.description, nameMaxW, priceBlockBottom + 12, 12, stripTop - 2,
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
