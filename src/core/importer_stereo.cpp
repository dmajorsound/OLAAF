// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Two mono tracks as one stereo track: finding the pairs, combining them and splitting them again.

#include "importer.h"

#include <algorithm>
#include <cmath>

#include "track_names.h"
#include "util.h"

namespace olaaf {

// True when two mono tracks have the same events at the same places (within half a sample at 48 kHz): the two halves
// of a stereo recording.
static bool sameTimeline(const Track &a, const Track &b) {
  if (a.clips.size() != b.clips.size() || a.clips.empty()) return false;
  const double eps = 0.5 / 48000.0;
  for (size_t i = 0; i < a.clips.size(); i++) {
    const Clip &x = a.clips[i], &y = b.clips[i];
    if (std::fabs(x.pos - y.pos) > eps || std::fabs(x.len - y.len) > eps || std::fabs(x.srcOffset - y.srcOffset) > eps)
      return false;
    if (x.sources.size() != 1 || y.sources.size() != 1) return false;
  }
  return true;
}

// True when a and b use channel 1 and channel 2 of the same stereo files, event for event: one stereo file that the
// AAF splits into two mono tracks, whatever their names.
static bool channelPair(const Session &s, const Track &a, const Track &b) {
  if (a.channels != 1 || b.channels != 1 || !a.mergedFrom.empty() || !b.mergedFrom.empty() || !sameTimeline(a, b))
    return false;
  auto fileOf = [&](int m) -> std::string {
    if (m < 0 || m >= (int)s.media.size()) return std::string();
    const Media &md = s.media[(size_t)m];
    if (md.channels != 2) return std::string();
    return !md.originalUri.empty() ? md.originalUri : !md.foundPath.empty() ? md.foundPath : md.name;
  };
  for (size_t i = 0; i < a.clips.size(); i++) {
    const Source &x = a.clips[i].sources[0], &y = b.clips[i].sources[0];
    if (x.channel != 1 || y.channel != 2) return false;
    std::string fx = fileOf(x.media);
    if (fx.empty() || fx != fileOf(y.media)) return false;
  }
  return true;
}

// Returns the other half of a mono track with a side suffix ("Dia.L" <-> "Dia.R"), or -1 if there is none.
int Importer::stereoPartner(int track) const {
  if (track < 0 || track >= (int)s_.tracks.size()) return -1;
  const Track &t = s_.tracks[(size_t)track];
  std::string base, b2;
  char side, s2;
  if (t.channels != 1 || !t.mergedFrom.empty() || !splitSide(t.name, &base, &side)) return -1;
  for (size_t j = 0; j < s_.tracks.size(); j++) {
    const Track &o = s_.tracks[j];
    if ((int)j != track && o.channels == 1 && splitSide(o.name, &b2, &s2) && b2 == base && s2 != side) return (int)j;
  }
  return -1;
}

// Combines a .L / .R pair (the button on the track) and names the stereo track after the pair's base name.
int Importer::combineStereo(int track, std::string *why) {
  int p = stereoPartner(track);
  if (p < 0) {
    if (why) *why = "This track has no .L / .R partner.";
    return -1;
  }
  std::string base;
  char side;
  splitSide(s_.tracks[(size_t)track].name, &base, &side);
  int r = side == 'L' ? combineTracks(track, p, why) : combineTracks(p, track, why);
  if (r >= 0) s_.tracks[(size_t)r].name = s_.tracks[(size_t)r].aafName = base;
  return r;
}

// Combines two mono tracks into one stereo track at the left track's place. Events that line up become stereo events;
// otherwise every event stays as it is and plays on its side. The pans of the halves are kept for splitting again.
// Returns the stereo track's index, or -1 with the reason in `why` ("sides" in `why` means the events stayed
// one-sided).
int Importer::combineTracks(int left, int right, std::string *why) {
  int n = (int)s_.tracks.size();
  if (left < 0 || right < 0 || left >= n || right >= n || left == right) {
    if (why) *why = "Select two tracks to combine.";
    return -1;
  }
  size_t i = (size_t)left, j = (size_t)right;
  for (size_t k : {i, j})
    if (s_.tracks[k].channels != 1 || !s_.tracks[k].mergedFrom.empty()) {
      if (why) *why = "\"" + s_.tracks[k].name + "\" isn't mono, so it can't be one side of a stereo track.";
      return -1;
    }
  // Events that line up (an L / R pair) become stereo events; otherwise every event stays as it is and plays on its
  // side: the left track's events on the left, the right track's on the right.
  bool aligned = sameTimeline(s_.tracks[i], s_.tracks[j]);
  if (why) *why = aligned ? "" : "sides";
  Track &L = s_.tracks[i];
  Track &R = s_.tracks[j];
  // Events that came from R now belong to the stereo track.
  for (auto &o : s_.tracks)
    for (auto &c : o.clips)
      if (c.home == R.uid) c.home = L.uid;
  L.mergedFrom = L.name + " + " + R.name;
  L.panL = L.pan;
  L.panR = R.pan;
  L.pan = 0.0;
  L.panEnv.clear();
  L.name = stereoName(L.name, R.name);
  L.aafName = L.name;
  L.channels = 2;
  if (aligned)
    for (size_t c = 0; c < L.clips.size(); c++) {
      L.clips[c].sources.push_back(R.clips[c].sources[0]);
      L.clips[c].excluded = L.clips[c].excluded && R.clips[c].excluded; // removed only if both halves were
      L.clips[c].side = 0;
    }
  else {
    for (auto &c : L.clips) c.side = 1;
    for (Clip c : R.clips) {
      c.side = 2;
      L.clips.push_back(c);
    }
    std::stable_sort(L.clips.begin(), L.clips.end(), [](const Clip &a, const Clip &b) { return a.pos < b.pos; });
  }
  s_.tracks.erase(s_.tracks.begin() + (long)j);
  return (int)(j < i ? i - 1 : i);
}

// Splits a combined stereo track into its two mono tracks again. Stereo events are divided into a left and a right
// half (an exchanged event the other way round), one-sided events go back to their side. Returns the index of the L
// track, or -1 with the reason in `why`.
int Importer::splitStereo(int track, std::string *why) {
  if (track < 0 || track >= (int)s_.tracks.size()) return -1;
  Track &M = s_.tracks[(size_t)track];
  size_t plus = M.mergedFrom.find(" + ");
  if (M.channels != 2 || plus == std::string::npos) {
    if (why) *why = "Only a combined stereo track can be split.";
    return -1;
  }
  int nextId = s_.nextClipId();
  Track R = M;
  R.name = M.mergedFrom.substr(plus + 3);
  R.aafName = R.name;
  R.uid = s_.nextTrackUid();
  R.channels = 1;
  R.pan = M.panR;
  R.mergedFrom.clear();
  R.clips.clear();
  M.name = M.mergedFrom.substr(0, plus);
  M.aafName = M.name;
  M.channels = 1;
  M.pan = M.panL;
  M.mergedFrom.clear();
  std::vector<Clip> keepL;
  for (auto &c : M.clips) {
    // An event of the right side goes back to R.
    if (c.side == 2 && c.sources.size() == 1) {
      Clip r = c;
      r.side = 0;
      if (r.home == M.uid) r.home = R.uid;
      R.clips.push_back(r);
    } else if (c.sources.size() == 2) {
      // The left half stays, the right half goes to R (for an exchanged event the other way round).
      Clip r = c;
      r.id = nextId++;
      r.home = c.home == M.uid ? R.uid : c.home;
      r.sources = {c.sources[c.swapLR ? 0 : 1]};
      r.swapLR = false;
      R.clips.push_back(r);
      Clip l = c;
      l.sources = {c.sources[c.swapLR ? 1 : 0]};
      l.swapLR = false;
      keepL.push_back(l);
    } else {
      // A left-side event, or one moved here that was not a pair, stays on the L track.
      keepL.push_back(c);
      keepL.back().side = 0;
    }
  }
  M.clips = keepL;
  s_.tracks.insert(s_.tracks.begin() + track + 1, R);
  return track;
}

void Importer::warnAboutPair(const Track &left, const Track &right, const std::string &name) {
  if (!left.panEnv.empty() || !right.panEnv.empty())
    s_.warnings.push_back("\"" + name +
                          "\": pan automation of the L/R tracks is not carried over to the stereo track.");
  for (size_t i = 0; i < left.clips.size(); i++)
    if (std::fabs(left.clips[i].gain - right.clips[i].gain) > 1e-6)
      s_.warnings.push_back("\"" + name + "\": clip gain differs between L and R at " +
                            formatTC(left.clips[i].pos, s_.fps) + ", the L value is used.");
}

// Merges stereo pairs in place: first neighboring tracks that are the two channels of the same stereo files, then
// tracks named .L / .R whose events line up. Pairs that don't line up get a warning. Returns how many pairs were
// merged.
int Importer::mergeStereoTracks() {
  int merged = 0;
  for (size_t i = 0; i + 1 < s_.tracks.size(); i++) {
    if (!channelPair(s_, s_.tracks[i], s_.tracks[i + 1])) continue;
    std::string base, base2;
    char side, side2;
    const bool named =
        splitSide(s_.tracks[i].name, &base, &side) && splitSide(s_.tracks[i + 1].name, &base2, &side2) && base == base2;
    if (combineTracks((int)i, (int)i + 1, nullptr) < 0) continue;
    if (named) s_.tracks[i].name = s_.tracks[i].aafName = base;
    merged++;
  }

  for (size_t i = 0; i < s_.tracks.size(); i++) {
    std::string base;
    char side;
    if (!splitSide(s_.tracks[i].name, &base, &side) || side != 'L') continue;
    const int right = stereoPartner((int)i);
    if (right < 0) continue;
    const Track &l = s_.tracks[i], &r = s_.tracks[(size_t)right];
    if (!sameTimeline(l, r)) {
      s_.warnings.push_back("\"" + l.name + "\" and \"" + r.name + "\" were not merged: their clips do not line up.");
      continue;
    }
    warnAboutPair(l, r, base);
    i = (size_t)combineTracks((int)i, right, nullptr); // one less when the right half was above
    s_.tracks[i].name = s_.tracks[i].aafName = base;
    merged++;
  }
  return merged;
}

} // namespace olaaf
