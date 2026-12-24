// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The questions and warnings the import window asks over the arrange window: unpack embedded audio, how reels share
// tracks, and the frame rate.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the question whether to unpack the AAF's audio now, with how many files and how much it is.
void paintEmbedAsk(State *st, const Gfx &g);

// Several AAFs: do they look like one film?
void askAboutReels(State *st);

// The answer: the same tracks for all AAFs, or each its own.
void reelAnswer(State *st, bool share);

// Draws the question after adding AAFs: do they go onto the same tracks, or their own?
void paintReelAsk(State *st, const Gfx &g);

// Draws the warning when the AAF's frame rate or sample rate differs from the REAPER project's, until it is closed.
void paintFpsWarning(State *st, const Gfx &g);

} // namespace olaaf
