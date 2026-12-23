// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Locating missing media by hand, and reading the waveforms of what was found.

#pragma once
#include "state.h"

namespace olaaf {

// Starts reading the waveforms of the shown AAF's media in the background; the window shows them as they arrive.
void startWaveforms(State *st);

// "Locate…" for one missing file: its folder is searched for the others too.
void locateOne(State *st, int media);

// "Search for files…": every missing file is looked for in a folder chosen by hand, and in its subfolders.
void locateFolder(State *st);

} // namespace olaaf
