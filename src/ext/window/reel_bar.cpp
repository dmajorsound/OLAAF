// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The tabs in the bar on top: one per AAF when several are open, with + to add more.

#include "reel_bar.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "../../core/reels.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "colors.h"
#include "layout.h"
#include "session_info.h"
#include "widgets.h"

namespace olaaf {

const char *const kAddReelTip =
    "Add AAFs (reels) to this import, each at its own timecode. Tracks with the same name share one "
    "REAPER track. 1, 2, 3\xe2\x80\xa6 or Shift + \xe2\x86\x90 / \xe2\x86\x92 switch between them.";

static const double kPlusW = 26;  // the + behind the tabs
static const double kGap = 4;     // between two tabs
static const double kCloseW = 16; // the x on the shown tab
static const double kStepW = 22;  // the < and > at the edges

namespace {

// One tab.
struct Tab {
  int reel;          // index of its AAF
  std::string name;  // the AAF's name in full
  std::string label; // what the tab shows, shorter when room is short
  int overlaps;      // the AAF it lands on top of in REAPER, or -1
};

// All tabs and how they are laid out.
struct TabRow {
  std::vector<Tab> tabs;
  int current = 0;         // the tab of the shown AAF
  int first = 0, last = 0; // the tabs drawn
  HFONT font = nullptr;

  int count() const { return (int)tabs.size(); }
  const Tab &at(int k) const { return tabs[(size_t)k]; }

  // Returns the width of tab k with the gap behind it.
  double width(const Gfx &g, int k) const {
    return g.width(font, at(k).label) + 20 + (k == current ? kCloseW : 0) + kGap;
  }

  // Returns the width of all tabs and the +.
  double width(const Gfx &g) const {
    double w = kPlusW;
    for (int k = 0; k < count(); k++) w += width(g, k);
    return w;
  }

