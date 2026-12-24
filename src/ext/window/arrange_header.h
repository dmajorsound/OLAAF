// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The header row of the arrange window: the corner over the track names, and the ruler with the play and zoom buttons.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the corner over the track names: the track count or the "No audio found" flag, the empty tracks, Sort, Sub
// groups and + Folder.
void paintCorner(State *st, const Gfx &g);

// Draws the ruler with its times and markers, the play button, the automation switch and the zoom. It also keeps the
// shown part of the timeline inside the edit.
void paintRuler(State *st, const Gfx &g);

} // namespace olaaf
