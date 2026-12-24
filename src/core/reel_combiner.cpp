// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Combines the sessions of several reels into one (combineReels in reels.h): positions, media, folders, video, markers
// and tracks, with each reel's automation kept inside its own stretch of time.

#include "reels.h"
#include "envelope.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace olaaf {

namespace {

// One reel's part of a combined track: its fader, pan and automation, which only count between its start and end.
struct ReelPart {
  double start = 0, end = 0;
  double volume = 1, pan = 0; // where there is no automation
  Envelope volEnv, panEnv;

  ReelPart(const Track &t, const Session &s)
      : start(s.start), end(s.end), volume(t.volume), pan(t.pan), volEnv(t.volEnv), panEnv(t.panEnv) {}
};

// Builds the combined session: the first reel is the base, add() appends one more reel, and finish() joins the
// automation of the shared tracks and hands the session out.
class ReelCombiner {
public:
  ReelCombiner(const Session &first, double shift, bool shareTracks);

  // Appends a reel, moved by `shift` seconds. `label` is its name in warnings, `shortName` in track names.
  void add(Session reel, double shift, const std::string &label, const std::string &shortName);

  Session finish();

private:
  using TrackKey = std::pair<std::string, std::string>; // comparison name and "put on" target

  static TrackKey keyOf(const Track &t) { return {trackNameKey(t.name), t.target}; }
  static void move(Session &s, double seconds);

  void addWarnings(const Session &reel, const std::string &label);
  int addTrack(Track t, const Session &reel, const std::string &shortName);
  int mergeTrack(Track &t, const Session &reel, Track &into);
  void joinAutomation(Track &t, std::vector<ReelPart> &parts);

