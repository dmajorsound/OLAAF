// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The edits of the import window that are not moves: undo and redo, mute and remove, stereo pairs, and keeping choices
// when the tracks are rebuilt.

#include "edits.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../dialog.h"
#include "hit_test.h"
#include "playback.h"
#include "rows.h"
#include "state.h"
#include "stereo_meter.h"

namespace olaaf {

// Keeps the tracks, folders and selection as they are, before an edit, as an undo step (at most 100). A new edit
// clears the redo steps.
void pushUndo(State *st) {
  Session &s = st->imp->session();
  st->undo.push_back({s.tracks, s.folders, st->sel, st->edited});
  if (st->undo.size() > 100) st->undo.erase(st->undo.begin());
  st->redo.clear();
  st->freshNow = false;
}

// Undoes or redoes one edit and closes whatever was open for the edited tracks.
void undoRedo(State *st, bool isUndo) {
  auto &from = isUndo ? st->undo : st->redo;
  auto &to = isUndo ? st->redo : st->undo;
  if (from.empty()) {
    st->tip = isUndo ? "Nothing to undo." : "Nothing to redo.";
    return;
  }
  Session &s = st->imp->session();
  to.push_back({s.tracks, s.folders, st->sel, st->edited});
  State::Snap &sn = from.back();
  s.tracks = sn.tracks;
  s.folders = sn.folders;
  st->sel = sn.sel;
  st->edited = sn.edited;
  st->freshNow = false;
  from.pop_back();
  if (st->playClip || st->playTL) stopPlay(st);
  st->selTracks.clear();
  st->folderTrack = st->destTrack = st->palTrack = -1;
  st->palFolder.clear();
  buildRows(st);
}

// M: mutes the selected events, or unmutes them when all of them are muted.
void toggleMute(State *st) {
  bool all = true;
  for (int id : st->sel)
    if (Clip *k = st->imp->findClip(id)) all = all && k->mute;
  for (int id : st->sel)
    if (Clip *k = st->imp->findClip(id)) k->mute = !all;
  if (!st->sel.empty()) st->edited = true;
}

// Delete: leaves the selected events out of the import, or brings them back when all of them are left out.
void toggleExcluded(State *st) {
  bool anyIn = false;
  for (int id : st->sel)
    if (Clip *k = st->imp->findClip(id)) anyIn = anyIn || !k->excluded;
  st->imp->setExcluded(selection(st), anyIn);
  if (!st->sel.empty()) st->edited = true;
}

// Left and right exchanged for every stereo event of a track (or back).
void swapTrack(State *st, int idx) {
  Session &s = st->imp->session();
  if (idx < 0 || idx >= (int)s.tracks.size()) return;
  bool all = true;
  for (auto &c : s.tracks[(size_t)idx].clips)
    if (clipIsStereo(st, c)) all = all && c.swapLR;
  for (auto &c : s.tracks[(size_t)idx].clips)
    if (clipIsStereo(st, c)) c.swapLR = !all;
  st->edited = true;
  if (st->playClip || st->playTL) stopPlay(st);
}

// L+R: combines an .L / .R pair into one stereo track, or splits it again (an undo step is pushed before).
void toggleStereo(State *st, int idx) {
  Session &s = st->imp->session();
  {
    if (idx < 0 || idx >= (int)s.tracks.size()) return;
    std::string why;
    if (st->playClip || st->playTL) stopPlay(st);
    bool combined = s.tracks[(size_t)idx].channels == 2 && !s.tracks[(size_t)idx].mergedFrom.empty();
    int r = combined ? st->imp->splitStereo(idx, &why) : st->imp->combineStereo(idx, &why);
    if (r < 0) {
      if (!st->undo.empty()) st->undo.pop_back(); // nothing changed
      st->tip = why;
      return;
    }
    why = combined ? "Split into " + s.tracks[(size_t)r].name + " and " + s.tracks[(size_t)r + 1].name + "."
                   : "Combined into the stereo track " + s.tracks[(size_t)r].name + ".";
    st->tip = why;
    st->sel.clear();
    st->selTracks.clear();
    st->edited = true;
    buildRows(st); // the waveforms stay: the files are the same
  }
}

// The two selected tracks, upper one first (it becomes the left side): false unless exactly two mono
// tracks are selected that aren't combined already.
bool selectedPair(State *st, int *left, int *right) {
  Session &s = st->imp->session();
  if (st->selTracks.size() != 2) return false;
  int a = *st->selTracks.begin(), b = *st->selTracks.rbegin();
  for (int t : {a, b})
    if (t < 0 || t >= (int)s.tracks.size() || s.tracks[(size_t)t].channels != 1 ||
        !s.tracks[(size_t)t].mergedFrom.empty())
      return false;
  int ra = -1, rb = -1; // the order on screen (folders can change it)
  for (size_t r = 0; r < st->rows.size(); r++) {
    if (st->rows[r].kind != 0) continue;
    if (st->rows[r].track == a) ra = (int)r;
    if (st->rows[r].track == b) rb = (int)r;
  }
  if (rb >= 0 && (ra < 0 || rb < ra)) std::swap(a, b);
  *left = a;
  *right = b;
  return true;
}

// C: the two selected mono tracks become one stereo track (upper = left); a selected combined track splits again.
// Why (2026-11-25, commit 4715a19, and 0.8.9, commit 42bb73e): any two mono tracks can become one stereo track, not
// only .L / .R pairs. When their events do not line up, each side keeps its events and is panned hard to its side in
// REAPER.
void combineSelected(State *st) {
  Session &s = st->imp->session();
  std::string why;
  int l = -1, r = -1;
  if (selectedPair(st, &l, &r)) {
    if (st->playClip || st->playTL) stopPlay(st);
    pushUndo(st);
    std::string ln = s.tracks[(size_t)l].name, rn = s.tracks[(size_t)r].name;
    int t = st->imp->combineTracks(l, r, &why);
    if (t < 0) {
      st->undo.pop_back(); // nothing changed
      st->tip = why;
      return;
    }
    bool sides = why == "sides";
    why = "Combined into the stereo track " + s.tracks[(size_t)t].name + ": " + ln + " left, " + rn + " right." +
          (sides ? " Their events don't line up, so each keeps its own events, on its side." : "") +
          " C again splits it.";
    st->tip = why;
    st->sel.clear();
    st->selTracks.clear();
    st->selTracks.insert(t);
    st->edited = true;
    buildRows(st);
    return;
  }
  if (st->selTracks.size() == 1) { // one track: combine with its .L / .R partner, or split a combined one
    int t = *st->selTracks.begin();
    if (t >= 0 && t < (int)s.tracks.size() &&
        ((s.tracks[(size_t)t].channels == 2 && !s.tracks[(size_t)t].mergedFrom.empty()) ||
         st->imp->stereoPartner(t) >= 0)) {
      pushUndo(st);
      toggleStereo(st, t);
      return;
    }
  }
  st->tip =
      "Select two mono tracks (click one name, Shift-click the other), then press C to combine them into one stereo track.";
}

// Rebuilds the tracks (with `rebuild`, such as combining .L / .R pairs again) and keeps what the user chose for each
// track by its name: on or off, color, folder and where it goes.
void keepTrackChoices(State *st, const std::function<void()> &rebuild) {
  Session &s = st->imp->session();
  struct Keep {
    std::string name, group;
    bool import;
    uint32_t color;
    std::string target, targetName;
  };
  std::vector<Keep> keep;
  for (auto &t : s.tracks) keep.push_back({t.name, t.group, t.import, t.color, t.target, t.targetName});
  rebuild();
  for (auto &t : s.tracks)
    for (auto &k : keep)
      if (k.name == t.name) {
        t.import = k.import;
        t.color = k.color;
        if (k.group.empty() || s.folder(k.group)) t.group = k.group;
        t.target = k.target;
        t.targetName = k.targetName;
      }
}

} // namespace olaaf
