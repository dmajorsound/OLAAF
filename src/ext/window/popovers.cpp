// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The popovers of a track: its folder, the REAPER track it goes on and its color.

#include "popovers.h"

#include <algorithm>
#include <cstdint>
#include <string>

#include "../dialog.h"
#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// The folder popover's row height and width.
const double kFpRowH = 26, kFpW = 250;

// Returns where the folder popover goes: below its button, or above it when there is no room, never over the top bar.
static void folderPopoverRect(State *st, double *px, double *py, double *ph) {
  int n = (int)st->imp->session().folders.size();
  *ph = 30 + (n + 1) * kFpRowH + 42;
  *px = st->fpX;
  *py = st->fpY;
  if (*py + *ph > H - 20) *py = st->fpY0 - *ph;
  *py = std::max(*py, 60.0);
}

// Returns the device rectangle of folder i's name in the folder popover, for renaming it in place.
RECT folderNameRect(State *st, int i) {
  double px, py, ph;
  folderPopoverRect(st, &px, &py, &ph);
  double y = py + 30 + i * kFpRowH;
  return devRect(st, px + 28, y + 3, px + kFpW - 64, y + kFpRowH - 3);
}

// Draws the folder popover for a track: every folder to put it in, none, and a new folder.
void paintFolderPopover(State *st, const Gfx &g) {
  Session &s = st->imp->session();
  if (st->folderTrack < 0 || st->folderTrack >= (int)s.tracks.size()) return;
  Track &tr = s.tracks[(size_t)st->folderTrack];
  const double rowH = kFpRowH, pw = kFpW;
  int n = (int)s.folders.size();
  double px, py, ph;
  folderPopoverRect(st, &px, &py, &ph);
  g.rbox(px, py, px + pw, py + ph, 10, kLine, kPop);
  addHit(st, px, py, px + pw, py + ph, H_FOLD_POP, 0);
  g.text(st->fSec, kMute, "Folder \xc2\xb7 " + tr.name, px + 10, py + 4, px + pw - 10, py + 26, DT_LEFT);
  double y = py + 30;
  for (int i = 0; i < n; i++, y += rowH) {
    const Folder &f = s.folders[(size_t)i];
    bool cur = tr.group == f.key;
    const double ix = f.parent.empty() ? 0 : 14; // a sub-folder: indented under its folder
    if (cur) g.fill(px + 1, y, px + pw - 1, y + rowH, kBlueSoft);
    g.box(px + 9 + ix, y + 5, px + 25 + ix, y + 21, theme().empty, f.color ? rgbToRef(f.color) : kPanel);
    addHit(st, px + 7 + ix, y + 3, px + 27 + ix, y + 23, H_FOLD_COLOR, i, "Set the folder color.");
    bool renaming = st->editKind == EditKind::FolderName && st->editKey == f.key;
    if (!renaming) g.text(cur ? st->fBold : st->fBody, kInk, f.name, px + 30 + ix, y, px + pw - 64, y + rowH, DT_LEFT);
    int nTr = 0;
    for (auto &t : s.tracks) nTr += t.group == f.key;
    g.text(st->fClip, kMute, std::to_string(nTr), px + pw - 84, y, px + pw - 62, y + rowH, DT_RIGHT);
    addHit(st, px + 28, y, px + pw - 60, y + rowH, H_FOLD_ASSIGN, i, "Put the track into this folder.");
    button(st, g, px + pw - 56, y + 3, px + pw - 34, y + rowH - 3, "\xe2\x9c\x8e", H_FOLD_RENAME, i,
           "Rename this folder.");
    button(st, g, px + pw - 30, y + 3, px + pw - 8, y + rowH - 3, "\xc3\x97", H_FOLD_DELETE, i,
           f.parent.empty() ? "Don't create this folder. Its tracks are imported outside any folder."
                            : "Don't create this sub-folder. Its tracks go into the folder around it.");
  }
  bool none = tr.group.empty() || !s.folder(tr.group);
  if (none) g.fill(px + 1, y, px + pw - 1, y + rowH, kBlueSoft);
  g.text(none ? st->fBold : st->fBody, kMute, "No folder", px + 30, y, px + pw - 10, y + rowH, DT_LEFT);
  addHit(st, px + 1, y, px + pw - 1, y + rowH, H_FOLD_NONE, 0, "Import this track outside any folder.");
  y += rowH + 8;
  button(st, g, px + 10, y, px + 130, y + 26, "+ New folder", H_FOLD_NEW, 0,
         "Add a folder and put this track into it.");
}

const int kDpRows = 9;

// The "put on" popover's row height and width.
const double kDpRowH = 24, kDpW = 260;

