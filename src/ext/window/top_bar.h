// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The bar on top of the import window.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the bar on top: the brand, the reel tabs, where the AAF lands in REAPER (the timecode offset), notes on missing
// media and the frame rate, and on the right Help, Options, Cancel and Import.
void paintTopBar(State *st, const Gfx &g);

} // namespace olaaf
