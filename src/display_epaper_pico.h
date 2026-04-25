#pragma once

#include <Arduino.h>
#include <GxEPD2_3C.h>

#define U8G2_FOR_ADAFRUIT_GFX_NO_FONTS
#include <U8g2_for_Adafruit_GFX.h> // Should be first!!! Damn
// #include <U8g2lib.h>


// #include "fonts/U8g2_for_Adafruit_sGFX.h"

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

// ── Globals (defined in display_epaper_pico.cpp) ──────────────────
extern GxEPD2_3C<GxEPD2_213_Z98c, GxEPD2_213_Z98c::HEIGHT> display;
extern U8G2_FOR_ADAFRUIT_GFX u8g2;
extern DisplayConfig  screenConfigs[TOTAL_DISPLAYS];
extern unsigned long  lastDisplayUpdate;
extern uint8_t        currentDisplay;

// ── API ───────────────────────────────────────────────────────────
const uint8_t* getFontByName(const String& name);
void initDisplay();
void selectDisplay(uint8_t num);
void clearScreen(uint8_t num);
void renderScreen(uint8_t num);
