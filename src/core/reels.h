// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Several AAFs (reels) in one import: each lands at its own timecode (plus the offset chosen for it), and tracks with
// the same name can share one REAPER track. This file names the reels for the tabs, checks whether AAFs belong
// together, and combines their sessions into one.

#pragma once
#include "model.h"

#include <string>
#include <vector>

namespace olaaf {

// Returns a short name for a reel tab: the AAF's name, or "Reel 1", "Reel 2" ... when it doesn't fit.
std::string reelLabel(const Session &s, int index);

// Returns "Reel 1", "Reel 2" ... when every name numbers its reel ("Show_Reel1_mix", "Rolle 02"), else an empty list.
std::vector<std::string> reelNumberLabels(const std::vector<std::string> &names);

// Returns the part of each name that tells the reels apart: "Show_Rolle_1_Mix_v2", "Show_Rolle_2_Mix_v2" ->
// "Rolle_1", "Rolle_2".
std::vector<std::string> reelShortLabels(const std::vector<std::string> &names);

// Returns a track name in the form in which the names of two reels are compared.
std::string trackNameKey(const std::string &name);

// True when two reels land on top of each other (start and end in REAPER time).
bool reelsOverlap(double a0, double a1, double b0, double b1);

// Do these AAFs belong to the same film? Yes when their names number the reels ("Reel 1", "Rolle 2")
// or they have the same track layout (most track names in common). `why` says which.
bool reelsBelongTogether(const std::vector<Session> &reels, std::string *why = nullptr);

// One session from all reels, after their media is ready (clip files set). `shift[i]` is added to
// every position of reel i (its offset minus the first reel's). Reel names go into the warnings.
// shareTracks: tracks with the same name become one track (each reel's volume and pan automation stays
// inside its own stretch of time); otherwise every reel after the first gets its own tracks.
Session combineReels(const std::vector<Session> &reels, const std::vector<double> &shift, bool shareTracks = true);

} // namespace olaaf
