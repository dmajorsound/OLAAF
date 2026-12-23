// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Moving: events to other tracks, tracks into folders and the selection from track to track.

#pragma once
#include <string>

#include "state.h"

namespace olaaf {

// Tab / Shift+Tab: the next / previous track (as shown).
void trackStep(State *st, int dir);

// Where the selection really goes when moved by `delta` tracks: on a taken spot it goes on in the same direction to the
// next track that is free there (below the last track: a new one). 0 = no free track (upwards).
int freeDelta(State *st, int delta, std::string *note);

// Moves the selection by `delta` tracks in the order the tracks are shown; below the last track new tracks are added
// (outside any folder, so they show up at the bottom).
void moveSelectionBy(State *st, int delta);

// Moves the selected tracks to `slot` (between two rows): into the folder there, in that order.
void dropTracks(State *st, int slot);

// Shown track position under device y (rows above / below the window clamp).
int posAtY(State *st, int y);

} // namespace olaaf
