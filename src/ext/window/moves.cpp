// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Moving: events to other tracks, tracks into folders and the selection from track to track.

#include "moves.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "../dialog.h"
#include "layout.h"
#include "rows.h"
#include "session_info.h"
#include "state.h"
#include "text_edit.h"

namespace olaaf {

// Tab / Shift+Tab: the next / previous track (as shown). While a name is being typed it is kept and
// the next track's name opens, so a whole list can be renamed in one go.
void trackStep(State *st, int dir) {
  bool renaming = st->editKind == 4;
  int from = renaming ? st->editTrack : -1;
  if (renaming) endEdit(st, true);
  buildRows(st);
  int n = (int)st->order.size();
  if (n == 0) return;
  if (from < 0) // the selected track furthest in that direction
    for (int t : st->selTracks) {
      int p = posOfTrack(st, t);
      if (p >= 0 && (from < 0 || (dir > 0 ? p > posOfTrack(st, from) : p < posOfTrack(st, from)))) from = t;
    }
  int pos = from >= 0 ? posOfTrack(st, from) + dir : (dir > 0 ? 0 : n - 1);
  if (pos < 0 || pos >= n) {
    st->tip = dir > 0 ? "That was the last track." : "That was the first track.";
    InvalidateRect(st->hwnd, NULL, FALSE);
    return;
  }
  int t = st->order[(size_t)pos];
  openFolderOf(st, t);
  st->selTracks.clear();
  st->selTracks.insert(t);
  int r = rowOfPos(st, pos); // into view
  if (r >= 0 && (r < st->scrollRow || r >= st->scrollRow + kRows)) st->scrollRow = std::max(0, r - kRows / 2);
  InvalidateRect(st->hwnd, NULL, FALSE);
  if (!renaming) return;
  UpdateWindow(st->hwnd); // painted now: the name field goes where the name is drawn
  for (auto &h : st->hits)
    if (h.id == H_TRACK_NAME && h.idx == t) {
      st->editTrack = t;
      st->nameRc = h.r;
      startEdit(st, 4, h.r, st->imp->session().tracks[(size_t)t].name, std::string());
      return;
    }
}

// Would moving the selection by `delta` tracks put an event on top of one already there?
// (Touching, or an overlap shorter than a frame, is fine.) Says which in `why`.
// Why (2026-11-24, commit 3e33108): events cannot be moved onto a spot another event already holds. Touching or an
// overlap of less than a frame is fine.
static bool moveBlocked(State *st, int delta, std::string *why) {
  if (!delta || st->sel.empty()) return false;
  Session &s = st->imp->session();
  const double tol = 1.0 / std::max(1.0, s.fps > 0 ? s.fps : 25.0);
  int lo = 1 << 30;
  for (int id : st->sel) {
    int t = -1;
    if (st->imp->findClip(id, &t)) {
      int p = posOfTrack(st, t);
      if (p >= 0) lo = std::min(lo, p);
    }
  }
  if (lo == 1 << 30) return false;
  delta = std::max(delta, -lo);
  for (int id : st->sel) {
    int t = -1;
    Clip *c = st->imp->findClip(id, &t);
    if (!c || c->excluded) continue;
    int to = posOfTrack(st, t) + delta;
    if (to < 0 || to >= (int)st->order.size()) continue; // a new track: free
    const Track &tt = s.tracks[(size_t)st->order[(size_t)to]];
    for (auto &o : tt.clips) {
      if (st->sel.count(o.id) || o.excluded) continue;
      if (o.pos < c->pos + c->len - tol && c->pos < o.pos + o.len - tol) {
        if (why)
          *why = "That spot on " + tt.name + " is taken by " +
                 (o.name.empty() ? std::string("another event") : o.name) + " (" +
                 formatTC(o.pos + tcOffset(st), s.fps) + "). Nothing moved.";
        return true;
      }
    }
  }
  return false;
}

// Where the selection really goes when moved by `delta` tracks: on a taken spot it goes on in the
// same direction to the next track that is free there (below the last track: a new one). 0 = no free
// track (upwards). `note` says what happened.
// Why (2026-11-24, commit fde25ea): instead of refusing the move, events on a taken spot go on to the next free track
// in the same direction (below the last track: a new one).
int freeDelta(State *st, int delta, std::string *note) {
  if (note) note->clear();
  if (!delta || st->sel.empty()) return 0;
  std::string why;
  if (!moveBlocked(st, delta, &why)) return delta;
  int lo = 1 << 30, firstPos = -1;
  double firstT = 1e300;
  for (int id : st->sel) {
    int t = -1;
    if (Clip *c = st->imp->findClip(id, &t)) {
      int p = posOfTrack(st, t);
      if (p < 0) continue;
      lo = std::min(lo, p);
      if (c->pos < firstT) {
        firstT = c->pos;
        firstPos = p;
      }
    }
  }
  int dir = delta > 0 ? 1 : -1, n = (int)st->order.size();
  std::string taken = why.substr(0, why.find(". Nothing moved."));
  for (int d = delta + dir; dir > 0 || lo + d >= 0; d += dir) {
    if (moveBlocked(st, d, nullptr)) continue;
    if (note) {
      int to = firstPos + d;
      std::string where = to >= 0 && to < n ? st->imp->session().tracks[(size_t)st->order[(size_t)to]].name : "";
      *note = taken + ": " + (st->sel.size() == 1 ? "the event" : "the events") +
              (where.empty() ? " went to a new track." : " went to " + where + ", the next free track.");
    }
    return d;
  }
  if (note) *note = taken + ". There's no free track above: nothing moved.";
  return 0;
}

// Moves the selection by `delta` tracks in the order the tracks are shown; below the last
// track new tracks are added (outside any folder, so they show up at the bottom).
void moveSelectionBy(State *st, int delta) {
  if (!delta || st->sel.empty()) return;
  std::string moveNote;
  buildRows(st);
  delta = freeDelta(st, delta, &moveNote); // never on top of another event: on to the next free track
  st->tip = moveNote;
  if (!delta) return;
  Session &s = st->imp->session();
  buildRows(st);
  int lo = 1 << 30, hi = -1;
  std::vector<std::pair<int, int>> byPos; // (shown position, clip id)
  for (int id : st->sel) {
    int t = -1;
    if (st->imp->findClip(id, &t)) {
      int p = posOfTrack(st, t);
      if (p < 0) continue;
      lo = std::min(lo, p);
      hi = std::max(hi, p);
      byPos.push_back({p, id});
    }
  }
  if (hi < 0) return;
  delta = std::max(delta, -lo);
  if (!delta) return;
  int need = hi + delta - ((int)st->order.size() - 1);
  for (int k = 0; k < need; k++) {
    int nt = st->imp->addTrack(-1);
    s.tracks[(size_t)nt].group.clear();
  }
  buildRows(st);
  for (auto &p : byPos) {
    int to = st->order[(size_t)(p.first + delta)];
    st->imp->moveClips({p.second}, to, st->moveAutomation);
    openFolderOf(st, to); // moved into a closed folder: it opens, so they stay in sight
  }
  st->edited = true;
  buildRows(st);

  // Keep the moved events in view.
  int rTop = rowOfPos(st, lo + delta), rBot = rowOfPos(st, hi + delta);
  if (rBot >= st->scrollRow + kRows) st->scrollRow = rBot - kRows + 1;
  if (rTop < st->scrollRow) st->scrollRow = rTop;
}

// Moves the selected tracks to `slot` (between two rows): into the folder there, in that order.
void dropTracks(State *st, int slot) {
  Session &s = st->imp->session();
  buildRows(st);
  std::string key = dropKey(st, slot);
  std::vector<int> moved, rest;
  for (int t : st->order) (st->selTracks.count(t) ? moved : rest).push_back(t);
  if (moved.empty()) return;

  // How many of the remaining tracks are shown above the slot.
  size_t ins = 0;
  for (int i = 0; i < slot && i < (int)st->rows.size(); i++)
    if (st->rows[(size_t)i].kind == 0 && !st->selTracks.count(st->rows[(size_t)i].track)) ins++;
  if (slot > (int)st->rows.size() - 1) ins = rest.size();
  for (int t : moved) s.tracks[(size_t)t].group = st->opt->folders ? key : s.tracks[(size_t)t].group;
  std::vector<int> neworder(rest.begin(), rest.begin() + (long)ins);
  neworder.insert(neworder.end(), moved.begin(), moved.end());
  neworder.insert(neworder.end(), rest.begin() + (long)ins, rest.end());
  st->imp->reorderTracks(neworder);
  st->selTracks.clear();
  for (size_t i = 0; i < moved.size(); i++) st->selTracks.insert((int)(ins + i));
  st->folderTrack = st->palTrack = -1;
  buildRows(st);
}

// Shown track position under device y (rows above / below the window clamp).
int posAtY(State *st, int y) {
  double ly = (y - st->oy) / st->scale;
  int vr = (int)std::floor((ly - kLT) / kRowH);
  return posAtRow(st, st->scrollRow + vr);
}

} // namespace olaaf
