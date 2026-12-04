#pragma once

#include <Arduino.h>
#include <GxEPD2_3C.h>
#include <U8g2_for_Adafruit_GFX.h>

// ── E-paper SPI ───────────────────────────────────────────────────
static constexpr int kEpdCs   = 5;
static constexpr int kEpdDc   = 17;
static constexpr int kEpdRst  = 16;
static constexpr int kEpdBusy = 4;

// ── 74HC595 shift register ────────────────────────────────────────
static constexpr int kSrData  = 27;
static constexpr int kSrClock = 26;
static constexpr int kSrLatch = 25;

#ifndef TOTAL_DISPLAYS
#define TOTAL_DISPLAYS 3
#endif

// ── Per-screen config (text + layout) ────────────────────────────
struct DisplayConfig {
    String          text          = "";
    const uint8_t*  font          = nullptr;  // U8g2 font (null → default)
    String          fontName      = "f6x10";
    uint16_t        textColor     = 0x0000;   // GxEPD_BLACK
    uint16_t        bgColor       = 0xFFFF;   // GxEPD_WHITE
    int             lineHeight    = 13;
    int             xPos          = 2;
    int             yStart        = 12;       // U8g2 baseline Y
    bool            centerText    = false;
    bool            wrapText      = true;
    bool            partialUpdate = true;
};

// // ── Per-screen runtime state (for /status reporting) ─────────────
// struct ScreenState {
//     unsigned long lastUpdateMs = 0;  // millis() of last successful render
//     uint32_t      updateCount  = 0;
//     String        kind         = ""; // "text" | "product" | "image" | ""
// };

// В display_epaper_pico.h в struct ScreenState:
struct ScreenState {
    unsigned long lastUpdateMs = 0;  // millis() of last successful render
    uint32_t      updateCount  = 0;
    String        kind         = ""; // "text" | "product" | "image" | ""
    String        contentHash  = ""; // last rendered product hash
};

// ── Globals (defined in display_epaper_pico.cpp) ──────────────────
extern GxEPD2_3C<GxEPD2_213_Z98c, GxEPD2_213_Z98c::HEIGHT> display;
extern U8G2_FOR_ADAFRUIT_GFX u8g2;
extern DisplayConfig  screenConfigs[TOTAL_DISPLAYS];
extern ScreenState    screenStates[TOTAL_DISPLAYS];
extern unsigned long  lastDisplayUpdate;
extern uint8_t        currentDisplay;

// ── Product card ──────────────────────────────────────────────────
struct ProductInfo {
    String name;
    String price;        // numeric portion only (e.g. "37.00")
    String currency;     // e.g. "₽", "руб", "$"
    String unit;         // e.g. "кг", "шт", "л"
    String description;
    String barcode;      // digits only, rendered as Code 128 Subset C
    String origin;       // "место производства"
    String itemNumber;   // "№ позиции"
};

// ── API ───────────────────────────────────────────────────────────
const uint8_t* getFontByName(const String& name);
void initDisplay();
void selectDisplay(uint8_t num);
void clearScreen(uint8_t num);
void renderScreen(uint8_t num);

// Render the product card on screen `num`. Layout (250×122 landscape),
// tuned so name + price read from a distance:
//   top:    name — large cyrillic, wraps to up to 2 lines
//   middle: price — biggest numeric font that fits, centered, in RED
//   bottom: barcode (right, digits below) + origin / item № (left, fine print)
//           description fills any leftover middle space
// Empty product (no name/price/barcode) clears the screen.
void renderProduct(uint8_t num, const ProductInfo& p);

// Render a 1-bit-per-pixel bitmap on screen `num`.
//   bw  : ceil(w*h/8) bytes, MSB-first, 1 = black
//   red : optional second plane (nullptr if none), 1 = red
// Bitmap is centered if smaller than the panel, cropped if larger.
void renderBitmap(uint8_t num,
                  uint16_t w, uint16_t h,
                  const uint8_t* bw,
                  const uint8_t* red /* nullable */);
