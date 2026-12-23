// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The header row of the arrange window: the corner over the track names (track count, empty tracks, Sort, Sub groups and
// + Folder) and the ruler with its markers, the play button, the automation switch and the zoom.

#include "arrange_header.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "colors.h"
#include "layout.h"
#include "playback.h"
#include "session_info.h"
#include "view.h"
#include "widgets.h"

namespace olaaf {

static const double kRowT = kAT + 1;        // top of the header row
static const double kRowB = kRowT + kRuler; // ... and its bottom
static const double kCornerR = kL + kHdr;   // right end of the corner over the track names
static const double kTransportL = kR - 356; // from here on the ruler gives way to the play and zoom buttons

// Draws a 14 x 14 checkbox at x, centered on cy: the small size of the header row.
static void smallCheckbox(const Gfx &g, double x, double cy, bool on) {
  if (on) {
    g.rfill(x, cy - 7, x + 14, cy + 7, 4, kBlue);
    g.check(x - 1, cy - 8, kWhite);
  } else g.rbox(x, cy - 7, x + 14, cy + 7, 4, theme().empty, kPanel);
}

// Draws the red "No audio found" flag at the left of the corner, with less text (or none) when `room` ends too early.
// Returns where the space behind it starts.
static double paintNoAudioFlag(State *st, const Gfx &g, double room) {
  const char *fl = "No audio found";
  double fw = g.width(st->fSmall, fl) + 34;
  if (kL + 16 + fw > room) {
    fl = "No audio";
    fw = g.width(st->fSmall, fl) + 34;
  }
  if (kL + 16 + fw > room) {
    fl = "";
    fw = 26;
  }
  g.rfill(kL + 8, kRowT + 5, kL + 8 + fw, kRowB - 5, 9, RGB(0xd2, 0x3c, 0x32));
  double fx = kL + 17, fy = kRowT + kRuler / 2.0;
  g.fill(fx, fy - 6, fx + 1.4, fy + 7, kWhiteFixed);                                   // the pole
  g.poly({{fx + 1.4, fy - 6}, {fx + 9, fy - 3.5}, {fx + 1.4, fy - 0.5}}, kWhiteFixed); // the flag
  if (*fl) g.text(st->fSmall, kWhiteFixed, fl, kL + 30, kRowT + 5, kL + 8 + fw, kRowB - 5, DT_LEFT);
  addHit(
      st, kL + 8, kRowT + 5, kL + 8 + fw, kRowB - 5, H_MISS_OPEN, 0,
      "No audio found: none of the audio files this AAF points to was found. Click to locate them (a file or a folder).");
  return kL + 16 + fw;
}

// Draws the track count at the left of the corner, in its short form or not at all when `room` ends too early (the
// Import button says how many, too). Returns where the space behind it starts.
static double paintTrackCount(State *st, const Gfx &g, double room) {
  int importing = 0, inAaf = 0;
  for (const Track &t : st->imp->session().tracks) {
    if (t.created) continue;
    inAaf++;
    importing += t.import;
  }
  std::string count = strprintf("%d of %d tracks", importing, inAaf);
  if (kL + 18 + g.width(st->fSmall, count) > room) count = strprintf("%d / %d", importing, inAaf);
  double w = g.width(st->fSmall, count);
  if (kL + 18 + w > room) return kL + 12;
  g.text(st->fSmall, kMute, count, kL + 12, kRowT, kL + 14 + w, kRowB, DT_LEFT);
  addHit(st, kL + 4, kRowT, kL + 14 + w, kRowB, H_NONE, 0, "Tracks that will be imported, of the tracks in the AAF.");
  return kL + 18 + w;
}

// Draws the "n empty" link at x: one click deletes the tracks with nothing at all on them. Left out without room.
static void paintEmptyTracks(State *st, const Gfx &g, size_t empty, const std::string &link, double x, double right) {
  const std::string brief = strprintf("%zu empty \xc3\x97", empty);
  if (x + g.width(st->fSmall, brief) > right) return;
  const std::string &label = x + g.width(st->fSmall, link) + 6 > right ? brief : link;
  double w = g.width(st->fSmall, label);
  g.text(st->fSmall, kBlue, label, x, kRowT, x + w + 2, kRowB, DT_LEFT);
  const char *it = empty == 1 ? "it" : "them";
  addHit(st, x - 2, kRowT + 4, x + w + 4, kRowB - 4, H_REMOVE_EMPTY, 0,
         strprintf("%zu track%s with nothing on %s: no events (not even removed ones), no automation. Click to delete "
                   "%s before the import (Cmd/Ctrl+Z brings %s back).",
                   empty, empty == 1 ? "" : "s", it, it, it));
}

void paintCorner(State *st, const Gfx &g) {
  const Session &s = st->imp->session();
  const ImportOptions &opt = *st->opt;
  g.fill(kCornerR, kRowT, kCornerR + 1, kAB - 1, kLine);

  // Right: + Folder, Sort and Sub groups; left: the count (or the red flag) and "n empty"; each gets shorter if needed.
  const size_t empty = st->imp->emptyTracks().size();
  const std::string emptyLink = empty ? strprintf("\xc2\xb7 %zu empty \xc3\x97", empty) : std::string();
  const double emptyW = empty ? g.width(st->fSmall, emptyLink) + 6 : 0;
  const bool sorted = opt.folders && !s.folders.empty();
  const char *sortLabel = sorted ? "Unsort" : "Sort", *groupLabel = "Sub groups";
  const double sortW = g.width(st->fBody, sortLabel), groupW = g.width(st->fSmall, groupLabel);

  // No room for "n empty" next to the rest: "+ Folder" becomes "+" (its hint says what it does).
  const char *folderLabel = "+ Folder";
  double folderW = g.width(st->fBody, folderLabel);
  if (empty && kL + 12 + g.width(st->fSmall, strprintf("%zu empty \xc3\x97", empty)) + 10 >
                   kCornerR - 24 - folderW - sortW - 18 - groupW - 20 - 10) {
    folderLabel = "+";
    folderW = g.width(st->fBody, folderLabel);
  }
  g.text(st->fBody, kBlue, folderLabel, kCornerR - 12 - folderW, kRowT, kCornerR - 10, kRowB, DT_RIGHT);
  addHit(st, kCornerR - 18 - folderW, kRowT + 4, kCornerR - 6, kRowB - 4, H_NEW_FOLDER, 0,
         "Add a folder (with the selected tracks in it). Drag track names onto a folder to put them in.");

  // Sort: into DX, FX, MX, BG by name. Once there are folders the same spot says Unsort: the AAF's order again.
  const double sortR = kCornerR - 24 - folderW;
  g.text(st->fBody, kBlue, sortLabel, sortR - sortW, kRowT, sortR, kRowB, DT_RIGHT);
  addHit(
      st, sortR - sortW - 4, kRowT + 4, sortR + 4, kRowB - 4, sorted ? H_SORT_RESET : H_SORT_NOW, 0,
      sorted
          ? "Take the tracks out of all folders and put them back in the AAF's order (Cmd/Ctrl+Z undoes it)."
          : "Sort the tracks into DX, FX, MX and BG by their names (Cmd/Ctrl+Z undoes it). The words: Options \xe2\x80\xba Sorting.");

  // Sub groups (foodgroups): numbered tracks get a folder of their own inside DX, FX, MX and BG
  // ("FX A 1", "FX A 2" -> FX > FX A).
  const double groupX = sortR - sortW - 18 - groupW - 20;
  smallCheckbox(g, groupX, kRowT + kRuler / 2.0, opt.subFolders);
  g.text(st->fSmall, kInk, groupLabel, groupX + 20, kRowT, groupX + 24 + groupW, kRowB, DT_LEFT);
  addHit(
      st, groupX - 4, kRowT + 4, groupX + 24 + groupW, kRowB - 4, H_SORT_SUBS, 0,
      "Sub groups (foodgroups): Sort also puts numbered groups into folders of their own inside DX, FX, MX and BG: FX A 1, FX_A_2, fx-a3 "
      "go to FX \xe2\x80\xba FX A, FX B 1, FX B 2 to FX \xe2\x80\xba FX B. Spaces, dashes and underscores count as the same.");

  // No audio at all: a red flag in the corner. Without room for it the header still says it.
  const double right = groupX - 10;
  int found = 0, total = 0;
  mediaCount(st, &found, &total);
  const bool noAudio = total > 0 && found == 0 && kL + 42 + emptyW <= right;
  const double x = noAudio ? paintNoAudioFlag(st, g, right - emptyW) : paintTrackCount(st, g, right - emptyW);
  if (empty) paintEmptyTracks(st, g, empty, emptyLink, x, right);
}

// Keeps the shown part of the timeline inside the edit, which has a little air at both ends.
static void clampView(State *st) {
  double a, b;
  sessionRange(st->imp->session(), &a, &b);
  st->rangeA = a - (b - a) * 0.02;
  st->rangeB = b + (b - a) * 0.02;
  double maxStart = std::max(st->rangeA, st->rangeB - st->viewLen);
  st->viewStart = std::max(std::min(st->viewStart, maxStart), std::min(st->rangeA, maxStart));
}

// Returns the ruler's step in seconds for a zoom: the first round step that is at least 110 layout pixels wide.
static double niceStep(double secPerPx) {
  static const double steps[] = {0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600};
  for (double s : steps)
    if (s / secPerPx >= 110) return s;
  return 7200;
}

// Draws the AAF's markers: a line through the tracks with a small name flag in the ruler.
static void paintMarkers(State *st, const Gfx &g) {
  for (const Marker &m : st->imp->session().markers) {
    double px = xAtTime(st, m.pos);
    if (px < kTlx || px > kTlr) continue;
    COLORREF mc = m.color ? rgbToRef(m.color) : kRed;
    g.fill(px, kRowT + 17, px + 2, kLB, mc);
    if (!m.name.empty()) {
      double w = std::min(90.0, g.width(st->fClip, m.name) + 8);
      g.fill(px, kRowT + 17, std::min(px + w, kTlr), kRowT + 29, mc);
      g.text(st->fClip, kWhiteFixed, m.name, px + 3, kRowT + 17, std::min(px + w, kTlr), kRowT + 29, DT_LEFT);
    }
  }
}

// Draws the play button with the playhead's time, the automation switch and the zoom, at the right end of the ruler.
static void paintTransport(State *st, const Gfx &g) {
  const double top = kRowT + 5, bottom = kRowB - 5;
  g.fill(kTransportL, kRowT, kR - 1, kLT - 1, theme().track);
  if (st->host && st->host->playTimeline) {
    const bool playing = st->playTL;
    const double x = kR - 350;
    button(st, g, x, top, x + 30, bottom, playing ? "\xe2\x96\xa0" : "\xe2\x96\xb6", H_TL_PLAY, 0,
           playing ? "Stop (Space)." : "Play the timeline from the playhead (Space).", false, true, playing);
    g.text(st->fMonoSmall, playing ? kBlue : kInk, formatTC(playheadTime(st) + tcOffset(st), st->imp->session().fps),
           x + 36, kRowT, x + 120, kRowB, DT_LEFT);
  }

  const double right = kR - 8;
  button(st, g, right - 22, top, right, bottom, "+", H_ZOOM_IN, 0,
         "Zoom in (+ key, or Alt / Option + mouse wheel). Shift + mouse wheel moves through time.");
  button(st, g, right - 58, top, right - 26, bottom, "Fit", H_ZOOM_FIT, 0, "Show the whole AAF.");
  button(st, g, right - 84, top, right - 62, bottom, "\xe2\x88\x92", H_ZOOM_OUT, 0,
         "Zoom out (- key, or Alt / Option + mouse wheel).");

  const char *label = "Automation";
  const double labelW = g.width(st->fSmall, label), x = right - 96 - labelW - 20;
  smallCheckbox(g, x, (top + bottom) / 2, st->opt->showAutomation);
  g.text(st->fSmall, kInk, label, x + 20, kRowT, x + 24 + labelW, kRowB, DT_LEFT);
  addHit(
      st, x - 4, top, x + 24 + labelW, bottom, H_SHOW_AUTO, 0,
      "Show the volume (blue) and pan (purple) automation of every track (A). V / P: volume / pan of the selected track or the one under the mouse; Alt / Option + V / P: of every track. A view only, it "
      "changes nothing in the import.");
}

void paintRuler(State *st, const Gfx &g) {
  clampView(st);
  g.fill(kTlx, kRowT, kR - 1, kLT - 1, theme().track);
  g.fill(kL + 1, kLT - 1, kR - 1, kLT, kLine);

  const double step = niceStep(secondsPerPixel(st)), off = tcOffset(st);
  for (double tt = std::floor((st->viewStart + off) / step) * step; tt <= st->viewStart + off + st->viewLen;
       tt += step) {
    double px = xAtTime(st, tt - off);
    if (px < kTlx || px > kTlr) continue;

    // A short tick under the time and a faint line through the tracks; the time itself in the text face
    // (Mulish's figures are all the same width), lighter than a block of mono.
    g.fill(px, kLT - 7, px + 1, kLT, kLine);
    g.fill(px, kLT, px + 1, kLB, mixColor(theme().track, kSoft, 0.55));
    g.text(st->fTag, kMute, formatTC(tt, st->imp->session().fps), px + 4, kRowT + 1, std::min(px + 110, kTlr),
           kRowT + 18, DT_LEFT);
  }
  if (st->opt->markers) paintMarkers(st, g);
  addHit(st, kTlx, kRowT, kR - 360, kLT, H_RULER, 0, "Click to put the playhead here. Space plays from the playhead.");
  paintTransport(st, g);
}

} // namespace olaaf
