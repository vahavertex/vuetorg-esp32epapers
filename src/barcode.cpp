#include "barcode.h"
#include "display_epaper_pico.h"

// Code 128 patterns: 107 codes × 6 widths each (bar/space alternating, starting with bar).
// All entries sum to 11 modules, except the special STOP code 106 which adds an extra
// 2-module bar after these 6 elements (total 13 modules).
static const uint8_t kPat[107][6] PROGMEM = {
    {2,1,2,2,2,2},{2,2,2,1,2,2},{2,2,2,2,2,1},
    {1,2,1,2,2,3},{1,2,1,3,2,2},{1,3,1,2,2,2},
    {1,2,2,2,1,3},{1,2,2,3,1,2},{1,3,2,2,1,2},
    {2,2,1,2,1,3},{2,2,1,3,1,2},{2,3,1,2,1,2},
    {1,1,2,2,3,2},{1,2,2,1,3,2},{1,2,2,2,3,1},
    {1,1,3,2,2,2},{1,2,3,1,2,2},{1,2,3,2,2,1},
    {2,2,3,2,1,1},{2,2,1,1,3,2},{2,2,1,2,3,1},
    {2,1,3,2,1,2},{2,2,3,1,1,2},{3,1,2,1,3,1},
    {3,1,1,2,2,2},{3,2,1,1,2,2},{3,2,1,2,2,1},
    {3,1,2,2,1,2},{3,2,2,1,1,2},{3,2,2,2,1,1},
    {2,1,2,1,2,3},{2,1,2,3,2,1},{2,3,2,1,2,1},
    {1,1,1,3,2,3},{1,3,1,1,2,3},{1,3,1,3,2,1},
    {1,1,2,3,1,3},{1,3,2,1,1,3},{1,3,2,3,1,1},
    {2,1,1,3,1,3},{2,3,1,1,1,3},{2,3,1,3,1,1},
    {1,1,2,1,3,3},{1,1,2,3,3,1},{1,3,2,1,3,1},
    {1,1,3,1,2,3},{1,1,3,3,2,1},{1,3,3,1,2,1},
    {3,1,3,1,2,1},{2,1,1,3,3,1},{2,3,1,1,3,1},
    {2,1,3,1,1,3},{2,1,3,3,1,1},{2,1,3,1,3,1},
    {3,1,1,1,2,3},{3,1,1,3,2,1},{3,3,1,1,2,1},
    {3,1,2,1,1,3},{3,1,2,3,1,1},{3,3,2,1,1,1},
    {3,1,4,1,1,1},{2,2,1,4,1,1},{4,3,1,1,1,1},
    {1,1,1,2,2,4},{1,1,1,4,2,2},{1,2,1,1,2,4},
    {1,2,1,4,2,1},{1,4,1,1,2,2},{1,4,1,2,2,1},
    {1,1,2,2,1,4},{1,1,2,4,1,2},{1,2,2,1,1,4},
    {1,2,2,4,1,1},{1,4,2,1,1,2},{1,4,2,2,1,1},
    {2,4,1,2,1,1},{2,2,1,1,1,4},{4,1,3,1,1,1},
    {2,4,1,1,1,2},{1,3,4,1,1,1},{1,1,1,2,4,2},
    {1,2,1,1,4,2},{1,2,1,2,4,1},{1,1,4,2,1,2},
    {1,2,4,1,1,2},{1,2,4,2,1,1},{4,1,1,2,1,2},
    {4,2,1,1,1,2},{4,2,1,2,1,1},{2,1,2,1,4,1},
    {2,1,4,1,2,1},{4,1,2,1,2,1},{1,1,1,1,4,3},
    {1,1,1,3,4,1},{1,3,1,1,4,1},{1,1,4,1,1,3},
    {1,1,4,3,1,1},{4,1,1,1,1,3},{4,1,1,3,1,1},
    {1,1,3,1,4,1},{1,1,4,1,3,1},{3,1,1,1,4,1},
    {4,1,1,1,3,1},{2,1,1,4,1,2},{2,1,1,2,1,4},
    {2,1,1,2,3,2},{2,3,3,1,1,1}
};

static constexpr uint8_t kStartC = 105;
static constexpr uint8_t kStopCode = 106;
static constexpr int kMaxCodes  = 64;  // start + ~30 pairs + checksum + stop

// Encode digits → array of Code 128 codes. Returns count, 0 if invalid.
static int encodeC(const String& digits, uint8_t* out, int outCap) {
    if (digits.length() == 0) return 0;
    for (size_t i = 0; i < digits.length(); i++) {
        if (digits[i] < '0' || digits[i] > '9') return 0;
    }

    String d = digits;
    if (d.length() % 2 == 1) d = String("0") + d;

    int n = 0;
    if (n >= outCap) return 0;
    out[n++] = kStartC;

    int sum    = kStartC;
    int weight = 1;
    for (size_t i = 0; i < d.length(); i += 2) {
        if (n >= outCap) return 0;
        int v = (d[i] - '0') * 10 + (d[i+1] - '0');
        out[n++] = (uint8_t)v;
        sum += v * weight;
        weight++;
    }
    if (n + 2 > outCap) return 0;
    out[n++] = (uint8_t)(sum % 103);
    out[n++] = kStopCode;
    return n;
}

int code128Width(const String& digits) {
    uint8_t codes[kMaxCodes];
    int n = encodeC(digits, codes, kMaxCodes);
    if (n == 0) return 0;
    return n * 11 + 2;  // 11 modules per code + 2 trailing bar of stop
}

int drawCode128(int x, int y, int height, const String& digits) {
    uint8_t codes[kMaxCodes];
    int n = encodeC(digits, codes, kMaxCodes);
    if (n == 0) return 0;

    int xx = x;
    for (int i = 0; i < n; i++) {
        bool ink = true;  // each pattern starts with a bar
        for (int j = 0; j < 6; j++) {
            uint8_t w = pgm_read_byte(&kPat[codes[i]][j]);
            if (ink) {
                display.fillRect(xx, y, w, height, GxEPD_BLACK);
            }
            xx += w;
            ink = !ink;
        }
    }
    // Stop code's trailing 2-module bar
    display.fillRect(xx, y, 2, height, GxEPD_BLACK);
    xx += 2;
    return xx - x;
}
