// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What a click does, for every clickable area of the import window.

#pragma once
#include "state.h"

namespace olaaf {

// A click at device x, y: does what the area under the mouse stands for.
void handleClick(State *st, int x, int y, bool shift);

} // namespace olaaf
