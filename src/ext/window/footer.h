// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The footer: the hint for what is under the mouse, the progress of background work and dmajorsound on the right.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// The footer: what the thing under the mouse does (or a general hint), dmajorsound on the right.
void paintFooter(State *st, const Gfx &g);

} // namespace olaaf
