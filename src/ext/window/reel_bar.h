// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The tabs in the bar on top: one per AAF when several are open, with + to add more.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// The hint of every + that adds AAFs.
extern const char *const kAddReelTip;

// Draws a tab for each of the open AAFs between left and right, centered on `mid`, then the + and the switch for same
// or own tracks. What does not fit gets shorter, and at last only the tabs around the shown one are left.
void paintReelBar(State *st, const Gfx &g, double left, double right, double mid);

} // namespace olaaf
