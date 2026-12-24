// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The parts that handleClick (clicks.h) is made of: one handler for each area of the import window. Each one does what
// the clicked area stands for and returns true, or returns false when the area belongs to another handler.

#pragma once
#include "state.h"

namespace olaaf {

// The arrange view and the bar under it: events, ruler, zoom, playback and where the AAF starts.
bool clickTimeline(State *st, const Hit &hit, POINT at, bool shift);

// A track's header: its switches, the REAPER track it goes on, and the color palette (also a folder's).
bool clickTrack(State *st, const Hit &hit, bool shift);

// The folders in the arrange window and the folder popover, and sorting the tracks into folders.
bool clickFolder(State *st, const Hit &hit);

// The panel with the sorting rules and the track template.
bool clickRules(State *st, const Hit &hit);

// The Options panel, the video and the missing media.
bool clickOptions(State *st, const Hit &hit);

// The AAF tabs, and starting an AAF fresh.
bool clickReel(State *st, const Hit &hit);

} // namespace olaaf
