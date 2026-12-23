// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What part of the timeline the arrange window shows.

#pragma once
#include "layout.h"
#include "state.h"

namespace olaaf {

// Returns how many seconds one layout pixel of the lanes shows.
inline double secondsPerPixel(const State *st) { return st->viewLen / (kTlr - kTlx); }

// Returns the time (AAF time in seconds) at layout x, and the layout x of a time; both may lie outside the lanes.
inline double timeAtX(const State *st, double x) { return st->viewStart + (x - kTlx) * secondsPerPixel(st); }
inline double xAtTime(const State *st, double time) { return kTlx + (time - st->viewStart) / secondsPerPixel(st); }

// Shows the whole AAF, with a little room on both sides.
void fitView(State *st);

// Scrolls the tracks so that a row is in view, if it isn't; -1 for none.
void scrollToRow(State *st, int row);

// Z: zooms to the selected events (their length fills the lanes) and puts the playhead at their start.
void zoomToSelection(State *st);

// Horizontal zoom by `factor` (< 1 zooms in), keeping the time under layout x `ax` in place.
void zoomBy(State *st, double factor, double ax);

} // namespace olaaf
