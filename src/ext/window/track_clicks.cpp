// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Clicks on a track's header: its switches, the REAPER track it goes on, and the color palette (also a folder's).

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "click_handlers.h"
#include "colors.h"
#include "edits.h"
#include "hit_test.h"
#include "layout.h"
#include "playback.h"
#include "rows.h"
#include "state.h"

namespace olaaf {

// Opens the "put on" popover for a track, with the open project's tracks as they are now, or closes it again.
static void toggleDestPopover(State *st, const Hit &hit) {
  const bool wasOpen = st->destTrack == hit.idx;
  st->closePopovers();
  if (!wasOpen) {
    st->destTrack = hit.idx;
    st->projTracks.clear();
    if (st->host->projectTracks) st->projTracks = st->host->projectTracks();
    st->destScroll = 0;
  }
  st->dpX = st->layoutX(hit.r.left) - 120;
  st->dpY = st->layoutY(hit.r.bottom) + 2;
  st->dpY0 = st->layoutY(hit.r.top) - 2;
}

// Puts a track on a track of the open REAPER project. It leaves its folder: an existing track is not put into a new one.
static void putOn(Track &track, const std::pair<std::string, std::string> &projectTrack) {
  track.target = projectTrack.first;
  track.targetName = projectTrack.second;
  track.group.clear();
}

// A pick from the "put on" popover, for the clicked track, or for every selected track when it is one of them.
// `projectTrack` is the index in State::projTracks, or -1 for a new track.
static void pickDestination(State *st, int projectTrack) {
  std::set<int> which = {st->destTrack};
  if (st->selTracks.count(st->destTrack)) which = st->selTracks;
  for (int t : which) {
    Track &tr = st->imp->session().tracks[(size_t)t];
    if (projectTrack >= 0) putOn(tr, st->projTracks[(size_t)projectTrack]);
    else {
      tr.target.clear();
      tr.targetName.clear();
    }
  }
  st->destTrack = -1;
}

// Puts every track on the project track that has the same name.
static void matchDestinationsByName(State *st) {
  int n = 0;
  for (auto &tr : st->imp->session().tracks)
    for (auto &p : st->projTracks)
      if (lower(p.second) == lower(tr.name)) {
        putOn(tr, p);
        n++;
        break;
      }
  st->tip = n ? strprintf("%d track%s matched by name.", n, n == 1 ? "" : "s")
              : std::string("No track names match your project.");
  st->destTrack = -1;
}

// Opens the color palette next to the clicked area.
static void placePalette(State *st, const Hit &hit) {
  st->palX = st->layoutX(hit.r.right) + 2;
  st->palY = st->layoutY(hit.r.bottom);
  st->palY0 = st->layoutY(hit.r.top);
}

// A pick from the color palette, for the folder or track it was opened for: one of the ten colors, a color from the
// system's color picker, or none.
static void pickColor(State *st, const Hit &hit) {
  Session &s = st->imp->session();
  uint32_t *target = nullptr;
  if (!st->palFolder.empty()) {
    if (Folder *f = s.folder(st->palFolder)) target = &f->color;
  } else if (st->palTrack >= 0 && st->palTrack < (int)s.tracks.size()) target = &s.tracks[(size_t)st->palTrack].color;
  if (target) {
    uint32_t c = *target;
    if (hit.id == H_PAL) *target = kPalette[hit.idx];
    else if (hit.id == H_PAL_NONE) *target = 0;
    else if (st->host->pickColor && st->host->pickColor(st->hwnd, &c)) *target = c ? c : 1; // 0 means no color
  }
  st->closePalette(); // the folder popover stays open after picking a folder color
}

// Deletes the tracks with nothing on them, checked again track by track right before, and says which.
static void removeEmptyTracks(State *st) {
  std::vector<std::string> names;
  const int n = st->imp->removeEmptyTracks(&names);
  if (n > 0) {
    st->selTracks.clear();
    st->solo.clear();
    st->closePopovers();
    st->edited = true;
    const size_t listed = 6;
    std::string list = joinText({names.begin(), names.begin() + (long)std::min(names.size(), listed)}, ", ");
    if (names.size() > listed) list += strprintf(" and %zu more", names.size() - listed);
    st->tip = strprintf("%d empty track%s deleted: %s. Cmd/Ctrl+Z brings %s back.", n, n == 1 ? "" : "s", list.c_str(),
                        n == 1 ? "it" : "them");
  } else st->tip = "No empty tracks: nothing was deleted.";
  buildRows(st);
}

// A track's header (see click_handlers.h).
bool clickTrack(State *st, const Hit &hit, bool shift) {
  Session &s = st->imp->session();
  switch (hit.id) {
  case H_TRACK_CHECK: s.tracks[(size_t)hit.idx].import = !s.tracks[(size_t)hit.idx].import; break;
  case H_TRACK_NAME:
    if (!shift && !ctrlDown()) st->selectOnlyTrack(hit.idx);
    else if (!st->selTracks.erase(hit.idx)) st->selTracks.insert(hit.idx);
    break;
  case H_TRACK_SOLO: toggleSolo(st, hit.idx); break;
  case H_TRACK_STEREO: toggleStereo(st, hit.idx); break;
  case H_TRACK_DELETE:
    if (st->imp->removeCreatedTrack(hit.idx, st->moveAutomation)) {
      st->selTracks.clear();
      st->closePopovers();
    }
    break;
  case H_REMOVE_EMPTY: removeEmptyTracks(st); break;

  // The "put on" popover
  case H_TRACK_DEST: toggleDestPopover(st, hit); break;
  case H_DEST_NEW: pickDestination(st, -1); break;
  case H_DEST_PICK: pickDestination(st, hit.idx); break;
  case H_DEST_MATCHALL: matchDestinationsByName(st); break;
  case H_DEST_OVERWRITE: st->opt->overwriteEnvelopes = !st->opt->overwriteEnvelopes; break;

  // The color palette
  case H_TRACK_COLOR: {
    const bool wasOpen = st->palTrack == hit.idx;
    st->closePalette();
    st->folderTrack = -1;
    if (!wasOpen) st->palTrack = hit.idx;
    placePalette(st, hit);
    break;
  }
  case H_FOLD_COLOR:
  case H_FROW_COLOR: {
    const std::string &key = s.folders[(size_t)hit.idx].key;
    const bool wasOpen = st->palFolder == key;
    st->closePalette();
    if (!wasOpen) st->palFolder = key;
    placePalette(st, hit);
    break;
  }
  case H_PAL:
  case H_PAL_NONE:
  case H_PAL_CUSTOM: pickColor(st, hit); break;
  default: return false;
  }
  return true;
}

} // namespace olaaf
