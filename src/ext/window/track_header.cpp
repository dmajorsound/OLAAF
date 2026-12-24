// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The rows of the arrange window without their events: folders, track headers and the line for a new track. The
// switches of a track sit at the right end of its header and leave less room for the name the more there are.

#include "track_header.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "colors.h"
#include "layout.h"
#include "rows.h"
#include "session_info.h"
#include "view.h"
#include "widgets.h"

namespace olaaf {

static const double kHeaderR = kL + kHdr; // right end of the headers

// Returns the color a folder is drawn in: its own, or gray.
static COLORREF folderColor(const Folder *f) { return f && f->color ? rgbToRef(f->color) : kMute; }

// Returns whether a track lies in a folder or in one of its sub-folders.
static bool isInside(const Session &s, const Track &t, const Folder &f) {
  if (t.group == f.key) return true;
  const Folder *own = s.folder(t.group);
  return own && own->parent == f.key;
}

// ---- Folders ----

// Draws the events of a closed folder as small bars, so its content stays readable.
static void paintClosedFolder(State *st, const Gfx &g, const Folder &f, double y) {
  const Session &s = st->imp->session();
  const COLORREF color = mixColor(folderColor(&f), kPanel, 0.35);
  const double cy = y + kRowH / 2.0;
  for (const Track &t : s.tracks) {
    if (!t.import || !isInside(s, t, f)) continue;
    for (const Clip &c : t.clips) {
      if (c.excluded) continue;
      double x0 = std::max(kTlx, xAtTime(st, c.pos)), x1 = std::min(kTlr, xAtTime(st, c.pos + c.len));
      if (x1 > x0) g.fill(x0, cy - 4, std::max(x0 + 1, x1), cy + 4, color);
    }
  }
}

// Draws "folder · 12 tracks" between x and right, shorter when there is less room.
static void paintTrackTotal(State *st, const Gfx &g, int tracks, double x, double right, double y) {
  const char *plural = tracks == 1 ? "" : "s";
  std::string what = strprintf("folder \xc2\xb7 %d track%s", tracks, plural);
  if (g.width(st->fSmall, what) > right - x) what = strprintf("%d track%s", tracks, plural);
  if (g.width(st->fSmall, what) > right - x) what = std::to_string(tracks);
  g.text(st->fSmall, kMute, what, x, y, right, y + kRowH, DT_LEFT);
}

void paintFolderRow(State *st, const Gfx &g, int folder, double y) {
  const Session &s = st->imp->session();
  const Folder &f = s.folders[(size_t)folder];

  // A sub-folder sits indented under its folder.
  const bool sub = !f.parent.empty(), closed = st->closedFolders.count(f.key) > 0;
  const double left = kL + (sub ? 16 : 0), cy = y + kRowH / 2.0;
  g.fill(kL + 1, y, kR - 1, y + kRowH, theme().track);
  g.fill(kL + 1, y + kRowH - 1, kR - 1, y + kRowH, kLine);
  if (st->dragging(Drag::Tracks) && dropKey(st, st->dropRow) == f.key && st->dropRow < (int)st->rows.size())
    g.fill(kL + 1, y, kHeaderR, y + kRowH - 1, kBlueSoft);                        // the folder they go into
  if (sub) g.fill(kL + 1, y, kL + 4, y + kRowH, folderColor(s.folder(f.parent))); // the folder around it runs down here
  g.fill(left + 1, y, left + 7, y + kRowH - 1, folderColor(&f));
  addHit(st, left + 1, y, left + 14, y + kRowH, H_FROW_COLOR, folder, "Set the folder color.");

  // The arrow points right when the folder is closed, down when it is open.
  const double ax = left + 19;
  if (closed) g.polyAA({{ax - 2.5, cy - 4.5}, {ax + 3.5, cy}, {ax - 2.5, cy + 4.5}}, kInk);
  else g.polyAA({{ax - 4.5, cy - 2.5}, {ax + 4.5, cy - 2.5}, {ax, cy + 3.5}}, kMute);
  addHit(st, left + 10, y + 4, left + 28, y + kRowH - 4, H_FOLD_TOGGLE, folder,
         closed ? "Open the folder (Alt / Option-click: all folders)."
                : "Close the folder (Alt / Option-click: all folders). Its tracks still import.");
  if (closed) paintClosedFolder(st, g, f, y);

  // The name and the number of tracks, those in sub-folders too.
  const bool renaming = st->editKind == EditKind::FolderName && st->editKey == f.key;
  const double nameW = std::min(sub ? 104.0 : 120.0, g.width(st->fBold, f.name) + 12);
  if (!renaming) g.text(st->fBold, kInk, f.name, left + 28, y, left + 28 + nameW, y + kRowH, DT_LEFT);
  int tracks = 0;
  for (const Track &t : s.tracks) tracks += isInside(s, t, f);
  paintTrackTotal(st, g, tracks, left + 34 + nameW, kHeaderR - 30, y);

  // A click on the name renames the folder, like the pencil.
  if (!renaming)
    addHit(st, left + 28, y + 4, kHeaderR - 30, y + kRowH - 4, H_FROW_RENAME, folder, "Click to rename this folder.");
  g.icon("\xe2\x9c\x8e", kHeaderR - 17, cy - 1, kMute, kSoft);
  addHit(st, kHeaderR - 28, y + 4, kHeaderR - 4, y + kRowH - 4, H_FROW_RENAME, folder, "Rename this folder.");
}

// ---- The line for a new track ----

void paintDropRow(State *st, const Gfx &g, int row, double y) {
  const bool events = st->dragging(Drag::Events) && st->dragRows != 0 &&
                      posAtRow(st, row) <= posAtRow(st, st->scrollRow + kRows) &&
                      st->dragFromPos + st->dragRows >= (int)st->order.size();
  const bool tracks = st->dragging(Drag::Tracks) && st->dropRow > row;
  if (tracks) g.fill(kL + 1, y, kHeaderR, y + kRowH - 1, kBlueSoft);
  g.text(st->fBody, events || tracks ? kBlue : kMute, tracks ? "Outside any folder" : "+ Drop here for a new track",
         kL + 30, y, kHeaderR - 6, y + kRowH, DT_LEFT);
}

// ---- Track headers ----

namespace {

// One track header while it is drawn.
struct Header {
  const Track &track;
  int index;     // of the track in the session
  double y;      // top of the row
  double left;   // where the header starts; tracks in a folder are indented
  double right;  // where the room for the name ends; each switch drawn takes some of it
  bool selected; // the track is selected
  bool active;   // selected or under the mouse: the track's tools show
  bool grabbed;  // being dragged to another place
};

} // namespace

// Draws the colors at the left: the folders around the track, running down, and the track's own.
static void paintColors(State *st, const Gfx &g, const Header &h, const Folder *folder, const Folder *outer) {
  const double y = h.y, bottom = y + kRowH - 1;
  if (!h.track.import) g.fill(kL + 1, y, kR - 1, bottom, theme().track);
  if (outer) g.fill(kL + 1, y, kL + 4, y + kRowH, folderColor(outer));
  if (folder) g.fill(h.left - 15, y, h.left - 12, y + kRowH, folderColor(folder));
  if (h.selected) g.fill(h.left + 7, y, kHeaderR, bottom, kBlueSoft);
  g.fill(h.left + 1, y, h.left + 7, bottom, h.track.import ? trackColorRef(st, h.track) : theme().off);
  addHit(st, h.left + 1, y, h.left + 14, y + kRowH, H_TRACK_COLOR, h.index,
         "Set the track color. Without one, a track takes the color of its folder.");
}

// Draws the checkbox that says whether the track is imported.
static void paintImportSwitch(State *st, const Gfx &g, const Header &h) {
  const double x = h.left + 20, y = h.y + (kRowH - 18) / 2 + 1;
  if (h.track.import) {
    g.rfill(x, y, x + 16, y + 16, 4, kBlue);
    g.check(x, y, kWhite);
  } else g.rbox(x, y, x + 16, y + 16, 4, theme().empty, kPanel);
  addHit(st, x - 4, h.y + 2, x + 22, h.y + kRowH - 2, H_TRACK_CHECK, h.index, "Import this track or leave it out.");
}

// Draws the solo button. Solo is for listening here only.
static void paintSolo(State *st, const Gfx &g, Header &h) {
  const bool solo = st->solo.count(h.track.uid) > 0;
  const double left = h.right - 22, top = h.y + 8, bottom = h.y + kRowH - 8;
  if (solo) g.rfill(left, top, h.right, bottom, 5, RGB(0xe8, 0xc5, 0x47));
  else if (h.active) g.rbox(left, top, h.right, bottom, 5, kLine, kPanel);
  if (solo || h.active)
    g.text(st->fSmall, solo ? RGB(0x22, 0x1c, 0x08) : kMute, "S", left, top, h.right, bottom, DT_CENTER);
  addHit(
      st, left, h.y + 6, h.right, h.y + kRowH - 6, H_TRACK_SOLO, h.index,
      solo
          ? "Solo is on: only this track plays. Click to turn it off (Shift + S)."
          : "Solo: only this track plays (Shift + S for the selected event's track). One track at a time; listening only, "
            "the import is not changed.");
  h.right = left - 4;
}

// Draws the two small menus: which REAPER track the events go on, and which folder the track is in.
static void paintMenus(State *st, const Gfx &g, Header &h) {
  const double cy = h.y + kRowH / 2.0;
  auto menu = [&](const char *icon, bool shown, COLORREF color, int id, const char *tip) {
    if (shown) g.icon(icon, h.right - 9, cy, color, kPanel);
    addHit(st, h.right - 18, h.y + 4, h.right, h.y + kRowH - 4, id, h.index, tip);
    h.right -= 18;
  };
  const bool matched = !h.track.target.empty();
  if (st->host && st->host->projectTracks)
    menu("\xe2\x87\xa5", h.active || matched, matched ? kBlue : kMute, H_TRACK_DEST,
         "Put this track on a track that is already in your REAPER project (or on a new one).");
  if (st->opt->folders) menu("\xe2\x96\xbe", h.active, kMute, H_TRACK_FOLDERMENU, "Choose the folder for this track.");
}

// Draws the L+R button, which combines an .L / .R pair into one stereo track or splits it again. A stereo or
// multichannel file gets a badge in the same place, for information only.
static void paintStereoBadge(State *st, const Gfx &g, Header &h) {
  const Track &t = h.track;
  const bool swapped = std::any_of(t.clips.begin(), t.clips.end(), [](const Clip &c) { return c.swapLR; });
  const bool combined = t.isCombined();
  const int partner = combined ? -1 : st->imp->stereoPartner(h.index);
  const double left = h.right - 30, right = h.right - 2, top = h.y + 11, bottom = h.y + 25;

  std::string label, tip;
  int id = H_TRACK_STEREO;
  COLORREF color = kMute;
  if (combined) {
    label = swapped ? "R+L" : "L+R";
    color = swapped ? kWarn : kBlue;
    tip = "One stereo track from " + t.mergedFrom + ". Click to split it into the two mono tracks again." +
          (swapped ? " Left and right are exchanged." : "") + " Right-click the name to swap left and right.";
    g.rbox(left, top, right, bottom, 4, swapped ? kWarn : theme().blueLine,
           swapped ? mixColor(kWarn, kPanel, 0.8) : kBlueSoft);
  } else if (partner >= 0) {
    label = swapped ? "R+L" : "L+R";
    tip = "Click to combine " + t.name + " and " + st->imp->session().tracks[(size_t)partner].name +
          " into one stereo track.";
    g.rbox(left, top, right, bottom, 4, kLine, kPanel);
  } else if (t.channels >= 2) {
    id = H_NONE;
    label = t.channels > 2 ? "MC" : swapped ? "R/L" : "ST";
    color = swapped ? kWarn : kMute;
    tip = t.channels > 2 ? strprintf("%d channels.", t.channels)
                         : std::string(swapped ? "Stereo, left and right exchanged." : "Stereo.") +
                               " Right-click the name to swap left and right for the whole track.";
  } else return;
  g.text(st->fClip, color, label, left, top, right, bottom, DT_CENTER);
  addHit(st, left, h.y + 9, right, h.y + 27, id, id == H_NONE ? 0 : h.index, std::move(tip));
  h.right -= 34;
}

// Returns the small second line under a track's name: where its events go, the name it has in the AAF when it was
// renamed, or the pair it was combined from.
static std::string subtitle(State *st, const Header &h) {
  const Track &t = h.track;
  if (!t.target.empty())
    return "\xe2\x86\x92 " + t.targetName + (st->opt->overwriteEnvelopes ? "  (envelopes overwritten)" : "");
  if (!t.aafName.empty() && t.name != t.aafName)
    return t.aafName + (t.mergedFrom.empty() ? std::string() : "  (" + t.mergedFrom + ")");
  if (!t.mergedFrom.empty()) return t.mergedFrom;
  return st->imp->trackIsEmpty(h.index) ? "empty" : "";
}

// Draws the name in the room left between the switches: a long one takes two lines, or one above the subtitle. The
// footer shows the full name when it was cut.
static void paintName(State *st, const Gfx &g, const Header &h) {
  const Track &t = h.track;
  const double x = h.left + 48, y = h.y;
  COLORREF color = t.import && !h.grabbed ? kInk : kMute;
  if (st->editKind == EditKind::TrackName && st->editTrack == h.index)
    color = h.selected ? kBlueSoft : kPanel; // the editor sits on top

  const std::string sub = subtitle(st, h);
  bool cut = false, subCut = false;
  std::vector<std::string> lines = fitLines(g, st->fName, t.name, h.right - x, sub.empty() ? 2 : 1, &cut);
  if (lines.empty()) lines.push_back(std::string());
  if (!sub.empty()) {
    g.text(st->fName, color, lines[0], x, y + 3, h.right, y + 19, DT_LEFT);
    std::vector<std::string> subLine = fitLines(g, st->fTiny, sub, h.right - x, 1, &subCut);
    g.text(st->fTiny, t.target.empty() ? kMute : kBlue, subLine.empty() ? "" : subLine[0], x, y + 19, h.right,
           y + kRowH - 3, DT_LEFT);
  } else if (lines.size() > 1) {
    g.text(st->fName, color, lines[0], x, y + 3, h.right, y + 18, DT_LEFT);
    g.text(st->fName, color, lines[1], x, y + 17, h.right, y + kRowH - 2, DT_LEFT);
  } else {
    g.text(st->fName, color, lines[0], x, y, h.right, y + kRowH, DT_LEFT);
    if (!t.import) // struck through
      g.fill(x, y + kRowH / 2, std::min(h.right, x + g.width(st->fName, lines[0])), y + kRowH / 2 + 1, kMute);
  }

  std::string tip;
  if (cut || subCut) tip = t.name + (sub.empty() ? "" : "  \xc2\xb7  " + sub) + "   \xe2\x80\x94  ";
  tip += "Click selects, Shift or Cmd / Ctrl-click adds, double-click renames. Drag over names to select several, "
         "drag selected names to move them.";
  if (h.grabbed) g.fill(kHeaderR - 3, y, kHeaderR, y + kRowH - 1, kBlue); // picked up
  addHit(st, h.left + 44, y + 2, h.right, y + kRowH - 2, H_TRACK_NAME, h.index, std::move(tip));
}

void paintTrackHeader(State *st, const Gfx &g, int row, double y) {
  const Session &s = st->imp->session();
  const int index = st->rows[(size_t)row].track;
  const Track &t = s.tracks[(size_t)index];

  const Folder *folder = st->opt->folders && !t.group.empty() ? s.folder(t.group) : nullptr;
  const Folder *outer = folder && !folder->parent.empty() ? s.folder(folder->parent) : nullptr;
  const bool selected = st->selTracks.count(index) > 0;
  Header h{t,
           index,
           y,
           kL + (outer    ? 32
                 : folder ? 16
                          : 0),
           kHeaderR - (t.created ? 34 : 8),
           selected,
           selected || st->hoverRow == row,
           selected && st->dragging(Drag::Tracks)};

  paintColors(st, g, h, folder, outer);
  paintImportSwitch(st, g, h);
  paintSolo(st, g, h);
  paintMenus(st, g, h);
  paintStereoBadge(st, g, h);
  paintName(st, g, h);
  if (t.created) // a track added here can be deleted again; AAF tracks cannot
    button(st, g, kHeaderR - 28, y + 8, kHeaderR - 8, y + kRowH - 8, "\xc3\x97", H_TRACK_DELETE, index,
           "Delete this new track. Its events go back to the AAF tracks they came from.");
}

} // namespace olaaf
