// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The right-click menus on tracks and events, and what their entries do with an event's file.

#pragma once
#include "state.h"

namespace olaaf {

// "Locate…" for one missing file: its folder is searched for the others too.
void locateOne(State *st, int mi);

// Shift + F: the selected event's file in the Finder / Explorer; Shift + C: its path to the clipboard.
void revealSelected(State *st);

// Shift + C: copies the path of the selected event's file to the clipboard.
void copySelectedPath(State *st);

// Right-click at a point of the window (client coordinates): the track menu on a track name, the file menu on an event.
void rightClick(State *st, POINT p);

} // namespace olaaf
