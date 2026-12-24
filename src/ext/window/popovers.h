// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The popovers of a track: its folder, the REAPER track it goes on and its color.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Returns the device rectangle of folder i's name in the folder popover, for renaming it in place.
RECT folderNameRect(State *st, int i);

// Draws the folder popover for a track: every folder to put it in, none, and a new folder.
void paintFolderPopover(State *st, const Gfx &g);

// Draws the "put on" popover for a track: a new track, or one of the open REAPER project's tracks, and whether its
// automation is overwritten.
void paintDestPopover(State *st, const Gfx &g);

// Draws the color popover for a track or a folder: the ten colors, a custom color and none.
void paintPalette(State *st, const Gfx &g);

} // namespace olaaf
