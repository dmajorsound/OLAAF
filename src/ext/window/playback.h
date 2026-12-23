// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Listening in the import window: one event or the whole timeline.

#pragma once
#include "state.h"

namespace olaaf {

// Stops listening; the timeline playhead goes back to where it started, as in REAPER.
void stopPlay(State *st);

// Listen to the timeline from the playhead: every imported event, mixed.
void toggleTimeline(State *st);

// Listen to the selected event (both files of an L / R pair).
void togglePlay(State *st);

} // namespace olaaf
