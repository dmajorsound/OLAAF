// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Listening through REAPER's preview: one event or the whole timeline. An event's parts (one file, or the two files of
// an L / R pair) are mixed into one source, so a single preview voice is enough.

#pragma once
#include <vector>

#include "../dialog.h"

namespace olaaf {
namespace preview {

// Plays one event from its start, in place of whatever played. Returns false if REAPER can read none of its files.
bool play(const std::vector<PreviewPart> &parts);

// Plays the whole timeline, every event mixed, from `start` to `end` in timeline seconds. Returns false if there is
// nothing to hear.
bool playTimeline(const std::vector<MixEvent> &events, double start, double end);

// Stops whatever plays.
void stop();

// Returns the seconds played of an event, or the position on the timeline; -1 when stopped. At the end it stops by
// itself.
double position();

} // namespace preview
} // namespace olaaf