  // Puts the same kind of label on every tab.
  void setLabels(const std::vector<std::string> &labels) {
    for (size_t k = 0; k < tabs.size(); k++) tabs[k].label = labels[k];
  }
};

} // namespace

// Collects the tabs of the open AAFs. The names stay as they are, so different projects stay apart.
static TabRow collectTabs(State *st) {
  TabRow row;
  for (int reel : shownReels(st)) {
    Importer *imp;
    ImportOptions *opt;
    const int k = row.count();
    if (reel == st->reel) row.current = k;
    std::string name = reelAt(st, reel, &imp, &opt) ? reelLabel(imp->session(), k) : strprintf("AAF %d", k + 1);
    row.tabs.push_back({reel, name, name, reelOverlaps(st, reel)});
  }
  row.last = row.count() - 1;
  return row;
}

// Gives all tabs the same narrow width with their names shortened, narrower until they fit, or at last numbers (the full
// names are in each tab's hint).
static void squeezeLabels(const Gfx &g, TabRow &row, double room) {
  std::vector<std::string> names;
  for (const Tab &t : row.tabs) names.push_back(t.label);
  const double widest = std::max(24.0, (room - kPlusW - kCloseW) / row.count() - kGap - 20);
  for (double each = widest; each >= 24; each -= 4) {
    for (size_t k = 0; k < names.size(); k++) {
      bool cut = false;
      std::vector<std::string> line = fitLines(g, row.font, names[k], each, 1, &cut);
      row.tabs[k].label = line.empty() ? names[k] : line[0];
    }
    if (row.width(g) <= room) return;
  }
  for (size_t k = 0; k < names.size(); k++) row.tabs[k].label = std::to_string(k + 1);
}

// Picks the labels and the type size: "Reel 1", "Reel 2" when the names say so, else the whole names; if they don't fit,
// the part that tells them apart ("Show_Reel1" -> "Reel1"); still too long: each name shortened.
static void fitLabels(State *st, const Gfx &g, TabRow &row, double room) {
  std::vector<std::string> names;
  for (const Tab &t : row.tabs) names.push_back(t.name);
  const std::vector<std::string> numbered = reelNumberLabels(names);
  for (const std::vector<std::string> &labels : {numbered.empty() ? names : numbered, reelShortLabels(names)}) {
    row.setLabels(labels);
    for (HFONT f : {st->fBold, st->fName, st->fTiny}) {
      row.font = f;
      if (row.width(g) <= room) return;
    }
  }
  squeezeLabels(g, row, room);
}

// Leaves out the tabs furthest from the shown one until the rest fits. Steps at the edges then lead to the hidden ones.
// Why (2026-12-01, 1.0.1, commit 9cff7c1): when even the numbered tabs do not fit, only the tabs around the shown
// AAF are drawn; a step turns orange when a hidden AAF overlaps.
static void pickVisibleTabs(const Gfx &g, TabRow &row, double room) {
  double w = kPlusW + 2 * (kStepW + kGap) + row.width(g, row.current);
  row.first = row.last = row.current;
  auto fits = [&](int k) {
    if (k < 0 || k >= row.count() || w + row.width(g, k) > room) return false;
    w += row.width(g, k);
    return true;
  };
  for (bool grew = true; grew;) {
    grew = false;
    if (fits(row.last + 1)) {
      row.last++;
      grew = true;
    }
    if (fits(row.first - 1)) {
      row.first--;
      grew = true;
    }
  }
}

// Draws the < or > at x, which steps to the previous or next AAF (like Shift + arrow). It turns orange when an AAF
// hidden on that side lands on top of another one.
static void paintStep(State *st, const Gfx &g, const TabRow &row, bool left, double x, double mid) {
  const int to = row.current + (left ? -1 : 1);
  const bool can = to >= 0 && to < row.count();
  bool warn = false;
  for (int k = left ? 0 : row.last + 1; k < (left ? row.first : row.count()); k++) warn |= row.at(k).overlaps >= 0;

  const COLORREF ink = !can ? kLine : warn ? kWarn : kInk;
  g.rbox(x, mid - 22, x + kStepW, mid, 8, warn ? kWarn : kLine, kFace);
  g.text(st->fBody, ink, left ? "\xe2\x80\xb9" : "\xe2\x80\xba", x, mid - 23, x + kStepW, mid - 1, DT_CENTER);
  if (!can) return;
  std::string tip = (left ? "Previous AAF: " : "Next AAF: ") + row.at(to).name + " (Shift + " +
                    (left ? "\xe2\x86\x90" : "\xe2\x86\x92") + "). " + strprintf("%d AAFs in all.", row.count());
  addHit(st, x, mid - 22, x + kStepW, mid, H_REEL, row.at(to).reel, std::move(tip));
}

// Returns the hint of tab k, with a warning when its AAF lands on top of another one.
static std::string tabTip(const TabRow &row, int k) {
  std::string tip = row.at(k).name;
  if (k != row.current) tip += strprintf(": click to show it (key %d).", k + 1);
  if (row.at(k).overlaps < 0) return tip;
  std::string other;
  for (const Tab &t : row.tabs)
    if (t.reel == row.at(k).overlaps) other = t.name;
  return tip + " It lands on top of " + other + " in REAPER: change where it starts (top right).";
}

// Draws tab k at x; the shown one has an x to close it.
static void paintTab(State *st, const Gfx &g, const TabRow &row, int k, double x, double mid) {
  const Tab &tab = row.at(k);
  const bool current = k == row.current, warn = tab.overlaps >= 0;
  const double right = x + row.width(g, k) - kGap, labelR = right - (current ? kCloseW : 0);
  if (current) g.rbox(x, mid - 22, right, mid, 8, warn ? kWarn : kBlue, kBlueSoft);
  else g.rbox(x, mid - 22, right, mid, 8, kLine, kFace);
  g.text(row.font, warn ? kWarn : current ? kInk : kMute, tab.label, x + 10, mid - 22, labelR - 6, mid, DT_LEFT);
  addHit(st, x, mid - 22, labelR, mid, H_REEL, tab.reel, tabTip(row, k));
  if (!current) return;
  g.text(st->fBody, kMute, "\xc3\x97", labelR - 6, mid - 22, right - 4, mid, DT_CENTER);
  addHit(st, labelR - 6, mid - 22, right, mid, H_REEL_REMOVE, tab.reel,
         "Close this tab: this AAF is not imported (the others are).");
}

// Draws how many REAPER tracks all AAFs make together, and the switch for same or own tracks.
// When the bar is full (a moved timecode adds its Reset button), the count goes first (the Import button says it too),
// then the switch gets its short name; it never runs into what is right of it.
static void paintShareSwitch(State *st, const Gfx &g, double x, double right, double mid) {
  const bool share = st->opt->reelsShareTracks;
  std::string countTip;
  const std::string count = strprintf("%d tracks in all", totalTracks(st, &countTip));
  const double countW = g.width(st->fSmall, count);
  const char *label = share ? "same tracks" : "own tracks";
  double w = g.width(st->fSmall, label) + 16;
  if (x + countW + 4 + w <= right) {
    g.text(st->fSmall, kMute, count, x, mid - 22, x + countW + 2, mid, DT_LEFT);
    addHit(st, x, mid - 22, x + countW + 2, mid, H_NONE, 0, std::move(countTip));
    x += countW + 4;
  } else if (x + w > right) {
    label = share ? "same" : "own";
    w = g.width(st->fSmall, label) + 16;
  }
  if (x + w > right) return;
  g.rbox(x, mid - 20, x + w, mid - 2, 9, kLine, kFace);
  g.text(st->fSmall, kInk, label, x, mid - 20, x + w, mid - 2, DT_CENTER);
  addHit(
      st, x, mid - 21, x + w, mid - 1, H_REEL_MODE, 0,
      share
          ? "Same tracks: tracks with the same name share one REAPER track (each AAF's automation stays in its own time). Click: every AAF gets its own tracks."
          : "Own tracks: every AAF gets its own REAPER tracks (the reel in the name). Click: tracks with the same name share one track.");
}

void paintReelBar(State *st, const Gfx &g, double left, double right, double mid) {
  TabRow row = collectTabs(st);

  // Room for "n tracks in all" and the same / own tracks switch, as wide as they are drawn.
  // Why (2026-12-01, 1.0.1, commit 9cff7c1): with several AAFs and a moved timecode the header got too full and the
  // count and the switch ran under the Reset TC Offset button. The count goes first because the Import button says it
  // too, then the switch gets its short name, then it drops.
  const double avail = right - left;
  fitLabels(st, g, row,
            avail - (g.width(st->fSmall, "888 tracks in all") + 8) - (g.width(st->fSmall, "same tracks") + 16 + 8) -
                12);

  // Still too many (a moved timecode takes room too): the tabs may use the room of the count and the switch, and what
  // does not fit then is left out.
  const bool steps = row.width(g) > avail - 2;
  if (steps) pickVisibleTabs(g, row, avail - 2);

  double x = left;
  if (steps) {
    paintStep(st, g, row, true, x, mid);
    x += kStepW + kGap;
  }
  for (int k = row.first; k <= row.last; k++) {
    paintTab(st, g, row, k, x, mid);
    x += row.width(g, k);
  }
  if (steps) {
    paintStep(st, g, row, false, x, mid);
    x += kStepW + kGap;
  }
  g.rbox(x, mid - 21, x + kPlusW - 4, mid - 1, 10, kLine, kFace);
  g.text(st->fBody, kInk, "+", x, mid - 22, x + kPlusW - 4, mid - 1, DT_CENTER);
  addHit(st, x, mid - 22, x + kPlusW - 4, mid, H_REEL_ADD, 0, kAddReelTip);
  paintShareSwitch(st, g, x + kPlusW + 4, right, mid);
}

} // namespace olaaf
