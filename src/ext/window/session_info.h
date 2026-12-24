// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Questions about the import that painting and input both ask: the reels (AAF tabs) and where they land, the media that
// are there, the number of tracks, and the texts for gains, frame rates and paths.

#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "../dialog.h"
#include "state.h"

namespace olaaf {

// Returns the timecode offset as shown (and being typed), with its sign.
inline double tcOffset(const State *st) { return st->tcMinus ? -st->tcAbs : st->tcAbs; }

// Sets the timecode offset: how much later (or earlier, below zero) than in the AAF it lands in REAPER, in seconds.
inline void setTcOffset(State *st, double seconds) {
  st->tcAbs = std::fabs(seconds);
  st->tcMinus = seconds < 0;
}

// Returns the key for a track's automation lanes in State::laneShow. Each reel (tab) has its own track uids, so the
// reel is part of the key.
inline long long laneKey(const State *st, int uid) { return ((long long)st->reel << 32) | (unsigned)uid; }

// Returns how many AAFs (reels) the import holds; at least 1.
inline int reelCount(const State *st) {
  return st->host && st->host->reelCount ? std::max(1, st->host->reelCount()) : 1;
}

// True for a reel whose tab was closed but which stays loaded (the first one).
inline bool reelHidden(const State *st, int i) { return st->host && st->host->reelHidden && st->host->reelHidden(i); }

// Returns the reels that have a tab; a closed first tab stays loaded but is not shown or imported.
std::vector<int> shownReels(const State *st);

// Returns reel i's importer and options; the shown reel's are the window's own.
bool reelAt(const State *st, int i, Importer **imp, ImportOptions **opt);

// Returns the first other reel that reel i lands on top of in REAPER, or -1.
int reelOverlaps(const State *st, int i);

// Returns the time from the first event's start to the last event's end, at least one second long; an AAF without
// events gives its first minute.
void sessionRange(const Session &s, double *a, double *b);

// Formats a gain as dB with one decimal, "0 dB" or "-inf dB".
std::string dbText(double gain);

// Formats the AAF's frame rate, such as "25 fps" or "29.97 fps DF".
std::string fpsText(const Session &s);

// Shortens a path for display: the home folder as "~" (macOS and Linux), and cut at the front with an ellipsis when it
// is longer than maxLen bytes.
std::string shortPath(std::string p, size_t maxLen);

// Returns at most the first n bytes of s, without splitting a UTF-8 character.
std::string utf8Head(const std::string &s, size_t n);

// Returns true when the AAF's frame rate differs from the REAPER project's (drop frame counts at 29.97).
bool fpsMismatch(State *st, double *projFps = nullptr);

// Returns true when the AAF's sample rate differs from the one the REAPER project runs at.
bool srMismatch(State *st, double *projSr = nullptr);

// Formats a frame rate as a number: whole rates without decimals.
std::string fpsShort(double f);

// Returns the color a track is drawn in: its own, that of its folder, or a plain blue.
COLORREF trackColorRef(State *st, const Track &t);

// Is a media file there?
bool mediaThere(State *st, int mi);

// Counts the media the import needs and how many of them are there.
void mediaCount(State *st, int *ok, int *total);

// Counts the shown AAF's tracks that come into REAPER: tracks from the AAF that are on, and added tracks that hold an
// event.
int tracksToImport(State *st);

// All open AAFs together: tracks with the same name (and the same "put on" target) share one REAPER track, so they
// count once.
int totalTracks(State *st, std::string *tip);

// Returns the media the import needs that are not there; embedded audio is always there.
std::vector<int> missingMedia(State *st);

} // namespace olaaf
