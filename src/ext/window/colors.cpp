// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The colors the windows draw with. They come from the shared theme (theme.h), so they follow the look picked under the
// OLAAF logo; the names here keep the painting code short.

#include "colors.h"

#include <cmath>

#include "../theme.h"

namespace olaaf {

// Mixes two colors; t is the share of b.
COLORREF mixColor(COLORREF a, COLORREF b, double t) { // t = share of b
  auto m = [&](int x, int y) { return (int)std::lround(x + (y - x) * t); };
  return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}

} // namespace olaaf
