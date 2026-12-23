// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The arrange window: the ruler, the folders and tracks with their events, and the scrollbars.

#include "arrange_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../round.h"
#include "../theme.h"
#include "colors.h"
#include "event_drawing.h"
#include "gfx.h"
#include "layout.h"
#include "rows.h"
#include "session_info.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// Returns the ruler's step in seconds for a zoom: the first round step that is at least 110 layout pixels wide.
static double niceStep(double secPerPx) {
  static const double steps[] = {0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600};
  for (double s : steps)
    if (s / secPerPx >= 110) return s;
  return 7200;
}

// Draws the arrange window: the header row with the track count, Sort and + Folder, the zoom buttons, the ruler, the
// track headers with their switches, the lanes with their events (waveforms, fades, gain, names), automation,
// markers, the playhead, the drop line and the scrollbars. It registers every clickable area and event on the way.
void paintArrange(State *st, const Gfx &g) {
  st->peakSeen = st->peaks.version();
  Session &s = st->imp->session();
  ImportOptions &opt = *st->opt;
  buildRows(st);
  g.fill(kL, kAT, kR, kAB, kPanel); // square here; the rounded corners are put on at the end

  // Header corner
  double ry = kAT + 1;
  int nsel = 0;
  for (auto &t : s.tracks) nsel += t.import && !t.created;
  int real = 0;
  for (auto &t : s.tracks) real += !t.created;
  g.fill(kL + kHdr, ry, kL + kHdr + 1, kAB - 1, kLine);
  int mOk = 0, mTotal = 0;
  mediaCount(st, &mOk, &mTotal);

  // Right: Sort, Groups and + Folder; left: the count (or the red flag) and "· n empty"; each gets shorter if needed.
  size_t ne = st->imp->emptyTracks().size();
  std::string el = ne ? strprintf("\xc2\xb7 %zu empty \xc3\x97", ne) : std::string();
  double ew = ne ? g.width(st->fSmall, el) + 6 : 0;
  bool sorted = opt.folders && !s.folders.empty();
  const char *sortL = sorted ? "Unsort" : "Sort";
  const char *grpL = "Sub groups";
  double sortW = g.width(st->fBody, sortL), grpW = g.width(st->fSmall, grpL);

  // No room for "n empty" next to the rest: "+ Folder" becomes "+" (its hint says what it does).
  const char *fol = "+ Folder";
  double folW = g.width(st->fBody, fol);
  if (ne && kL + 12 + g.width(st->fSmall, strprintf("%zu empty \xc3\x97", ne)) + 10 >
                kL + kHdr - 24 - folW - sortW - 18 - grpW - 20 - 10) {
    fol = "+";
    folW = g.width(st->fBody, fol);
  }
  g.text(st->fBody, kBlue, fol, kL + kHdr - 12 - folW, ry, kL + kHdr - 10, ry + kRuler, DT_RIGHT);
  addHit(st, kL + kHdr - 18 - folW, ry + 4, kL + kHdr - 6, ry + kRuler - 4, H_NEW_FOLDER, 0,
         "Add a folder (with the selected tracks in it). Drag track names onto a folder to put them in.");

  // Sort: into DX, FX, MX, BG by name. Once there are folders the same spot says Unsort: the AAF's order again.
  double sortR = kL + kHdr - 24 - folW;
  g.text(st->fBody, kBlue, sortL, sortR - sortW, ry, sortR, ry + kRuler, DT_RIGHT);
  addHit(
      st, sortR - sortW - 4, ry + 4, sortR + 4, ry + kRuler - 4, sorted ? H_SORT_RESET : H_SORT_NOW, 0,
      sorted
          ? "Take the tracks out of all folders and put them back in the AAF's order (Cmd/Ctrl+Z undoes it)."
          : "Sort the tracks into DX, FX, MX and BG by their names (Cmd/Ctrl+Z undoes it). The words: Options \xe2\x80\xba Sorting.");

  // Sub groups (foodgroups): numbered tracks get a folder of their own inside DX, FX, MX and BG
  // ("FX A 1", "FX A 2" -> FX > FX A).
  double gx = sortR - sortW - 18 - grpW - 20, gcy = ry + kRuler / 2.0;
  if (opt.subFolders) {
    g.rfill(gx, gcy - 7, gx + 14, gcy + 7, 4, kBlue);
    g.check(gx - 1, gcy - 8, kWhite);
  } else g.rbox(gx, gcy - 7, gx + 14, gcy + 7, 4, theme().empty, kPanel);
  g.text(st->fSmall, kInk, grpL, gx + 20, ry, gx + 24 + grpW, ry + kRuler, DT_LEFT);
  addHit(
      st, gx - 4, ry + 4, gx + 24 + grpW, ry + kRuler - 4, H_SORT_SUBS, 0,
      "Sub groups (foodgroups): Sort also puts numbered groups into folders of their own inside DX, FX, MX and BG: FX A 1, FX_A_2, fx-a3 "
      "go to FX \xe2\x80\xba FX A, FX B 1, FX B 2 to FX \xe2\x80\xba FX B. Spaces, dashes and underscores count as the same.");
  const double rightEdge = gx - 10;
  double leftEnd = kL + 12; // where "· n empty" goes
  // No audio at all: a red flag in the corner (only the flag when space is short; none without room, the
  // header says it too).
  if (mTotal > 0 && mOk == 0 && kL + 42 + ew <= rightEdge) {
    const char *fl = "No audio found";
    double fw = g.width(st->fSmall, fl) + 34;
    if (kL + 16 + fw + ew > rightEdge) {
      fl = "No audio";
      fw = g.width(st->fSmall, fl) + 34;
    }
    if (kL + 16 + fw + ew > rightEdge) {
      fl = "";
      fw = 26;
    }
    leftEnd = kL + 16 + fw;
    g.rfill(kL + 8, ry + 5, kL + 8 + fw, ry + kRuler - 5, 9, RGB(0xd2, 0x3c, 0x32));
    double fx = kL + 17, fy = ry + kRuler / 2.0;
    g.fill(fx, fy - 6, fx + 1.4, fy + 7, kWhiteFixed);                                   // the pole
    g.poly({{fx + 1.4, fy - 6}, {fx + 9, fy - 3.5}, {fx + 1.4, fy - 0.5}}, kWhiteFixed); // the flag
    if (*fl) g.text(st->fSmall, kWhiteFixed, fl, kL + 30, ry + 5, kL + 8 + fw, ry + kRuler - 5, DT_LEFT);
    addHit(
        st, kL + 8, ry + 5, kL + 8 + fw, ry + kRuler - 5, H_MISS_OPEN, 0,
        "No audio found: none of the audio files this AAF points to was found. Click to locate them (a file or a folder).");
  } else {
    std::string cnt = strprintf("%d of %d tracks", nsel, real);
    if (kL + 18 + g.width(st->fSmall, cnt) + ew > rightEdge) cnt = strprintf("%d / %d", nsel, real);
    double cw = g.width(st->fSmall, cnt);
    if (kL + 18 + cw + ew <= rightEdge) { // no room: left out (the Import button says how many)
      g.text(st->fSmall, kMute, cnt, kL + 12, ry, kL + 14 + cw, ry + kRuler, DT_LEFT);
      addHit(st, kL + 4, ry, kL + 14 + cw, ry + kRuler, H_NONE, 0,
             "Tracks that will be imported, of the tracks in the AAF.");
      leftEnd = kL + 18 + cw;
    }
  }
  if (ne && leftEnd + g.width(st->fSmall, strprintf("%zu empty \xc3\x97", ne)) <=
                rightEdge) { // tracks with nothing at all on them: one click deletes them (undoable)
    std::string eTip;
    if (leftEnd + ew > rightEdge) el = strprintf("%zu empty \xc3\x97", ne);
    double ex = leftEnd, ewd = g.width(st->fSmall, el);
    g.text(st->fSmall, kBlue, el, ex, ry, ex + ewd + 2, ry + kRuler, DT_LEFT);
    eTip =
        strprintf("%zu track%s with nothing on %s: no events (not even removed ones), no automation. Click to delete "
                  "%s before the import (Cmd/Ctrl+Z brings %s back).",
                  ne, ne == 1 ? "" : "s", ne == 1 ? "it" : "them", ne == 1 ? "it" : "them", ne == 1 ? "it" : "them");
    addHit(st, ex - 2, ry + 4, ex + ewd + 4, ry + kRuler - 4, H_REMOVE_EMPTY, 0, std::move(eTip));
  }

  // Ruler
  double a, b;
  sessionRange(s, &a, &b);
  st->rangeA = a - (b - a) * 0.02;
  st->rangeB = b + (b - a) * 0.02;
  double maxStart = std::max(st->rangeA, st->rangeB - st->viewLen);
  st->viewStart = std::max(std::min(st->viewStart, maxStart), std::min(st->rangeA, maxStart));
  double tlw = kTlr - kTlx, spp = st->viewLen / tlw;
  g.fill(kTlx, ry, kR - 1, kLT - 1, theme().track);
  g.fill(kL + 1, kLT - 1, kR - 1, kLT, kLine);
  double step = niceStep(spp), off = tcOffset(st);
  for (double tt = std::floor((st->viewStart + off) / step) * step; tt <= st->viewStart + off + st->viewLen;
       tt += step) {
    double px = kTlx + (tt - off - st->viewStart) / spp;
    if (px < kTlx || px > kTlr) continue;

    // A short tick under the time and a faint line through the tracks; the time itself in the text face
    // (Mulish's figures are all the same width), lighter than a block of mono.
    g.fill(px, kLT - 7, px + 1, kLT, kLine);
    g.fill(px, kLT, px + 1, kLB, mixColor(theme().track, kSoft, 0.55));
    g.text(st->fTag, kMute, formatTC(tt, s.fps), px + 4, ry + 1, std::min(px + 110, kTlr), ry + 18, DT_LEFT);
  }
  if (opt.markers)
    for (auto &m : s.markers) {
      double px = kTlx + (m.pos - st->viewStart) / spp;
      if (px < kTlx || px > kTlr) continue;
      COLORREF mc = m.color ? rgbToRef(m.color) : kRed;
      g.fill(px, ry + 17, px + 2, kLB, mc);
      if (!m.name.empty()) {
        double w = std::min(90.0, g.width(st->fClip, m.name) + 8);
        g.fill(px, ry + 17, std::min(px + w, kTlr), ry + 29, mc);
        g.text(st->fClip, kWhiteFixed, m.name, px + 3, ry + 17, std::min(px + w, kTlr), ry + 29, DT_LEFT);
      }
    }

  // The ruler: click puts the playhead there.
  addHit(st, kTlx, ry, kR - 360, kLT, H_RULER, 0, "Click to put the playhead here. Space plays from the playhead.");

  // At the right end of the ruler: play, automation view and zoom.
  {
    double bx = kR - 8, by0 = ry + 5, by1 = ry + kRuler - 5;
    g.fill(kR - 356, ry, kR - 1, kLT - 1, theme().track);
    {
      bool pl = st->playTL;
      double phT = st->playhead < 0 ? s.firstClip() : st->playhead;
      std::string tc = formatTC(phT + tcOffset(st), s.fps);
      double px0 = kR - 350;
      if (st->host && st->host->playTimeline) {
        button(st, g, px0, by0, px0 + 30, by1, pl ? "\xe2\x96\xa0" : "\xe2\x96\xb6", H_TL_PLAY, 0,
               pl ? "Stop (Space)." : "Play the timeline from the playhead (Space).", false, true, pl);
        g.text(st->fMonoSmall, pl ? kBlue : kInk, tc, px0 + 36, ry, px0 + 120, ry + kRuler, DT_LEFT);
      }
    }
    button(st, g, bx - 22, by0, bx, by1, "+", H_ZOOM_IN, 0,
           "Zoom in (+ key, or Alt / Option + mouse wheel). Shift + mouse wheel moves through time.");
    button(st, g, bx - 58, by0, bx - 26, by1, "Fit", H_ZOOM_FIT, 0, "Show the whole AAF.");
    button(st, g, bx - 84, by0, bx - 62, by1, "\xe2\x88\x92", H_ZOOM_OUT, 0,
           "Zoom out (- key, or Alt / Option + mouse wheel).");
    const char *lab = "Automation";
    const double cw = g.width(st->fSmall, lab);
    double ax = bx - 96 - cw - 20;
    double cy = (by0 + by1) / 2;
    if (opt.showAutomation) {
      g.rfill(ax, cy - 7, ax + 14, cy + 7, 4, kBlue);
      g.check(ax - 1, cy - 8, kWhite);
    } else g.rbox(ax, cy - 7, ax + 14, cy + 7, 4, theme().empty, kPanel);
    g.text(st->fSmall, kInk, lab, ax + 20, ry, ax + 24 + cw, ry + kRuler, DT_LEFT);
    addHit(
        st, ax - 4, by0, ax + 24 + cw, by1, H_SHOW_AUTO, 0,
        "Show the volume (blue) and pan (purple) automation of every track (A). V / P: volume / pan of the selected track or the one under the mouse; Alt / Option + V / P: of every track. A view only, it "
        "changes nothing in the import.");
  }

  // Lanes
  int nrows = (int)st->rows.size();
  st->scrollRow = std::max(0, std::min(st->scrollRow, std::max(0, nrows - kRows)));
  st->lanesRc = devRect(st, kTlx, kLT, kTlr, kLB);
  st->clipHits.clear();
  addHit(
      st, kTlx, kLT, kTlr, kLB, H_LANES, 0,
      "Click selects, Shift-click adds. Drag or arrow up / down moves events to another track, M mutes, Delete removes.");
  bool dragging = st->drag == 3 && st->dragMoved && st->dragRows != 0;
  std::vector<std::array<double, 4>> ghosts; // where dragged events would land
  for (int vr = 0; vr < kRows; vr++) {
    int ri = st->scrollRow + vr;
    double y = kLT + vr * kRowH;
    if (ri >= nrows) continue;
    const Row &row = st->rows[(size_t)ri];
    if (row.kind == 1) { // folder
      int fi = folderIndex(s, row.folder);
      if (fi < 0) continue;
      Folder &f = s.folders[(size_t)fi];

      // A sub-folder sits indented under its folder; a folder counts the tracks of its sub-folders too.
      bool sub = !f.parent.empty();
      const double fx = kL + (sub ? 16 : 0);
      auto inside = [&](const Track &t) {
        if (t.group == f.key) return true;
        const Folder *tf = s.folder(t.group);
        return tf && tf->parent == f.key;
      };
      int n = 0;
      for (auto &t : s.tracks) n += inside(t);
      g.fill(kL + 1, y, kR - 1, y + kRowH, theme().track);
      g.fill(kL + 1, y + kRowH - 1, kR - 1, y + kRowH, kLine);
      if (st->drag == 4 && st->dragMoved && dropKey(st, st->dropRow) == f.key &&
          st->dropRow <= (int)st->rows.size() - 1)
        g.fill(kL + 1, y, kL + kHdr, y + kRowH - 1, kBlueSoft); // the folder they go into
      if (sub) {                                                // the folder around it runs down on the left
        const Folder *pf = s.folder(f.parent);
        g.fill(kL + 1, y, kL + 4, y + kRowH, pf && pf->color ? rgbToRef(pf->color) : kMute);
      }
      g.fill(fx + 1, y, fx + 7, y + kRowH - 1, f.color ? rgbToRef(f.color) : kMute);
      addHit(st, fx + 1, y, fx + 14, y + kRowH, H_FROW_COLOR, fi, "Set the folder color.");
      bool closed = st->closedFolders.count(f.key) > 0;
      { // the arrow: pointing right when closed, down when open
        double ax = fx + 19, ay = y + kRowH / 2.0;
        if (closed) g.polyAA({{ax - 2.5, ay - 4.5}, {ax + 3.5, ay}, {ax - 2.5, ay + 4.5}}, kInk);
        else g.polyAA({{ax - 4.5, ay - 2.5}, {ax + 4.5, ay - 2.5}, {ax, ay + 3.5}}, kMute);
      }
      addHit(st, fx + 10, y + 4, fx + 28, y + kRowH - 4, H_FOLD_TOGGLE, fi,
             closed ? "Open the folder (Alt / Option-click: all folders)."
                    : "Close the folder (Alt / Option-click: all folders). Its tracks still import.");
      if (closed) { // its events, small, so the folder's content stays readable
        COLORREF fc = f.color ? rgbToRef(f.color) : kMute;
        for (auto &t : s.tracks)
          if (inside(t) && t.import)
            for (auto &c : t.clips) {
              if (c.excluded) continue;
              double x0 = std::max((double)kTlx, kTlx + (c.pos - st->viewStart) / spp);
              double x1 = std::min((double)kTlr, kTlx + (c.pos + c.len - st->viewStart) / spp);
              if (x1 > x0)
                g.fill(x0, y + kRowH / 2.0 - 4, std::max(x0 + 1, x1), y + kRowH / 2.0 + 4, mixColor(fc, kPanel, 0.35));
            }
      }
      bool renaming = st->editKind == 2 && st->editKey == f.key;
      double nw = std::min(sub ? 104.0 : 120.0, g.width(st->fBold, f.name) + 12);
      if (!renaming) g.text(st->fBold, kInk, f.name, fx + 28, y, fx + 28 + nw, y + kRowH, DT_LEFT);
      { // "folder · 12 tracks", shorter when the row is narrow
        double room = kL + kHdr - 30 - (fx + 34 + nw);
        std::string what = strprintf("folder \xc2\xb7 %d track%s", n, n == 1 ? "" : "s");
        if (g.width(st->fSmall, what) > room) what = strprintf("%d track%s", n, n == 1 ? "" : "s");
        if (g.width(st->fSmall, what) > room) what = std::to_string(n);
        g.text(st->fSmall, kMute, what, fx + 34 + nw, y, kL + kHdr - 30, y + kRowH, DT_LEFT);
      }
      if (!renaming) // a click on the name renames the folder, like the pencil
        addHit(st, fx + 28, y + 4, kL + kHdr - 30, y + kRowH - 4, H_FROW_RENAME, fi, "Click to rename this folder.");
      g.icon("\xe2\x9c\x8e", kL + kHdr - 17, y + kRowH / 2.0 - 1, kMute, kSoft);
      addHit(st, kL + kHdr - 28, y + 4, kL + kHdr - 4, y + kRowH - 4, H_FROW_RENAME, fi, "Rename this folder.");
      continue;
    }
    g.fill(kL + 1, y + kRowH - 1, kR - 1, y + kRowH, kSoft);
    if (row.kind == 2) { // drop line for new tracks
      bool hot = dragging && posAtRow(st, ri) <= posAtRow(st, st->scrollRow + kRows) &&
                 st->dragFromPos + st->dragRows >= (int)st->order.size();
      bool trackDrop = st->drag == 4 && st->dragMoved && st->dropRow > ri;
      if (trackDrop) g.fill(kL + 1, y, kL + kHdr, y + kRowH - 1, kBlueSoft);
      g.text(st->fBody, hot || trackDrop ? kBlue : kMute,
             trackDrop ? "Outside any folder" : "+ Drop here for a new track", kL + 30, y, kL + kHdr - 6, y + kRowH,
             DT_LEFT);
      continue;
    }
    Track &tr = s.tracks[(size_t)row.track];
    bool on = tr.import;
    uint32_t eff = st->imp->trackColor(tr, opt);
    COLORREF tc = eff ? rgbToRef(eff) : RGB(0x7f, 0x9c, 0xd8);

    // Tracks inside a folder are indented, with the folder's color running down on the left.
    const Folder *inF = (opt.folders && !tr.group.empty()) ? s.folder(tr.group) : nullptr;
    const Folder *outF =
        inF && !inF->parent.empty() ? s.folder(inF->parent) : nullptr; // the folder around a sub-folder
    double ind = inF ? (outF ? 32 : 16) : 0, hx = kL + ind;
    if (!on) g.fill(kL + 1, y, kR - 1, y + kRowH - 1, theme().track);
    if (outF) g.fill(kL + 1, y, kL + 4, y + kRowH, outF->color ? rgbToRef(outF->color) : kMute);
    if (inF)
      g.fill(kL + (outF ? 17 : 1), y, kL + (outF ? 20 : 4), y + kRowH, inF->color ? rgbToRef(inF->color) : kMute);
    bool trSel = st->selTracks.count(row.track) > 0;
    bool grabbed = trSel && st->drag == 4 && st->dragMoved;
    if (trSel) g.fill(hx + 7, y, kL + kHdr, y + kRowH - 1, kBlueSoft);
    g.fill(hx + 1, y, hx + 7, y + kRowH - 1, on ? tc : theme().off);
    addHit(st, hx + 1, y, hx + 14, y + kRowH, H_TRACK_COLOR, row.track,
           "Set the track color. Without one, a track takes the color of its folder.");
    double cy = y + (kRowH - 18) / 2;
    if (on) {
      g.rfill(hx + 20, cy + 1, hx + 36, cy + 17, 4, kBlue);
      g.check(hx + 20, cy + 1, kWhite);
    } else g.rbox(hx + 20, cy + 1, hx + 36, cy + 17, 4, theme().empty, kPanel);
    addHit(st, hx + 16, y + 2, hx + 42, y + kRowH - 2, H_TRACK_CHECK, row.track, "Import this track or leave it out.");
    double nameR = tr.created ? kL + kHdr - 34 : kL + kHdr - 8;
    { // solo: for listening here only
      bool so = st->solo.count(tr.uid) > 0;
      double sr = nameR, sl = sr - 22;
      if (so || st->hoverRow == ri || trSel) {
        COLORREF soC = RGB(0xe8, 0xc5, 0x47);
        if (so) {
          g.rfill(sl, y + 8, sr, y + kRowH - 8, 5, soC);
          g.text(st->fSmall, RGB(0x22, 0x1c, 0x08), "S", sl, y + 8, sr, y + kRowH - 8, DT_CENTER);
        } else {
          g.rbox(sl, y + 8, sr, y + kRowH - 8, 5, kLine, kPanel);
          g.text(st->fSmall, kMute, "S", sl, y + 8, sr, y + kRowH - 8, DT_CENTER);
        }
      }
      addHit(
          st, sl, y + 6, sr, y + kRowH - 6, H_TRACK_SOLO, row.track,
          so ? "Solo is on: only this track plays. Click to turn it off (Shift + S)."
             : "Solo: only this track plays (Shift + S for the selected event's track). One track at a time; listening only, "
               "the import is not changed.");
      nameR = sl - 4;
    }
    bool hot = st->hoverRow == ri || trSel;    // the track's tools show under the mouse
    if (st->host && st->host->projectTracks) { // put the events on an existing REAPER track
      bool matched = !tr.target.empty();
      if (hot || matched) g.icon("\xe2\x87\xa5", nameR - 9, y + kRowH / 2.0, matched ? kBlue : kMute, kPanel);
      addHit(st, nameR - 18, y + 4, nameR, y + kRowH - 4, H_TRACK_DEST, row.track,
             "Put this track on a track that is already in your REAPER project (or on a new one).");
      nameR -= 18;
    }
    if (opt.folders) {
      if (hot) g.icon("\xe2\x96\xbe", nameR - 9, y + kRowH / 2.0, kMute, kPanel);
      addHit(st, nameR - 18, y + 4, nameR, y + kRowH - 4, H_TRACK_FOLDERMENU, row.track,
             "Choose the folder for this track.");
      nameR -= 18;
    }
    { // L+R: combine an .L / .R pair into one stereo track, or split it again (right-click: swap L / R)
      bool sw = false;
      for (auto &c : tr.clips) sw = sw || c.swapLR;
      bool combined = tr.channels == 2 && !tr.mergedFrom.empty();
      int partner = combined ? -1 : st->imp->stereoPartner(row.track);
      if (combined || partner >= 0) {
        const char *badge = sw ? "R+L" : "L+R";
        if (combined)
          g.rbox(nameR - 30, y + 11, nameR - 2, y + 25, 4, sw ? kWarn : theme().blueLine,
                 sw ? mixColor(kWarn, kPanel, 0.8) : kBlueSoft);
        else g.rbox(nameR - 30, y + 11, nameR - 2, y + 25, 4, kLine, kPanel);
        g.text(st->fClip, combined ? (sw ? kWarn : kBlue) : kMute, badge, nameR - 30, y + 11, nameR - 2, y + 25,
               DT_CENTER);
        std::string tip =
            combined
                ? "One stereo track from " + tr.mergedFrom + ". Click to split it into the two mono tracks again." +
                      (sw ? " Left and right are exchanged." : "") + " Right-click the name to swap left and right."
                : "Click to combine " + tr.name + " and " + s.tracks[(size_t)partner].name + " into one stereo track.";
        addHit(st, nameR - 30, y + 9, nameR - 2, y + 27, H_TRACK_STEREO, row.track, std::move(tip));
        nameR -= 34;
      } else if (tr.channels >= 2) { // a stereo (or multichannel) file: information only
        const char *badge = tr.channels == 2 ? (sw ? "R/L" : "ST") : "MC";
        g.text(st->fClip, sw ? kWarn : kMute, badge, nameR - 30, y + 11, nameR - 2, y + 25, DT_CENTER);
        std::string tip = tr.channels == 2 ? std::string(sw ? "Stereo, left and right exchanged." : "Stereo.") +
                                                 " Right-click the name to swap left and right for the whole track."
                                           : strprintf("%d channels.", tr.channels);
        addHit(st, nameR - 30, y + 9, nameR - 2, y + 27, H_NONE, 0, std::move(tip));
        nameR -= 34;
      }
    }
    COLORREF nameC = (on && !grabbed) ? kInk : kMute;
    if (st->editKind == 4 && st->editTrack == row.track) nameC = trSel ? kBlueSoft : kPanel; // the editor sits on top
    double nx = hx + 48;

    // The name: smaller regular type; a long name takes two lines, the full name shows in the footer.
    std::string sub = !tr.target.empty() ? "\xe2\x86\x92 " + tr.targetName +
                                               (opt.overwriteEnvelopes ? "  (envelopes overwritten)" : "")
                                         : tr.mergedFrom;

    // Renamed: the AAF's name stays readable underneath, in gray.
    if (!tr.aafName.empty() && tr.name != tr.aafName && tr.target.empty())
      sub = tr.aafName + (tr.mergedFrom.empty() ? std::string() : "  (" + tr.mergedFrom + ")");
    if (sub.empty() && st->imp->trackIsEmpty(row.track)) sub = "empty";
    bool cutName = false, cutSub = false;
    std::vector<std::string> nl = fitLines(g, st->fName, tr.name, nameR - nx, sub.empty() ? 2 : 1, &cutName);
    if (nl.empty()) nl.push_back(std::string());
    if (sub.empty() && nl.size() == 1) g.text(st->fName, nameC, nl[0], nx, y, nameR, y + kRowH, DT_LEFT);
    else if (sub.empty()) {
      g.text(st->fName, nameC, nl[0], nx, y + 3, nameR, y + 18, DT_LEFT);
      g.text(st->fName, nameC, nl[1], nx, y + 17, nameR, y + kRowH - 2, DT_LEFT);
    } else {
      g.text(st->fName, nameC, nl[0], nx, y + 3, nameR, y + 19, DT_LEFT);
      std::vector<std::string> sl = fitLines(g, st->fTiny, sub, nameR - nx, 1, &cutSub);
      g.text(st->fTiny, !tr.target.empty() ? kBlue : kMute, sl.empty() ? "" : sl[0], nx, y + 19, nameR, y + kRowH - 3,
             DT_LEFT);
    }
    if (!on && nl.size() == 1 && sub.empty())
      g.fill(nx, y + kRowH / 2, std::min(nameR, nx + g.width(st->fName, nl[0])), y + kRowH / 2 + 1, kMute);
    std::string nt =
        (cutName || cutSub) ? tr.name + (sub.empty() ? "" : "  \xc2\xb7  " + sub) + "   \xe2\x80\x94  " : std::string();
    nt +=
        "Click selects, Shift or Cmd / Ctrl-click adds, double-click renames. Drag over names to select several, drag selected "
        "names to move them.";
    if (grabbed) g.fill(kL + kHdr - 3, y, kL + kHdr, y + kRowH - 1, kBlue); // picked up
    addHit(st, hx + 44, y + 2, nameR, y + kRowH - 2, H_TRACK_NAME, row.track, std::move(nt));
    if (tr.created) { // a track added here can be deleted again; AAF tracks cannot
      button(st, g, kL + kHdr - 28, y + 8, kL + kHdr - 8, y + kRowH - 8, "\xc3\x97", H_TRACK_DELETE, row.track,
             "Delete this new track. Its events go back to the AAF tracks they came from.");
    }

    // Events
    for (auto &c : tr.clips) {
      double x0 = kTlx + (c.pos - st->viewStart) / spp, x1 = kTlx + (c.pos + c.len - st->viewStart) / spp;
      if (x1 < kTlx || x0 > kTlr) continue;
      x0 = std::max(x0, kTlx + 1);
      x1 = std::min(x1, kTlr - 1);
      if (x1 - x0 < 1) x1 = x0 + 1;
      bool selected = st->sel.count(c.id) > 0;
      double y0 = y + 4, y1 = y + kRowH - 4;
      double wy = (x1 - x0 > 30 && !c.name.empty()) ? y0 + 11 : y0; // waveform under the name
      if (selected && dragging) {                                   // ghost where the event would land
        int lands = st->dragBlocked ? st->dragRows : st->dragEff;
        int tr2 = rowOfPos(st, st->dragFromPos + lands + (posOfTrack(st, row.track) - st->dragFromPos));
        int gv = tr2 - st->scrollRow;
        if (gv >= 0 && gv < kRows) {
          double gy = kLT + gv * kRowH;
          ghosts.push_back({x0, gy + 4, x1, gy + kRowH - 4}); // drawn over all rows, below
        }
      }
      COLORREF cc = on ? tc : theme().off;

      // A light tint of the track color, the waveform in a deeper shade of it.
      COLORREF tint = mixColor(cc, kPanel, olaaf::darkTheme() ? 0.55 : 0.72);
      COLORREF wave = olaaf::darkTheme() ? mixColor(cc, RGB(255, 255, 255), 0.15) : mixColor(cc, RGB(0, 0, 0), 0.25);
      double cx0 = kTlx + (c.pos - st->viewStart) / spp; // unclipped left edge, for the waveform time
      if (c.excluded) {
        g.box(x0, y0, x1, y1, selected ? kInk : kLine, kPanel);
        g.line(x0, y1, x1, y0, kLine);
      } else if (c.mute) {
        if (selected) g.fill(x0 - 2, y0 - 2, x1 + 2, y1 + 2, kInk);
        g.box(x0, y0, x1, y1, cc, kPanel);
        paintWave(st, g, c, x0 + 1, std::max(wy, y0 + 1), x1 - 1, y1 - 1, cx0, spp, mixColor(cc, kPanel, 0.55));
      } else {
        if (selected) g.rfill(x0 - 2, y0 - 2, x1 + 2, y1 + 2, 6, kInk);
        if (selected) g.rfill(x0 - 1, y0 - 1, x1 + 1, y1 + 1, 5, kPanel);
        if (x1 - x0 > 8) {
          g.rfill(x0, y0, x1, y1, 4, cc); // the clip start shows as a colored left edge
          g.rfill(x0 + 2, y0, x1, y1, 4, tint);
          g.fill(x0 + 2, y0, std::min(x1, x0 + 6), y1, tint);
        } else g.fill(x0, y0, x1, y1, tint);
        paintWave(st, g, c, x0 + 2, wy, x1 - 1, y1, cx0, spp, wave);
        if (opt.fades) { // smooth fades, the faded part darker (crossfade lines are drawn once the track is done)
          double cx1 = cx0 + c.len / spp, fi = c.fadeIn.len / spp, fo = c.fadeOut.len / spp;
          COLORREF sh = mixColor(tint, olaaf::darkTheme() ? RGB(0, 0, 0) : kPanel, olaaf::darkTheme() ? 0.45 : 0.6);
          paintFade(g, cx0, cx0 + fi, y0, y1, c.fadeIn.shape, true, true, sh, kFadeLine);
          paintFade(g, cx1 - fo, cx1, y0, y1, c.fadeOut.shape, false, true, sh, kFadeLine);
        }
      }

      // A file not found: a red corner (no waveform can come from it).
      bool missingFile = false;
      for (auto &src : c.sources)
        if (src.media >= 0 && src.media < (int)s.media.size() && s.media[(size_t)src.media].foundPath.empty() &&
            s.media[(size_t)src.media].kind != MediaKind::Embedded)
          missingFile = true;
      if (missingFile && !c.excluded) {
        double k = std::min(12.0, std::max(2.0, x1 - x0)); // never wider than the event itself
        g.polyAA({{x1 - k, y0}, {x1, y0}, {x1, y0 + k}}, kRed);
      }
      if (x1 - x0 > 30 && !c.name.empty()) {
        // On a stereo track combined from two mono tracks: which side this event plays on.
        std::string label = c.name;
        if (tr.channels == 2 && !tr.mergedFrom.empty() && c.sources.size() == 1 && (c.side == 1 || c.side == 2))
          label = std::string(c.side == 1 ? "L  " : "R  ") + label;
        if (c.mute) label = "M  " + label;
        g.text(st->fClip, (c.excluded || c.mute || !on) ? kMute : kInk, label, x0 + 4, y0, x1 - (missingFile ? 13 : 3),
               y0 + 12, DT_LEFT);
      }
      ClipHit h;
      h.r = devRect(st, x0, y0, x1, y1);
      h.id = c.id;
      st->clipHits.push_back(h);
    }

    // Crossfades: where two events overlap, both curves show as an X on top.
    if (opt.fades)
      for (size_t i = 0; i < tr.clips.size(); i++) {
        const Clip &p = tr.clips[i];
        if (p.excluded || p.mute || p.pos + p.len < st->viewStart || p.pos > st->viewStart + st->viewLen) continue;
        for (size_t j = 0; j < tr.clips.size(); j++) {
          const Clip &q = tr.clips[j];
          if (j == i || q.excluded || q.mute || q.pos <= p.pos || q.pos >= p.pos + p.len) continue;
          double y0 = y + 4, y1 = y + kRowH - 4;
          double pe = kTlx + (p.pos + p.len - st->viewStart) / spp, qs = kTlx + (q.pos - st->viewStart) / spp;
          double fo = std::max(p.fadeOut.len / spp, pe - qs), fi = std::max(q.fadeIn.len / spp, pe - qs);

          // The earlier event shows under its fade-out curve again, so only the part both fades take away stays dark.
          COLORREF pc = on ? tc : theme().off;
          COLORREF ptint = mixColor(pc, kPanel, olaaf::darkTheme() ? 0.55 : 0.72);
          bool inside = pe - fo >= qs - 1; // the fade-out lies within the overlap
          paintFade(g, pe - fo, pe, y0, y1, p.fadeOut.shape, false, inside, ptint, kFadeLine, true);
          paintFade(g, qs, qs + fi, y0, y1, q.fadeIn.shape, true, false, 0, kFadeLine);
          double qe = std::min((double)kTlr, kTlx + (q.pos + q.len - st->viewStart) / spp),
                 qx = std::max((double)kTlx, qs);
          if (qe - qx > 30 && !q.name.empty()) g.text(st->fClip, kInk, q.name, qx + 4, y0, qe - 3, y0 + 12, DT_LEFT);
        }
      }
    if (on) { // A / the Automation box: every track; V / P: only the tracks they were pressed on
      auto ls = st->laneShow.find(laneKey(st, tr.uid));
      int mine = ls == st->laneShow.end() ? 0 : ls->second;
      if (opt.showAutomation || mine)
        paintAutomation(st, g, tr, y, spp, opt.showAutomation ? 3 | mine : mine, mine & 2);
    }
  }
  for (auto &gh : ghosts) { // red: that spot is taken
    if (st->dragBlocked) {  // a hole with a red frame and a cross: not here
      g.rfill(gh[0] - 2, gh[1] - 2, gh[2] + 2, gh[3] + 2, 6, kRed);
      g.rfill(gh[0], gh[1], gh[2], gh[3], 4, kPanel);
      g.line(gh[0] + 3, gh[1] + 3, gh[2] - 3, gh[3] - 3, kRed);
      g.line(gh[0] + 3, gh[3] - 3, gh[2] - 3, gh[1] + 3, kRed);
    } else g.rbox(gh[0], gh[1], gh[2], gh[3], 4, kBlue, kBlueSoft);
  }

  // The timeline playhead
  {
    double phT = st->playhead < 0 ? s.firstClip() : st->playhead;
    double px = kTlx + (phT - st->viewStart) / spp;
    if (px >= kTlx && px <= kTlr && !st->playClip) {
      COLORREF pc = st->playTL ? kBlue : kMute;
      g.fill(px - (st->playTL ? 1 : 0.5), kLT, px + (st->playTL ? 1 : 0.5), kLB, pc);
      g.poly({{px - 5, kLT - 8}, {px + 5, kLT - 8}, {px, kLT - 1}}, pc);
    }
  }

  // Listening: a line moving through the event.
  if (st->playClip && st->playPos >= 0)
    if (Clip *pc = st->imp->findClip(st->playClip)) {
      double px = kTlx + (pc->pos + st->playPos - st->viewStart) / spp;
      if (px >= kTlx && px <= kTlr) {
        g.fill(px - 1, kLT, px + 1, kLB, kBlue);
        g.poly({{px - 5, kLT - 7}, {px + 5, kLT - 7}, {px, kLT}}, kBlue);
      }
    }

  // Moving tracks: a line where they will land, and what is being carried.
  if (st->drag == 4 && st->dragMoved && st->dropRow >= 0) {
    int slot = std::min(st->dropRow, nrows - 1);
    double ly = kLT + (slot - st->scrollRow) * kRowH;
    if (ly >= kLT - 1 && ly <= kLB + 1) {
      std::string key = dropKey(st, st->dropRow);
      const Folder *kf = opt.folders && !key.empty() ? s.folder(key) : nullptr;
      double ix = kL + (kf ? (kf->parent.empty() ? 16 : 32) : 0);
      g.fill(ix + 1, ly - 1, kTlr, ly + 2, kBlue);
      g.fill(ix + 1, ly - 4, ix + 4, ly + 5, kBlue);
    }
    std::string what = st->selTracks.size() == 1 ? s.tracks[(size_t)*st->selTracks.begin()].name
                                                 : strprintf("%zu tracks", st->selTracks.size());
    double my = (st->dragMouseY - st->oy) / st->scale;
    double w = std::min(200.0, g.width(st->fSmall, what) + 16);
    g.fill(kL + 60, my + 8, kL + 60 + w, my + 28, kBlue);
    g.text(st->fSmall, kWhiteFixed, what, kL + 68, my + 8, kL + 60 + w - 4, my + 28, DT_LEFT);
  }

  // Vertical scrollbar
  double vl = kTlr, vr2 = kR - 1, vt = kLT, vb = kLB;
  g.fill(vl, vt, vr2, vb, theme().track);
  g.fill(vl, vt, vl + 1, vb, kSoft);
  double th = nrows > kRows ? std::max(24.0, (vb - vt) * kRows / nrows) : (vb - vt);
  double tp = nrows > kRows ? vt + (vb - vt - th) * st->scrollRow / (nrows - kRows) : vt;
  g.fill(vl + 3, tp + 2, vr2 - 2, tp + th - 2, nrows > kRows ? theme().thumb : kSoft);
  st->vTrack = devRect(st, vl, vt, vr2, vb);
  st->vThumb = devRect(st, vl, tp, vr2, tp + th);
  addHit(st, vl, vt, vr2, vb, H_NONE, 0, "Drag to scroll through the tracks. The mouse wheel works too.");

  // Horizontal scrollbar
  double hl = kTlx, hr = kTlr, ht = kLB + 1, hb = kLB + 1 + kSb;
  g.fill(kL + 1, kLB, kR - 1, kLB + 1, kLine);
  g.fill(hl, ht, hr, hb, theme().track);
  double total = st->rangeB - st->rangeA;
  double frac = std::min(1.0, st->viewLen / std::max(1e-9, total));
  double tw = std::max(24.0, (hr - hl) * frac);
  double pos = total > st->viewLen ? (st->viewStart - st->rangeA) / (total - st->viewLen) : 0;
  pos = std::max(0.0, std::min(1.0, pos));
  double tx = hl + (hr - hl - tw) * pos;
  g.fill(tx + 2, ht + 3, tx + tw - 2, hb - 2, frac < 1.0 ? theme().thumb : kSoft);
  st->hTrack = devRect(st, hl, ht, hr, hb);
  st->hThumb = devRect(st, tx, ht, tx + tw, hb);
  addHit(st, hl, ht, hr, hb, H_NONE, 0, "Drag to move through time, or use + and \xe2\x88\x92 to zoom.");
  if (st->marquee) { // the selection frame
    double l = (std::min(st->mqX0, st->mqX1) - g.ox) / g.s, r = (std::max(st->mqX0, st->mqX1) - g.ox) / g.s;
    double t = (std::min(st->mqY0, st->mqY1) - g.oy) / g.s, mb = (std::max(st->mqY0, st->mqY1) - g.oy) / g.s;
    g.fill(l, t, r, t + 1, kBlue);
    g.fill(l, mb - 1, r, mb, kBlue);
    g.fill(l, t, l + 1, mb, kBlue);
    g.fill(r - 1, t, r, mb, kBlue);
  }
  olRoundCorners(g.dc, g.X(kL), g.Y(kAT), g.X(kR), g.Y(kAB), 12 * g.s, kFace, kLine);
}

} // namespace olaaf
