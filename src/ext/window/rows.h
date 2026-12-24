// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The rows of the arrange window: which folder or track each line shows, and the conversions between rows, tracks and
// the mouse position.
//
// The arrange window shows rows: folders, the tracks in them, the tracks outside any folder and the drop line for new
// tracks at the bottom. State::order is the order the tracks are shown in, closed folders included, and a track's
// "position" is its index there.

#pragma once
#include <string>

#include "../dialog.h"
#include "state.h"

namespace olaaf {

// Builds the rows and the shown order from the session: each folder with its sub-folders and tracks (when folders are
// on), then the tracks outside any folder, then the drop line.
void buildRows(State *st);

// Returns the shown position of a track, or -1.
int posOfTrack(const State *st, int track);

// Returns the shown track position at row index ri.
int posAtRow(const State *st, int ri);

// Returns the row that shows track position `pos`.
int rowOfPos(const State *st, int pos);

// Opens the closed folder (and the folder around it) that holds a track, when the track is needed: events moved there,
// or Tab.
void openFolderOf(State *st, int track);

// Returns the index of a folder by its key, or -1.
int folderIndex(const Session &s, const std::string &key);

// Returns the folder that moved tracks go into when dropped at `slot`, the line above row `slot`.
std::string dropKey(const State *st, int slot);

// Returns the boundary between rows nearest to device y (0 is above the first row).
int slotAtY(const State *st, int y);

// Returns the row under device y, or -1 outside the lanes.
int rowAtY(const State *st, int y);

} // namespace olaaf
