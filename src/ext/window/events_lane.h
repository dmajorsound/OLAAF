// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The events of a track in the arrange window: waveforms, fades, names, crossfades, and where dragged events land.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the events of the track shown in row `row` at y, with their crossfades and the track's automation, and
// registers each event for the mouse.
void paintEvents(State *st, const Gfx &g, int row, double y);

// Draws where the dragged events would land, over all rows. Red when the spot is taken.
void paintDropPreview(State *st, const Gfx &g);

} // namespace olaaf
