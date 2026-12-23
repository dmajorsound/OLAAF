// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The colors the windows draw with. They come from the shared theme (theme.h), so they follow the look picked under the
// OLAAF logo; the names here keep the painting code short.

#pragma once
#include <cstdint>

#include "../theme.h"

namespace olaaf {

// The colors come from the shared theme (theme.h), so they follow the look picked under the OLAAF logo.
#define kFace (theme().face)
#define kPanel (theme().panel)
#define kLine (theme().line)
#define kSoft (theme().soft)
#define kMute (theme().mute)
#define kInk (theme().ink)
#define kBlue (theme().blue)
#define kBlueSoft (theme().blueSoft)
#define kRed (theme().red)

const COLORREF kWhiteFixed = RGB(0xff, 0xff, 0xff);

// Text on the blue accent: white in light mode, near-black on the brighter dark-mode blue.
#define kWhite (olaaf::darkTheme() ? RGB(0x12, 0x1a, 0x26) : kWhiteFixed)
#define kWarn ((COLORREF)(olaaf::darkTheme() ? RGB(0xf0, 0xb2, 0x4a) : RGB(0xc7, 0x7c, 0x0e)))
#define kPop (olaaf::darkTheme() ? mixColor(kPanel, kInk, 0.05) : kPanel) // light: white like the window
#define kFadeLine (mixColor(kInk, kPanel, 0.45))                          // fade curves: quieter than text
#define kCounterBg kPanel
#define kCounterInk kBlue

// The ten track colors offered in the color popover (0xRRGGBB).
const uint32_t kPalette[10] = {0x5580d4, 0x1F9A8A, 0x4E8F3A, 0xB8962E, 0xD9822B,
                               0xC8423B, 0xB0457E, 0x7A5AC8, 0x6B7480, 0x2B3440};

// Converts 0xRRGGBB to a Windows COLORREF.
inline COLORREF rgbToRef(uint32_t c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }

// Mixes two colors; t is the share of b.
COLORREF mixColor(COLORREF a, COLORREF b, double t);

} // namespace olaaf
