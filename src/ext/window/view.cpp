// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What part of the timeline the arrange window shows.

#include "view.h"

#include <algorithm>

#include "layout.h"
#include "playback.h"
#include "rows.h"
#include "state.h"

namespace olaaf {

// Z: zooms to the selected events (their length fills the lanes) and puts the playhead at their start.
void zoomToSelection(State *st) {
  double a = 1e300, b = -1e300;
  int firstTrack = -1;
  for (int id : st->sel) {
    int t = -1;
    if (Clip *c = st->imp->findClip(id, &t)) {
      if (c->pos < a) firstTrack = t;
      a = std::min(a, c->pos);
      b = std::max(b, c->pos + c->len);
    }
  }
  if (b < a) {
    st->tip = "Select an event first: Z zooms to it.";
    return;
  }
  double len = std::max(0.2, b - a), pad = len * 0.04;
  st->viewStart = a - pad;
  st->viewLen = len + 2 * pad;
  bool was = st->playTL;
  if (was || st->playClip) stopPlay(st);
  st->playhead = a;
  if (firstTrack >= 0) { // its track in view too
    buildRows(st);
    int r = rowOfPos(st, posOfTrack(st, firstTrack));
    if (r >= 0 && (r < st->scrollRow || r >= st->scrollRow + kRows)) st->scrollRow = std::max(0, r - kRows / 2);
  }
}

// Horizontal zoom by `factor` (< 1 zooms in), keeping the time under layout x `ax` in place.
void zoomBy(State *st, double factor, double ax) {
  double tlw = kTlr - kTlx;
  double rel = std::max(0.0, std::min(1.0, (ax - kTlx) / tlw));
  double t = st->viewStart + rel * st->viewLen;
  double total = std::max(1.0, st->rangeB - st->rangeA);
  double len = std::max(0.5, std::min(st->viewLen * factor, total * 1.5));
  st->viewStart = t - rel * len;
  st->viewLen = len;
}

} // namespace olaaf
