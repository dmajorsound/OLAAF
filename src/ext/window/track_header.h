// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The rows of the arrange window without their events: folders, track headers and the line for a new track.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the folder with the index `folder` at y: its color, arrow, name and track count, and its events in small while
// it is closed.
void paintFolderRow(State *st, const Gfx &g, int folder, double y);

// Draws row `row`, the line under the last track where events and tracks can be dropped.
void paintDropRow(State *st, const Gfx &g, int row, double y);

// Draws the header of the track shown in row `row` at y: folder and track color, the switches and the name.
void paintTrackHeader(State *st, const Gfx &g, int row, double y);

} // namespace olaaf
