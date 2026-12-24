// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The list of missing media, with buttons to locate them.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

const size_t kMissRows = 9; // missing files shown at once; the wheel or the bar scrolls the rest

// Draws the list of missing files with a Locate button for each; it closes by itself once nothing is missing.
void paintMissing(State *st, const Gfx &g);

} // namespace olaaf
