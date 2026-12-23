// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The events of a track in the arrange window: waveforms, fades, names, crossfades, and where dragged events land.

#include "events_lane.h"

#include <algorithm>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "colors.h"
#include "event_drawing.h"
#include "layout.h"
#include "rows.h"
#include "session_info.h"
#include "view.h"
#include "widgets.h"

namespace olaaf {

namespace {

// Where an event sits in its row, cut to the visible part of the timeline.
struct EventBox {
  double x0, y0, x1, y1;
  bool visible;
  bool hasName; // wide enough for its name on top, and it has one
};

// The colors of a track's events: a light tint of the track color, and the waveform in a deeper shade of it.
struct EventColors {
  COLORREF base, tint, wave;
};

} // namespace

// Works out where an event is drawn in the row at y.
static EventBox eventBox(const State *st, const Clip &c, double y) {
  EventBox e{xAtTime(st, c.pos), y + 4, xAtTime(st, c.pos + c.len), y + kRowH - 4, false, false};
  e.visible = e.x1 >= kTlx && e.x0 <= kTlr;
  e.x0 = std::max(e.x0, kTlx + 1);
  e.x1 = std::min(e.x1, kTlr - 1);
  if (e.x1 - e.x0 < 1) e.x1 = e.x0 + 1;
  e.hasName = e.x1 - e.x0 > 30 && !c.name.empty();
  return e;
}

// Returns the colors for a track's events; those of a track that stays out are gray.
static EventColors eventColors(State *st, const Track &t) {
  const COLORREF base = t.import ? trackColorRef(st, t) : theme().off;
  if (darkTheme()) return {base, mixColor(base, kPanel, 0.55), mixColor(base, RGB(255, 255, 255), 0.15)};
  return {base, mixColor(base, kPanel, 0.72), mixColor(base, RGB(0, 0, 0), 0.25)};
}

// Draws an event that will be imported and heard: tint, waveform and fades.
static void paintSounding(State *st, const Gfx &g, const Clip &c, const EventBox &e, const EventColors &col,
                          bool selected) {
  const double x0 = e.x0, x1 = e.x1, y0 = e.y0, y1 = e.y1;
  if (selected) {
    g.rfill(x0 - 2, y0 - 2, x1 + 2, y1 + 2, 6, kInk);
    g.rfill(x0 - 1, y0 - 1, x1 + 1, y1 + 1, 5, kPanel);
  }
  if (x1 - x0 > 8) {
    g.rfill(x0, y0, x1, y1, 4, col.base); // the clip start shows as a colored left edge
    g.rfill(x0 + 2, y0, x1, y1, 4, col.tint);
    g.fill(x0 + 2, y0, std::min(x1, x0 + 6), y1, col.tint);
  } else g.fill(x0, y0, x1, y1, col.tint);

  // The waveform sits under the name. Its time starts at the event's own left edge, not at the visible one.
  const double start = xAtTime(st, c.pos), spp = secondsPerPixel(st);
  paintWave(st, g, c, x0 + 2, e.hasName ? y0 + 11 : y0, x1 - 1, y1, start, spp, col.wave);
  if (!st->opt->fades) return;

  // Smooth fades, the faded part darker. Crossfade lines are drawn once the track is done.
  const double end = start + c.len / spp;
  const COLORREF shade = darkTheme() ? mixColor(col.tint, RGB(0, 0, 0), 0.45) : mixColor(col.tint, kPanel, 0.6);
  paintFade(g, start, start + c.fadeIn.len / spp, y0, y1, c.fadeIn.shape, true, true, shade, kFadeLine);
  paintFade(g, end - c.fadeOut.len / spp, end, y0, y1, c.fadeOut.shape, false, true, shade, kFadeLine);
}

// Draws a muted event: only a frame and a pale waveform.
static void paintMuted(State *st, const Gfx &g, const Clip &c, const EventBox &e, const EventColors &col,
                       bool selected) {
  if (selected) g.fill(e.x0 - 2, e.y0 - 2, e.x1 + 2, e.y1 + 2, kInk);
  g.box(e.x0, e.y0, e.x1, e.y1, col.base, kPanel);
  paintWave(st, g, c, e.x0 + 1, e.hasName ? e.y0 + 11 : e.y0 + 1, e.x1 - 1, e.y1 - 1, xAtTime(st, c.pos),
            secondsPerPixel(st), mixColor(col.base, kPanel, 0.55));
}

// Draws an event that was removed from the import: an empty frame with a line across.
static void paintRemoved(const Gfx &g, const EventBox &e, bool selected) {
  g.box(e.x0, e.y0, e.x1, e.y1, selected ? kInk : kLine, kPanel);
  g.line(e.x0, e.y1, e.x1, e.y0, kLine);
}

// Returns whether an event uses an audio file that was not found.
static bool missesFile(State *st, const Clip &c) {
  const std::vector<Media> &media = st->imp->session().media;
  return std::any_of(c.sources.begin(), c.sources.end(), [&](const auto &src) {
    if (src.media < 0 || src.media >= (int)media.size()) return false;
    const Media &m = media[(size_t)src.media];
    return m.kind != MediaKind::Embedded && m.foundPath.empty();
  });
}

// Draws one event of a track.
static void paintEvent(State *st, const Gfx &g, const Track &t, const Clip &c, const EventBox &e,
                       const EventColors &col) {
  const bool selected = st->sel.count(c.id) > 0;
  if (c.excluded) paintRemoved(g, e, selected);
  else if (c.mute) paintMuted(st, g, c, e, col, selected);
  else paintSounding(st, g, c, e, col, selected);

  // A file not found: a red corner (no waveform can come from it), never wider than the event itself.
  const bool missing = missesFile(st, c);
  if (missing && !c.excluded) {
    double k = std::min(12.0, std::max(2.0, e.x1 - e.x0));
    g.polyAA({{e.x1 - k, e.y0}, {e.x1, e.y0}, {e.x1, e.y0 + k}}, kRed);
  }

  if (e.hasName) {
    // On a stereo track combined from two mono tracks: which side this event plays on.
    std::string label = c.mute ? "M  " : "";
    if (t.isCombined() && c.sources.size() == 1 && (c.side == 1 || c.side == 2)) label += c.side == 1 ? "L  " : "R  ";
    label += c.name;
    g.text(st->fClip, c.excluded || c.mute || !t.import ? kMute : kInk, label, e.x0 + 4, e.y0,
           e.x1 - (missing ? 13 : 3), e.y0 + 12, DT_LEFT);
  }
}

// Draws the crossfades of a track: where two events overlap, both curves show as an X on top.
static void paintCrossfades(State *st, const Gfx &g, const Track &t, double y, const EventColors &col) {
  const double y0 = y + 4, y1 = y + kRowH - 4, spp = secondsPerPixel(st);
  for (const Clip &p : t.clips) {
    const double pEnd = p.pos + p.len;
    if (p.excluded || p.mute || pEnd < st->viewStart || p.pos > st->viewStart + st->viewLen) continue;
    for (const Clip &q : t.clips) {
      if (q.pos <= p.pos || q.pos >= pEnd || q.excluded || q.mute) continue;
      const double end = xAtTime(st, pEnd), start = xAtTime(st, q.pos);
      const double out = std::max(p.fadeOut.len / spp, end - start), in = std::max(q.fadeIn.len / spp, end - start);

      // The earlier event shows under its fade-out curve again, so only the part both fades take away stays dark.
      const bool within = end - out >= start - 1; // the fade-out lies within the overlap
      paintFade(g, end - out, end, y0, y1, p.fadeOut.shape, false, within, col.tint, kFadeLine, true);
      paintFade(g, start, start + in, y0, y1, q.fadeIn.shape, true, false, 0, kFadeLine);

      // The later event's name again, now that the curves lie over it.
      const double nameL = std::max(kTlx, start), nameR = std::min(kTlr, xAtTime(st, q.pos + q.len));
      if (nameR - nameL > 30 && !q.name.empty())
        g.text(st->fClip, kInk, q.name, nameL + 4, y0, nameR - 3, y0 + 12, DT_LEFT);
    }
  }
}

void paintEvents(State *st, const Gfx &g, int row, double y) {
  const Track &t = st->imp->session().tracks[(size_t)st->rows[(size_t)row].track];
  const EventColors colors = eventColors(st, t);
  for (const Clip &c : t.clips) {
    const EventBox e = eventBox(st, c, y);
    if (!e.visible) continue;
    paintEvent(st, g, t, c, e, colors);
    ClipHit h;
    h.r = devRect(st, e.x0, e.y0, e.x1, e.y1);
    h.id = c.id;
    st->clipHits.push_back(h);
  }
  if (st->opt->fades) paintCrossfades(st, g, t, y, colors);
  if (!t.import) return;

  // A / the Automation box: every track; V / P: only the tracks they were pressed on.
  const auto shown = st->laneShow.find(laneKey(st, t.uid));
  const int own = shown == st->laneShow.end() ? 0 : shown->second;
  const int lanes = st->opt->showAutomation ? 3 | own : own;
  if (lanes) paintAutomation(st, g, t, y, secondsPerPixel(st), lanes, own & 2);
}

void paintDropPreview(State *st, const Gfx &g) {
  if (!st->dragging(Drag::Events) || st->dragRows == 0) return;
  const int by = st->dragBlocked ? st->dragRows : st->dragEff;
  for (int v = 0; v < kRows && st->scrollRow + v < (int)st->rows.size(); v++) {
    const Row &from = st->rows[(size_t)(st->scrollRow + v)];
    if (from.kind != RowKind::Track) continue;
    const int to = rowOfPos(st, posOfTrack(st, from.track) + by) - st->scrollRow;
    if (to < 0 || to >= kRows) continue;
    for (const Clip &c : st->imp->session().tracks[(size_t)from.track].clips) {
      if (!st->sel.count(c.id)) continue;
      const EventBox e = eventBox(st, c, kLT + to * kRowH);
      if (!e.visible) continue;
      if (st->dragBlocked) { // a hole with a red frame and a cross: not here
        g.rfill(e.x0 - 2, e.y0 - 2, e.x1 + 2, e.y1 + 2, 6, kRed);
        g.rfill(e.x0, e.y0, e.x1, e.y1, 4, kPanel);
        g.line(e.x0 + 3, e.y0 + 3, e.x1 - 3, e.y1 - 3, kRed);
        g.line(e.x0 + 3, e.y1 - 3, e.x1 - 3, e.y0 + 3, kRed);
      } else g.rbox(e.x0, e.y0, e.x1, e.y1, 4, kBlue, kBlueSoft);
    }
  }
}

} // namespace olaaf
