// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The mouse in the import window: pressing, dragging, releasing and the wheel. A release without a drag is a click
// (clicks.h).

#pragma once
#include "state.h"

namespace olaaf {

// The left button goes down at `p` (device pixels): starts what can be dragged from there.
void mouseDown(State *st, POINT p);

// The mouse moves to `p`: goes on with the drag, or shows the hint for what is under it.
void mouseMove(State *st, POINT p);

// The left button goes up at `p`: ends the drag, or is a click. The window may be closed after this.
void mouseUp(State *st, POINT p);

// The wheel turns by `delta` with the mouse at `p`: scrolls the open list or the tracks, moves through time with Shift
// and zooms with Alt / Option.
void mouseWheel(State *st, int delta, POINT p);

// The wheel is pushed sideways: moves through time.
void mouseWheelSideways(State *st, int delta);

} // namespace olaaf
