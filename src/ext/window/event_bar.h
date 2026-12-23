// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The bar under the arrange window with the selected events and what can be done with them.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// The bar under the arrange view: the selected events and what to do with them, or the help line.
void paintEventBar(State *st, const Gfx &g);

} // namespace olaaf