// Draws the "put on" popover for a track: a new track, or one of the open REAPER project's tracks, and whether its
// automation is overwritten.
void paintDestPopover(State *st, const Gfx &g) {
  Session &s = st->imp->session();
  if (st->destTrack < 0 || st->destTrack >= (int)s.tracks.size()) return;
  Track &tr = s.tracks[(size_t)st->destTrack];
  int n = (int)st->projTracks.size();
  int shown = std::min(n, kDpRows);
  double ph = 30 + 3 * kDpRowH + 9 + std::max(1, shown) * kDpRowH + 8;
  double px = std::min(st->dpX, (double)W - 16 - kDpW), py = st->dpY;
  if (py + ph > H - 20) py = st->dpY0 - ph;
  py = std::max(py, 60.0);
  g.rbox(px, py, px + kDpW, py + ph, 10, kLine, kPop);
  addHit(st, px, py, px + kDpW, py + ph, H_DEST_POP, 0);
  g.text(st->fSec, kMute, "Put on \xc2\xb7 " + tr.name, px + 10, py + 4, px + kDpW - 10, py + 26, DT_LEFT);
  double y = py + 30;
  bool isNew = tr.target.empty();
  if (isNew) g.fill(px + 1, y, px + kDpW - 1, y + kDpRowH, kBlueSoft);
  g.text(isNew ? st->fBold : st->fBody, kInk, "A new track", px + 12, y, px + kDpW - 10, y + kDpRowH, DT_LEFT);
  addHit(st, px + 1, y, px + kDpW - 1, y + kDpRowH, H_DEST_NEW, 0, "Import this track as a new REAPER track.");
  y += kDpRowH;
  g.text(st->fBody, kBlue, "Match all tracks by name", px + 12, y, px + kDpW - 10, y + kDpRowH, DT_LEFT);
  addHit(st, px + 1, y, px + kDpW - 1, y + kDpRowH, H_DEST_MATCHALL, 0,
         "Every AAF track goes onto the REAPER track with the same name; the others stay new tracks.");
  y += kDpRowH;
  checkbox(
      st, g, px + 12, y + 4, st->opt->overwriteEnvelopes, H_DEST_OVERWRITE, 0,
      "On: the AAF's volume and pan automation replaces the envelopes of the existing tracks where the AAF has events. "
      "Off: their envelopes stay untouched.");
  g.text(st->fBody, kInk, "Overwrite track envelopes", px + 36, y, px + kDpW - 10, y + kDpRowH, DT_LEFT);
  y += kDpRowH + 4;
  g.fill(px + 8, y, px + kDpW - 8, y + 1, kLine);
  y += 5;
  if (n == 0) {
    g.text(st->fSmall, kMute, "Your project has no tracks yet.", px + 12, y, px + kDpW - 10, y + kDpRowH, DT_LEFT);
    return;
  }
  st->destScroll = std::max(0, std::min(st->destScroll, n - shown));
  for (int i = 0; i < shown; i++, y += kDpRowH) {
    int k = st->destScroll + i;
    bool cur = tr.target == st->projTracks[(size_t)k].first;
    if (cur) g.fill(px + 1, y, px + kDpW - 1, y + kDpRowH, kBlueSoft);
    g.text(cur ? st->fBold : st->fBody, kInk, st->projTracks[(size_t)k].second, px + 12, y, px + kDpW - 22, y + kDpRowH,
           DT_LEFT);
    addHit(st, px + 1, y, px + kDpW - 1, y + kDpRowH, H_DEST_PICK, k, "Put the events on this REAPER track.");
  }
  if (n > shown) // a thin bar: where in the list we are (mouse wheel scrolls)
    g.fill(px + kDpW - 6, py + 30 + 3 * kDpRowH + 9 + (double)st->destScroll / n * shown * kDpRowH, px + kDpW - 3,
           py + 30 + 3 * kDpRowH + 9 + (double)(st->destScroll + shown) / n * shown * kDpRowH, theme().thumb);
}

// Draws the color popover for a track or a folder: the ten colors, a custom color and none.
void paintPalette(State *st, const Gfx &g) {
  Session &s = st->imp->session();
  uint32_t cur = 0;
  std::string title, noneLabel = "None";
  const char *noneTip = "REAPER's default color.";
  if (!st->palFolder.empty()) {
    Folder *f = s.folder(st->palFolder);
    if (!f) return;
    cur = f->color;
    title = f->name;
  } else {
    if (st->palTrack < 0 || st->palTrack >= (int)s.tracks.size()) return;
    Track &t = s.tracks[(size_t)st->palTrack];
    cur = t.color;
    title = t.name;
    if (st->opt->folders && !t.group.empty() && s.folder(t.group)) {
      noneLabel = "Folder";
      noneTip = "No color of its own: the track takes the color of its folder.";
    }
  }
  const double pw = 176, ph = 126;
  double px = std::min(st->palX, (double)W - 16 - pw);
  double py = st->palY + 4;
  if (py + ph > H - 20) py = st->palY0 - 4 - ph;
  g.rbox(px, py, px + pw, py + ph, 10, kLine, kPop);
  addHit(st, px, py, px + pw, py + ph, H_PAL_BG, 0);
  g.text(st->fSec, kMute, "Color \xc2\xb7 " + title, px + 10, py + 4, px + 170, py + 24, DT_LEFT);
  for (int i = 0; i < 10; i++) {
    double sx = px + 10 + (i % 5) * 32, sy = py + 28 + (i / 5) * 30;
    g.box(sx, sy, sx + 24, sy + 24, cur == kPalette[i] ? kInk : RGB(0x99, 0x99, 0x99), rgbToRef(kPalette[i]));
    addHit(st, sx, sy, sx + 24, sy + 24, H_PAL, i, "Pick this color.");
  }
  button(st, g, px + 10, py + 92, px + 86, py + 116, "Custom\xe2\x80\xa6", H_PAL_CUSTOM, 0, "Any color.");
  button(st, g, px + 92, py + 92, px + 166, py + 116, noneLabel, H_PAL_NONE, 0, noneTip);
}

} // namespace olaaf
