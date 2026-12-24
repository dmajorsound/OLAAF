// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Changes to single events and tracks from the dialog: removing and moving events, and adding and deleting tracks.

#include "importer.h"

#include <algorithm>
#include <set>

#include "envelope.h"
#include "util.h"

namespace olaaf {

// Finds a clip by id on any track; `track` gets its track index. Returns nullptr if there is none.
Clip *Importer::findClip(int id, int *track) {
  for (size_t t = 0; t < s_.tracks.size(); t++)
    for (auto &c : s_.tracks[t].clips)
      if (c.id == id) {
        if (track) *track = (int)t;
        return &c;
      }
  return nullptr;
}

// Removes events from the import or brings them back.
void Importer::setExcluded(const std::vector<int> &ids, bool ex) {
  for (int id : ids)
    if (Clip *c = findClip(id)) c->excluded = ex;
}

// Moves events to another track, keeping the target's events sorted by position. With withAutomation the source
// track's volume and pan automation under each event goes along. The target grows to the widest event's channel
// count.
void Importer::moveClips(const std::vector<int> &ids, int target, bool withAutomation) {
  if (target < 0 || target >= (int)s_.tracks.size()) return;
  for (int id : ids) {
    int from = -1;
    Clip *c = findClip(id, &from);
    if (!c || from == target) continue;
    Clip moved = *c;
    Track &src = s_.tracks[(size_t)from];
    Track &dst = s_.tracks[(size_t)target];
    if (withAutomation) {
      double t0 = moved.pos, t1 = moved.pos + moved.len;
      // A target without automation still plays at its fader level outside the clip.
      spliceEnvelope(src.volEnv, src.volume, dst.volEnv, dst.volume, t0, t1);
      spliceEnvelope(src.panEnv, src.pan, dst.panEnv, dst.pan, t0, t1);
    }
    src.clips.erase(src.clips.begin() + (c - src.clips.data()));
    auto at = std::lower_bound(dst.clips.begin(), dst.clips.end(), moved,
                               [](const Clip &a, const Clip &b) { return a.pos < b.pos; });
    dst.clips.insert(at, moved);
    if ((int)moved.sources.size() > dst.channels) dst.channels = (int)moved.sources.size();
  }
}

// Adds an empty track ("New track <n>") to move events onto, with the channel count and folder of the track `like`.
// Returns its index.
int Importer::addTrack(int like) {
  Track t;
  int n = 1;
  for (auto &x : s_.tracks)
    if (x.created) n++;
  t.name = strprintf("New track %d", n);
  t.created = true;
  t.uid = s_.nextTrackUid();
  if (like >= 0 && like < (int)s_.tracks.size()) {
    t.channels = s_.tracks[(size_t)like].channels;
    t.group = s_.tracks[(size_t)like].group;
  }
  s_.tracks.push_back(t);
  return (int)s_.tracks.size() - 1;
}

// Deletes a track added in the dialog. Its events go back to the AAF tracks they came from. Returns false for AAF
// tracks, which cannot be deleted.
bool Importer::removeCreatedTrack(int track, bool withAutomation) {
  if (track < 0 || track >= (int)s_.tracks.size() || !s_.tracks[(size_t)track].created) return false;
  std::vector<int> ids;
  for (auto &c : s_.tracks[(size_t)track].clips) ids.push_back(c.id);
  for (int id : ids) {
    Clip *c = findClip(id);
    if (!c) continue;
    int home = -1;
    for (size_t i = 0; i < s_.tracks.size(); i++)
      if (s_.tracks[i].uid == c->home && !s_.tracks[i].created) home = (int)i;
    // Its AAF track is gone (should not happen): leave the event out instead of losing it silently.
    if (home < 0)
      for (size_t i = 0; i < s_.tracks.size(); i++)
        if (!s_.tracks[i].created) {
          home = (int)i;
          c->excluded = true;
          break;
        }
    if (home >= 0) moveClips({id}, home, withAutomation);
  }
  s_.tracks.erase(s_.tracks.begin() + track);
  return true;
}

// Returns whether a track has no events (not even removed ones) and no automation.
static bool holdsNothing(const Track &t) { return t.clips.empty() && t.volEnv.empty() && t.panEnv.empty(); }

// True when deleting the track can't lose anything: no events (not even removed ones), no events that belong to it
// elsewhere, no automation.
// Why (2026-11-25, commit 9851784): empty tracks can be deleted before the import, so only tracks where nothing can be
// lost count as empty: removed events, events moved away (Reset brings them back) and automation all keep a track.
bool Importer::trackIsEmpty(int track) const {
  if (track < 0 || track >= (int)s_.tracks.size()) return false;
  const Track &t = s_.tracks[(size_t)track];
  if (!holdsNothing(t)) return false;
  // An event moved away from it still belongs to it.
  for (auto &o : s_.tracks)
    for (auto &c : o.clips)
      if (c.home == t.uid) return false;
  return true;
}

// Returns the indexes of all empty tracks. Like trackIsEmpty for every track, but it looks at the events only once.
std::vector<int> Importer::emptyTracks() const {
  std::set<int> homes; // of all events
  for (const Track &t : s_.tracks)
    for (const Clip &c : t.clips) homes.insert(c.home);
  std::vector<int> out;
  for (size_t i = 0; i < s_.tracks.size(); i++)
    if (holdsNothing(s_.tracks[i]) && !homes.count(s_.tracks[i].uid)) out.push_back((int)i);
  return out;
}

// Deletes the empty tracks, also from the copy kept for switching the .L / .R setting. `names` gets their names.
// Returns how many went.
int Importer::removeEmptyTracks(std::vector<std::string> *names) {
  const std::vector<int> empty = emptyTracks();
  names->clear();
  for (int i : empty) names->push_back(s_.tracks[(size_t)i].name);
  for (auto i = empty.rbegin(); i != empty.rend(); ++i) s_.tracks.erase(s_.tracks.begin() + *i);

  // The same (empty) tracks go from the copy too, by name.
  if (haveUnmerged_)
    unmerged_.erase(std::remove_if(unmerged_.begin(), unmerged_.end(),
                                   [&](const Track &t) {
                                     return holdsNothing(t) &&
                                            std::find(names->begin(), names->end(), t.name) != names->end();
                                   }),
                    unmerged_.end());
  return (int)empty.size();
}

} // namespace olaaf
