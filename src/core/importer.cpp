// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The import pipeline (see importer.h): loading an AAF, and what changes its tracks as a whole. The other steps are in
// files of their own: importer_folders (folders), importer_events (events and tracks), importer_stereo (.L / .R),
// importer_media (audio files) and track_chunks (REAPER tracks).

#include "importer.h"

#include "envelope.h"
#include "util.h"

#include <algorithm>
#include <cmath>

namespace olaaf {

// Returns the default audio subfolder name: the composition's (or the AAF's) name plus "_Audio".
std::string defaultSubdir(const Session &s) {
  return safeFileName((s.name.empty() ? stemName(s.aafPath) : s.name) + "_Audio");
}

// Reads an AAF into a fresh session and numbers its clips and tracks. Returns false with a message in `error` when
// the file can't be read.
bool Importer::load(const std::string &aafPath, const ImportOptions &opt, std::string *error) {
  s_ = Session();
  unmerged_.clear();
  haveUnmerged_ = false;
  aaf_.reset(new AafFile());
  if (!aaf_->load(aafPath, opt.read, &s_, error)) return false;
  int id = 1;
  for (auto &t : s_.tracks) {
    t.aafName = t.name;
    for (auto &c : t.clips) c.id = id++;
  }
  // No sorting on its own: the tracks come in as the AAF has them ("Sort" in the dialog sorts them).
  // Why (2026-11-25, commit 47c21b0): tracks used to be sorted into folders on import. Now they come in the AAF's order
  // and the Sort button sorts them; Unsort takes it back.
  assignUids();
  return true;
}

// Numbers the tracks 1, 2, 3 ... and makes each track the home of its own events.
void Importer::assignUids() {
  int u = 1;
  for (auto &t : s_.tracks) {
    t.uid = u++;
    for (auto &c : t.clips) c.home = t.uid;
  }
}

// Puts the tracks into a new order (newOrder[new position] = old index). A list of the wrong size is ignored.
void Importer::reorderTracks(const std::vector<int> &newOrder) {
  if (newOrder.size() != s_.tracks.size()) return;
  std::vector<Track> t;
  t.reserve(newOrder.size());
  for (int i : newOrder) t.push_back(std::move(s_.tracks[(size_t)i]));
  s_.tracks = std::move(t);
}

// Switches the automatic .L / .R merge. The tracks are rebuilt from the copy taken at the first switch, so event
// edits are reset; folders stay, and tracks go back into them by name. Returns the number of merged pairs.
int Importer::setMergeStereo(bool on) {
  if (!haveUnmerged_) {
    unmerged_ = s_.tracks;
    haveUnmerged_ = true;
  }
  s_.tracks = unmerged_;
  int n = on ? mergeStereoTracks() : 0;
  assignUids();
  // Keep the folders as the user set them up; tracks go back to their folder by name.
  for (auto &t : s_.tracks) t.group = groupFor(t);
  return n;
}

// Returns the color a track is imported with: its own, else its folder's (when folders are on), else none.
uint32_t Importer::trackColor(const Track &t, const ImportOptions &opt) const {
  if (t.color || !opt.folders || t.group.empty()) return t.color;
  const Folder *f = static_cast<const Session &>(s_).folder(t.group);
  return f ? f->color : 0;
}

// ---- Track volume ----

// Returns the clip gain (constant times clip automation) of the clip that plays at time t, or 1 where nothing plays.
static double clipGainAt(const Track &t, double time) {
  for (auto &c : t.clips) {
    if (c.excluded || time < c.pos || time > c.pos + c.len) continue;
    return c.gain * (c.gainEnv.empty() ? 1.0 : envelopeAt(c.gainEnv, time - c.pos, 1.0));
  }
  return 1.0;
}

// Returns the track volume as imported at time t: the track automation (or fader), times the clip gain when that is
// folded into the track.
double Importer::trackVolumeAt(const Track &t, double time, const ImportOptions &opt) const {
  double v = t.volEnv.empty() ? t.volume : envelopeAt(t.volEnv, time, t.volume);
  if (opt.clipGain && opt.clipGainToTrack) v *= clipGainAt(t, time);
  return v;
}

// Returns the track volume envelope as written. Without folding it is the track's own automation; with clip gain
// folded in, the envelope is sampled at every place the volume can change (track points, clip edges with a short
// step, clip gain points), and repeated values are thinned out.
std::vector<GainPoint> Importer::trackVolumeEnvelope(const Track &t, const ImportOptions &opt) const {
  if (!(opt.clipGain && opt.clipGainToTrack)) return t.volEnv;
  // Every place where the volume changes: the track's own points, each clip's edges and its gain points.
  bool any = !t.volEnv.empty();
  std::vector<double> times;
  for (auto &p : t.volEnv) times.push_back(p.time);
  const double e = 0.0005; // a hard step at a clip edge (half a millisecond)
  for (auto &c : t.clips) {
    if (c.excluded) continue;
    if (std::fabs(c.gain - 1.0) > 1e-6 || !c.gainEnv.empty()) any = true;
    times.push_back(c.pos - e);
    times.push_back(c.pos);
    for (auto &p : c.gainEnv) times.push_back(c.pos + p.time);
    times.push_back(c.pos + c.len);
    times.push_back(c.pos + c.len + e);
  }
  std::vector<GainPoint> out;
  if (!any) return out;
  std::sort(times.begin(), times.end());
  double last = -1e18;
  for (double tm : times) {
    if (tm - last < 1e-7) continue;
    last = tm;
    double v = trackVolumeAt(t, tm, opt);
    if (out.size() >= 2 && std::fabs(out.back().gain - v) < 1e-9 && std::fabs(out[out.size() - 2].gain - v) < 1e-9)
      out.back().time = tm; // the same value three times: keep the line, drop the middle point
    else out.push_back({tm, v});
  }
  return out;
}

} // namespace olaaf
