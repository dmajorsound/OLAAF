// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What part of the timeline the arrange window shows.

#pragma once
#include "state.h"

namespace olaaf {

// Z: zooms to the selected events (their length fills the lanes) and puts the playhead at their start.
void zoomToSelection(State *st);

// Horizontal zoom by `factor` (< 1 zooms in), keeping the time under layout x `ax` in place.
void zoomBy(State *st, double factor, double ax);

} // namespace olaaf
