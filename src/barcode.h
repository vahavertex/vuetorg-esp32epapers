#pragma once

#include <Arduino.h>

// Code 128 Subset C barcode renderer.
// Accepts strings of digits only (0-9). Odd-length input is auto-padded
// with a leading zero. Module width is 1 px.
//
// Returns the actual width drawn in pixels, or 0 if the input is invalid
// (non-numeric or empty).
int drawCode128(int x, int y, int height, const String& digits);

// Compute the rendered width without drawing — useful for centering.
int code128Width(const String& digits);
