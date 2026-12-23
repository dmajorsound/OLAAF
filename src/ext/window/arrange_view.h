// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The arrange window: the ruler, the folders and tracks with their events, and the scrollbars.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the arrange window: the header row with the track count, Sort and + Folder, the zoom buttons, the ruler, the
// track headers with their switches, the lanes with their events (waveforms, fades, gain, names), automation, markers,
// the playhead, the drop line and the scrollbars.
void paintArrange(State *st, const Gfx &g);

} // namespace olaaf
