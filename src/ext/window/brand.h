// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The OLAAF mark, name and version at the top left, and the look menu that opens under it.

#pragma once
#include <algorithm>

#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the look menu (System, Dark, Light) under the OLAAF logo, in the import and the start window; a click on the
// logo opens it.
void paintThemeMenu(State *st, const Gfx &g);

// A pick from the look menu: the look changes at once and is kept for both windows.
void pickTheme(State *st, int m);

// Returns the right edge of the brand (mark and name) at the top left.
inline double brandRight(State *st, const Gfx &g) {
  return 56 + std::max(60.0, std::min(90.0, g.width(st->fWord, "OLAAF")));
}

// Draws the OLAAF mark, the name and the version at the top left, centered on `mid`.
void paintBrand(State *st, const Gfx &g, double mid);

} // namespace olaaf