  Session out_;
  bool shareTracks_;
  int maxClipId_ = 0, maxUid_ = 0;
  std::map<int, std::vector<ReelPart>> parts_; // combined track (by uid) -> what each reel brings to it
  std::map<TrackKey, size_t> shared_;          // the combined track that takes further tracks of this name
};

// Starts with the first reel. Tracks that are not imported don't take the tracks of other reels.
ReelCombiner::ReelCombiner(const Session &first, double shift, bool shareTracks)
    : out_(first), shareTracks_(shareTracks) {
  move(out_, shift);
  out_.warnings.clear();
  addWarnings(first, reelLabel(first, 0));
  for (size_t i = 0; i < out_.tracks.size(); i++) {
    const Track &t = out_.tracks[i];
    maxUid_ = std::max(maxUid_, t.uid);
    for (const Clip &c : t.clips) maxClipId_ = std::max(maxClipId_, c.id);
    parts_[t.uid].emplace_back(t, out_);
    if (t.import) shared_.emplace(keyOf(t), i);
  }
}

// Moves everything in a session (clips, automation, video, markers, its range).
void ReelCombiner::move(Session &s, double seconds) {
  if (seconds == 0) return;
  for (Track &t : s.tracks) {
    for (Clip &c : t.clips) c.pos += seconds;
    for (GainPoint &p : t.volEnv) p.time += seconds;
    for (GainPoint &p : t.panEnv) p.time += seconds;
  }
  for (VideoClip &v : s.video) v.pos += seconds;
  for (Marker &m : s.markers) m.pos += seconds;
  s.start += seconds;
  s.end += seconds;
}

// Takes over a reel's warnings, each with the reel's name in front.
void ReelCombiner::addWarnings(const Session &reel, const std::string &label) {
  for (const std::string &w : reel.warnings) out_.warnings.push_back(label + ": " + w);
}

// The reel's clip ids and media numbers are moved past the ones in use, so nothing collides.
void ReelCombiner::add(Session reel, double shift, const std::string &label, const std::string &shortName) {
  move(reel, shift);
  addWarnings(reel, label);
  const int mediaBase = (int)out_.media.size(), clipIdBase = maxClipId_;
  out_.media.insert(out_.media.end(), reel.media.begin(), reel.media.end());
  for (const Folder &f : reel.folders)
    if (!out_.folder(f.key)) out_.folders.push_back(f);

  std::map<int, int> newUid; // this reel's track uid -> the combined one
  for (Track &t : reel.tracks) {
    if (!t.import) continue;
    // Clip ids and media numbers go on after the ones in use.
    for (Clip &c : t.clips) {
      c.id += clipIdBase;
      maxClipId_ = std::max(maxClipId_, c.id);
      for (Source &src : c.sources)
        if (src.media >= 0) src.media += mediaBase;
    }
    // The same name (and the same "put on" target) makes one track, unless every AAF keeps its own tracks.
    const auto same = shareTracks_ ? shared_.find(keyOf(t)) : shared_.end();
    newUid[t.uid] =
        same != shared_.end() ? mergeTrack(t, reel, out_.tracks[same->second]) : addTrack(t, reel, shortName);
  }

  // Events of this reel now point at the combined track as their home.
  for (Track &t : out_.tracks)
    for (Clip &c : t.clips) {
      if (c.id <= clipIdBase) continue;
      const auto home = newUid.find(c.home);
      if (home != newUid.end()) c.home = home->second;
    }

  out_.video.insert(out_.video.end(), reel.video.begin(), reel.video.end());
  out_.markers.insert(out_.markers.end(), reel.markers.begin(), reel.markers.end());
  out_.start = std::min(out_.start, reel.start);
  out_.end = std::max(out_.end, reel.end);
}

// Adds a reel's track as a new one and returns its uid.
int ReelCombiner::addTrack(Track t, const Session &reel, const std::string &shortName) {
  t.uid = ++maxUid_;
  parts_[t.uid].emplace_back(t, reel);
  if (shareTracks_) {
    shared_.emplace(keyOf(t), out_.tracks.size());
  } else {
    // A track of its own gets the reel in its name, so the tracks can be told apart in REAPER.
    if (t.aafName.empty()) t.aafName = t.name;
    t.name += " (" + shortName + ")";
  }
  out_.tracks.push_back(std::move(t));
  return maxUid_;
}

// Puts a reel's events on a track that is already there and returns that track's uid.
int ReelCombiner::mergeTrack(Track &t, const Session &reel, Track &into) {
  // A different fader level: the reel's events keep their level through their clip gain (only without automation of its
  // own, because then the automation sets the level).
  if (t.volEnv.empty() && std::fabs(t.volume - into.volume) > 1e-6 && into.volume > 0)
    for (Clip &c : t.clips) c.gain *= t.volume / into.volume;

  ReelPart part(t, reel);
  if (part.volEnv.empty()) part.volume = into.volume; // its level is in the clip gain now
  parts_[into.uid].push_back(std::move(part));

  into.channels = std::max(into.channels, t.channels);
  into.clips.insert(into.clips.end(), t.clips.begin(), t.clips.end());
  if (into.group.empty()) into.group = t.group;
  return into.uid;
}

// Joins one kind of automation of all reels on a shared track: each reel contributes its points inside its own time,
// framed by its values at its start and end, so it cannot change the level or pan of another reel.
Envelope joinEnvelopes(const std::vector<ReelPart> &parts, Envelope ReelPart::*envelope, double ReelPart::*fixed) {
  Envelope joined;
  for (const ReelPart &p : parts) {
    const Envelope &env = p.*envelope;
    joined.push_back({p.start, envelopeAt(env, p.start, p.*fixed)});
    for (const GainPoint &point : env)
      if (point.time > p.start && point.time < p.end) joined.push_back(point);
    joined.push_back({p.end, envelopeAt(env, p.end, p.*fixed)});
  }
  std::stable_sort(joined.begin(), joined.end(),
                   [](const GainPoint &a, const GainPoint &b) { return a.time < b.time; });
  return joined;
}

// Rebuilds the automation of a shared track, where at least one reel has some or the reels' pans differ. A reel without
// automation keeps its level and pan in its own time.
void ReelCombiner::joinAutomation(Track &t, std::vector<ReelPart> &parts) {
  const double firstPan = parts[0].pan;
  bool volume = false, pan = false;
  for (const ReelPart &p : parts) {
    volume = volume || !p.volEnv.empty();
    pan = pan || !p.panEnv.empty() || std::fabs(p.pan - firstPan) > 1e-6;
  }
  if (!volume && !pan) return;

  std::stable_sort(parts.begin(), parts.end(), [](const ReelPart &a, const ReelPart &b) { return a.start < b.start; });
  const bool overlap = std::adjacent_find(parts.begin(), parts.end(), [](const ReelPart &a, const ReelPart &b) {
                         return reelsOverlap(a.start, a.end, b.start, b.end);
                       }) != parts.end();
  if (overlap)
    out_.warnings.push_back("\"" + t.name +
                            "\": reels overlap in time, so their automation on this shared track overlaps too.");
  if (volume) t.volEnv = joinEnvelopes(parts, &ReelPart::volEnv, &ReelPart::volume);
  if (pan) t.panEnv = joinEnvelopes(parts, &ReelPart::panEnv, &ReelPart::pan);
}

// Joins the automation of the tracks that more than one reel uses and puts every track's events in order.
Session ReelCombiner::finish() {
  for (Track &t : out_.tracks) {
    std::vector<ReelPart> &parts = parts_[t.uid];
    if (parts.size() > 1) joinAutomation(t, parts);
    std::stable_sort(t.clips.begin(), t.clips.end(), [](const Clip &a, const Clip &b) { return a.pos < b.pos; });
  }
  return std::move(out_);
}

} // namespace

// Why (2026-11-24, 0.7.0, commit e86c850; 2026-11-25, commit e6ba989): reels become one session in which tracks of the
// same name share one REAPER track, and each reel's automation stays in its own time.
Session combineReels(const std::vector<Session> &reels, const std::vector<double> &shift, bool shareTracks) {
  if (reels.empty()) return Session();
  std::vector<std::string> labels;
  for (size_t i = 0; i < reels.size(); i++) labels.push_back(reelLabel(reels[i], (int)i));
  const std::vector<std::string> shortNames = reelShortLabels(labels);

  auto shiftOf = [&](size_t i) { return i < shift.size() ? shift[i] : 0.0; };
  ReelCombiner combiner(reels[0], shiftOf(0), shareTracks);
  for (size_t i = 1; i < reels.size(); i++) combiner.add(reels[i], shiftOf(i), labels[i], shortNames[i]);
  return combiner.finish();
}

} // namespace olaaf
