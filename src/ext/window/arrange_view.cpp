// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The arrange window: puts the header row and the rows of folders and tracks together, and draws what lies over them:
// the playheads, the line where dragged tracks land, the scrollbars and the selection frame.

#include "arrange_view.h"

#include <algorithm>
#include <string>

#include "../../core/util.h"
#include "../dialog.h"
#include "../round.h"
#include "../theme.h"
#include "arrange_header.h"
#include "colors.h"
#include "events_lane.h"
#include "layout.h"
#include "playback.h"
#include "rows.h"
#include "track_header.h"
#include "view.h"
#include "widgets.h"

namespace olaaf {

// Draws the visible rows: folders, tracks with their events, and the line for a new track.
static void paintRows(State *st, const Gfx &g) {
  const int count = (int)st->rows.size();
  st->scrollRow = std::max(0, std::min(st->scrollRow, std::max(0, count - kRows)));
  st->lanesRc = devRect(st, kTlx, kLT, kTlr, kLB);
  st->clipHits.clear();
  addHit(
      st, kTlx, kLT, kTlr, kLB, H_LANES, 0,
      "Click selects, Shift-click adds. Drag or arrow up / down moves events to another track, M mutes, Delete removes.");

  const int last = std::min(count, st->scrollRow + kRows);
  double y = kLT;
  for (int row = st->scrollRow; row < last; row++, y += kRowH) {
    const Row &r = st->rows[(size_t)row];
    if (r.kind == RowKind::Folder) {
      int folder = folderIndex(st->imp->session(), r.folder);
      if (folder >= 0) paintFolderRow(st, g, folder, y);
      continue;
    }
    g.fill(kL + 1, y + kRowH - 1, kR - 1, y + kRowH, kSoft);
    if (r.kind == RowKind::NewTrack) paintDropRow(st, g, row, y);
    else {
      paintTrackHeader(st, g, row, y);
      paintEvents(st, g, row, y);
    }
  }
}

// Draws a playhead at `time`: a line through the tracks, `width` pixels wide, with a small arrow that ends at `tip`.
static void paintPlayhead(State *st, const Gfx &g, double time, double width, double tip, COLORREF color) {
  const double x = xAtTime(st, time);
  if (x < kTlx || x > kTlr) return;
  g.fill(x - width / 2, kLT, x + width / 2, kLB, color);
  g.poly({{x - 5, tip - 7}, {x + 5, tip - 7}, {x, tip}}, color);
}

// Draws the playhead of the timeline, or the one that moves through a single event while listening to it.
static void paintPlayheads(State *st, const Gfx &g) {
  if (!st->playClip) paintPlayhead(st, g, playheadTime(st), st->playTL ? 2 : 1, kLT - 1, st->playTL ? kBlue : kMute);
  else if (st->playPos >= 0)
    if (const Clip *c = st->imp->findClip(st->playClip)) paintPlayhead(st, g, c->pos + st->playPos, 2, kLT, kBlue);
}

// Draws a line where the dragged tracks will land, and what is being carried next to the mouse.
static void paintTrackDrop(State *st, const Gfx &g) {
  if (!st->dragging(Drag::Tracks) || st->dropRow < 0) return;
  const Session &s = st->imp->session();
  const int slot = std::min(st->dropRow, (int)st->rows.size() - 1);
  const double y = kLT + (slot - st->scrollRow) * kRowH;
  if (y >= kLT - 1 && y <= kLB + 1) {
    const std::string key = dropKey(st, st->dropRow);
    const Folder *f = st->opt->folders && !key.empty() ? s.folder(key) : nullptr;
    const double x = kL + (!f ? 0 : f->parent.empty() ? 16 : 32);
    g.fill(x + 1, y - 1, kTlr, y + 2, kBlue);
    g.fill(x + 1, y - 4, x + 4, y + 5, kBlue);
  }
  const std::string what = st->selTracks.size() == 1 ? s.tracks[(size_t)*st->selTracks.begin()].name
                                                     : strprintf("%zu tracks", st->selTracks.size());
  const double mouseY = st->layoutY(st->dragMouseY), w = std::min(200.0, g.width(st->fSmall, what) + 16);
  g.fill(kL + 60, mouseY + 8, kL + 60 + w, mouseY + 28, kBlue);
  g.text(st->fSmall, kWhiteFixed, what, kL + 68, mouseY + 8, kL + 60 + w - 4, mouseY + 28, DT_LEFT);
}

// Draws the vertical scrollbar, for the tracks.
static void paintVerticalScrollbar(State *st, const Gfx &g) {
  const double l = kTlr, r = kR - 1;
  g.fill(l, kLT, r, kLB, theme().track);
  g.fill(l, kLT, l + 1, kLB, kSoft);
  const int count = (int)st->rows.size();
  const bool scrolls = count > kRows;
  const double thumb = scrolls ? std::max(24.0, (kLB - kLT) * kRows / count) : kLB - kLT;
  const double top = scrolls ? kLT + (kLB - kLT - thumb) * st->scrollRow / (count - kRows) : kLT;
  g.fill(l + 3, top + 2, r - 2, top + thumb - 2, scrolls ? theme().thumb : kSoft);
  st->vTrack = devRect(st, l, kLT, r, kLB);
  st->vThumb = devRect(st, l, top, r, top + thumb);
  addHit(st, l, kLT, r, kLB, H_NONE, 0, "Drag to scroll through the tracks. The mouse wheel works too.");
}

// Draws the horizontal scrollbar, for the time.
static void paintHorizontalScrollbar(State *st, const Gfx &g) {
  const double t = kLB + 1, b = t + kSb, width = kTlr - kTlx;
  g.fill(kL + 1, kLB, kR - 1, kLB + 1, kLine);
  g.fill(kTlx, t, kTlr, b, theme().track);
  const double total = st->rangeB - st->rangeA;
  const double shown = std::min(1.0, st->viewLen / std::max(1e-9, total));
  const double thumb = std::max(24.0, width * shown);
  const double pos = total > st->viewLen ? (st->viewStart - st->rangeA) / (total - st->viewLen) : 0;
  const double x = kTlx + (width - thumb) * std::max(0.0, std::min(1.0, pos));
  g.fill(x + 2, t + 3, x + thumb - 2, b - 2, shown < 1.0 ? theme().thumb : kSoft);
  st->hTrack = devRect(st, kTlx, t, kTlr, b);
  st->hThumb = devRect(st, x, t, x + thumb, b);
  addHit(st, kTlx, t, kTlr, b, H_NONE, 0, "Drag to move through time, or use + and \xe2\x88\x92 to zoom.");
}

// Draws the frame pulled up with the mouse to select events.
static void paintMarquee(State *st, const Gfx &g) {
  const double l = st->layoutX(std::min(st->mqX0, st->mqX1)), r = st->layoutX(std::max(st->mqX0, st->mqX1));
  const double t = st->layoutY(std::min(st->mqY0, st->mqY1)), b = st->layoutY(std::max(st->mqY0, st->mqY1));
  g.fill(l, t, r, t + 1, kBlue);
  g.fill(l, b - 1, r, b, kBlue);
  g.fill(l, t, l + 1, b, kBlue);
  g.fill(r - 1, t, r, b, kBlue);
}

void paintArrange(State *st, const Gfx &g) {
  st->peakSeen = st->peaks.version();
  buildRows(st);
  g.fill(kL, kAT, kR, kAB, kPanel); // square here; the rounded corners are put on at the end
  paintCorner(st, g);
  paintRuler(st, g);
  paintRows(st, g);
  paintDropPreview(st, g);
  paintPlayheads(st, g);
  paintTrackDrop(st, g);
  paintVerticalScrollbar(st, g);
  paintHorizontalScrollbar(st, g);
  if (st->marquee) paintMarquee(st, g);
  olRoundCorners(g.dc, g.X(kL), g.Y(kAT), g.X(kR), g.Y(kAB), 12 * g.s, kFace, kLine);
}

} // namespace olaaf
