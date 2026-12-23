// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The edits of the import window that are not moves: undo and redo, mute and remove, stereo pairs, and keeping choices
// when the tracks are rebuilt.

#pragma once
#include <functional>

#include "state.h"

namespace olaaf {

// Keeps the tracks, folders and selection as they are, before an edit, as an undo step (at most 100).
void pushUndo(State *st);

// Undoes or redoes one edit and closes whatever was open for the edited tracks.
void undoRedo(State *st, bool isUndo);

// M: mutes the selected events, or unmutes them when all of them are muted.
void toggleMute(State *st);

// Delete: leaves the selected events out of the import, or brings them back when all of them are left out.
void toggleExcluded(State *st);

// Left and right exchanged for every stereo event of a track (or back).
void swapTrack(State *st, int idx);

// L+R: combines an .L / .R pair into one stereo track, or splits it again (an undo step is pushed before).
void toggleStereo(State *st, int idx);

// The two selected tracks, upper one first (it becomes the left side): false unless exactly two mono tracks are
// selected that aren't combined already.
bool selectedPair(State *st, int *left, int *right);

// C: the two selected mono tracks become one stereo track (upper = left); a selected combined track splits again.
void combineSelected(State *st);

// Rebuilds the tracks (with `rebuild`, such as combining .L / .R pairs again) and keeps what the user chose for each
// track by its name: on or off, color, folder and where it goes.
void keepTrackChoices(State *st, const std::function<void()> &rebuild);

} // namespace olaaf
