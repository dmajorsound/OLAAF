// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The OLAAF mark, name and version at the top left, and the look menu that opens under it.

#pragma once
#include <string>

#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the look menu (System, Dark, Light) under the OLAAF logo, in the import and the start window; a click on the
// logo opens it.
void paintThemeMenu(State *st, const Gfx &g);

// A pick from the look menu: the look changes at once and is kept for both windows.
void pickTheme(State *st, int m);

// Draws the OLAAF mark, name and version at the top left, centered on `mid`, and registers them: a click opens the look
// menu. Returns their right edge.
double paintBrandButton(State *st, const Gfx &g, double mid, std::string tip);

} // namespace olaaf
