// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The stereo meter: a goniometer and the correlation of the stereo event that is selected or playing.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// True for a stereo event: an L / R pair of files, or one stereo file used whole.
bool clipIsStereo(State *st, const Clip &c);

// Opens the files of a stereo event for the meter.
void gonioStart(State *st, const Clip &c);

// Reads the stretch just played: the correlation (smoothed) and the points for the goniometer.
void gonioUpdate(State *st);

// Draws the stereo meter panel: the goniometer and the correlation of the stereo event that plays.
void paintGonio(State *st, const Gfx &g);

} // namespace olaaf
