// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What the start window shows. Its behavior is in start_window.h.

#pragma once
#include "state.h"

namespace olaaf {

const double kStartW = 760, kStartH = 540; // the start window's size in layout pixels

// Paints the start window: the brand, the three steps, the file types, the recent AAFs, the button and the footer.
void paintStart(State *st, HDC dc);

} // namespace olaaf
