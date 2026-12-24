// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The rows of the arrange window: which folder or track each line shows, and the conversions between rows, tracks and
// the mouse position.
//
// The arrange window shows rows: folders, the tracks in them, the tracks outside any folder and the drop line for new
// tracks at the bottom. State::order is the order the tracks are shown in, closed folders included, and a track's
// "position" is its index there.

#include "rows.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "../dialog.h"
#include "layout.h"
#include "state.h"

namespace olaaf {

// Builds the rows and the shown order from the session: each folder with its sub-folders and tracks (when folders are
// on), then the tracks outside any folder, then the drop line.
void buildRows(State *st) {
  Session &s = st->imp->session();
  st->rows.clear();
  st->order.clear();
  std::vector<bool> placed(s.tracks.size(), false);
  if (st->opt->folders && !s.folders.empty()) {
    // A folder's row and its tracks; hidden: inside a closed folder (its tracks keep their place, without a row).
    auto add = [&](const Folder &f, bool hidden) {
      if (!hidden) st->rows.push_back({RowKind::Folder, -1, f.key});
      bool closed = hidden || st->closedFolders.count(f.key) > 0;
      for (size_t i = 0; i < s.tracks.size(); i++)
        if (s.tracks[i].group == f.key) {
          if (!closed) st->rows.push_back({RowKind::Track, (int)i, std::string()});
          st->order.push_back((int)i);
          placed[i] = true;
        }
      return closed;
    };
    for (auto &f : s.folders) {
      if (!f.parent.empty() && s.folder(f.parent)) continue; // comes with the folder around it
      bool closed = add(f, false);
      for (auto &sub : s.folders)
        if (sub.parent == f.key) add(sub, closed);
    }
  }
  for (size_t i = 0; i < s.tracks.size(); i++)
    if (!placed[i]) {
      st->rows.push_back({RowKind::Track, (int)i, std::string()});
      st->order.push_back((int)i);
    }
  st->rows.push_back({RowKind::NewTrack, -1, std::string()});
}

// Returns the shown position of a track, or -1.
int posOfTrack(const State *st, int track) {
  for (size_t i = 0; i < st->order.size(); i++)
    if (st->order[i] == track) return (int)i;
  return -1;
}

// Returns the shown track position at row index ri. A folder row counts as the track below it, and rows past the end
// are new tracks. Tracks in a closed folder keep their positions but have no row.
int posAtRow(const State *st, int ri) {
  if (ri < 0) ri = 0;
  for (int i = ri; i < (int)st->rows.size(); i++)
    if (st->rows[(size_t)i].kind == RowKind::Track) return posOfTrack(st, st->rows[(size_t)i].track);
  int n = (int)st->order.size();
  return ri >= (int)st->rows.size() ? n + ri - (int)st->rows.size() + 1 : n;
}

// Returns the row that shows track position `pos`. New tracks go on and below the drop line, and a track in a closed
// folder gives the folder's row.
int rowOfPos(const State *st, int pos) {
  if (pos >= 0 && pos < (int)st->order.size()) {
    int t = st->order[(size_t)pos];
    for (size_t i = 0; i < st->rows.size(); i++)
      if (st->rows[i].kind == RowKind::Track && st->rows[i].track == t) return (int)i;
    Session &s = st->imp->session();
    std::string grp = s.tracks[(size_t)t].group;
    for (int up = 0; up < 2; up++) {
      for (size_t i = 0; i < st->rows.size(); i++)
        if (st->rows[i].kind == RowKind::Folder && st->rows[i].folder == grp) return (int)i;
      const Folder *f = s.folder(grp); // its sub-folder has no row: the folder around it
      if (!f) break;
      grp = f->parent;
    }
  }
  return (int)st->rows.size() - 1 + (pos - (int)st->order.size());
}

// Opens the closed folder (and the folder around it) that holds a track, when the track is needed: events moved
// there, or Tab.
void openFolderOf(State *st, int track) {
  Session &s = st->imp->session();
  if (track < 0 || track >= (int)s.tracks.size()) return;
  const std::string &grp = s.tracks[(size_t)track].group;
  const Folder *f = s.folder(grp);
  bool opened = st->closedFolders.erase(grp) > 0;
  if (f && !f->parent.empty()) opened = st->closedFolders.erase(f->parent) > 0 || opened;
  if (opened) buildRows(st);
}

// Returns the index of a folder by its key, or -1.
int folderIndex(const Session &s, const std::string &key) {
  for (size_t i = 0; i < s.folders.size(); i++)
    if (s.folders[i].key == key) return (int)i;
  return -1;
}

// Returns the folder that moved tracks go into when dropped at `slot`, the line above row `slot`. Past the drop line
// they go outside any folder.
std::string dropKey(const State *st, int slot) {
  int dropIdx = (int)st->rows.size() - 1; // the "new track" line
  if (slot < 0) return std::string();
  if (slot > dropIdx) return std::string();
  int above = slot - 1;
  if (above < 0) return st->rows.empty() || st->rows[0].kind != RowKind::Folder ? std::string() : st->rows[0].folder;
  const Row &r = st->rows[(size_t)above];
  if (r.kind == RowKind::Folder) return r.folder;
  if (r.kind == RowKind::Track) return st->imp->session().tracks[(size_t)r.track].group;
  return std::string();
}

// Returns the boundary between rows nearest to device y (0 is above the first row).
int slotAtY(const State *st, int y) {
  double ly = st->layoutY(y);
  int slot = st->scrollRow + (int)std::lround((ly - kLT) / kRowH);
  return std::max(0, std::min(slot, (int)st->rows.size()));
}

// Returns the row under device y, or -1 outside the lanes.
int rowAtY(const State *st, int y) {
  double ly = st->layoutY(y);
  if (ly < kLT || ly >= kLB) return -1;
  int ri = st->scrollRow + (int)std::floor((ly - kLT) / kRowH);
  return std::min(ri, (int)st->rows.size() - 1);
}

} // namespace olaaf
