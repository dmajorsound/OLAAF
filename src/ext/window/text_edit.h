// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The in-place text field for the timecode, names and sorting words.

#pragma once
#include <string>

#include "state.h"

namespace olaaf {

// The in-place text field, used for the timecode offset, folder and track names, the audio subfolder and the sorting
// rules.
const int IDC_TCEDIT = 1001;

// Opens the text field over `r` with `text`, for one kind of value (see State::editKind); `key` says which folder or
// rule.
void startEdit(State *st, EditKind kind, RECT r, const std::string &text, const std::string &key = {});

// Opens the text field at `r`, where a track's name is drawn, to rename the track.
void renameTrack(State *st, int track, RECT r);

// Closes the text field and, with `apply`, uses what was typed for its kind of value.
void endEdit(State *st, bool apply);

} // namespace olaaf
