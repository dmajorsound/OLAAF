// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The help window with all shortcuts.

#include "help_panel.h"

#include <algorithm>
#include <string>

#include "../theme.h"
#include "../update.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

namespace {

// One shortcut. Keys pressed together are separated by '|', several ways to do the same by '/'.
struct KeyRow {
  const char *keys;
  const char *what;
};

const KeyRow kListening[] = {{"Space", "Play / stop from the playhead"},
                             {"Shift|Space", "Play / stop the selected event"},
                             {"Click ruler", "Move the playhead"}};
const KeyRow kView[] = {{"+/\xe2\x88\x92/T/R", "Zoom in / out (T in, R out)"},
                        {"Alt|Wheel", "Zoom (Option on the Mac)"},
                        {"Shift|Wheel", "Move through time"},
                        {"F", "Show the whole AAF"},
                        {"Z", "Zoom to the selection, playhead to it"},
                        {"A", "All automation on / off"}};
const KeyRow kWindow[] = {{"Cmd/Ctrl|Z", "Undo (Shift: redo)"},
                          {"Return", "Import"},
                          {"O", "Options"},
                          {"H", "This help"},
                          {"1/2/3", "Show reel 1, 2, 3\xe2\x80\xa6"},
                          {"Shift|\xe2\x86\x90/\xe2\x86\x92", "Previous / next reel"},
                          {"Tab", "Next track (Shift + Tab: previous)"},
                          {"Esc", "Close a panel, then the window"}};
const KeyRow kEvents[] = {{"V/P", "Volume / pan of a track (selected or pointed)"},
                          {"Alt|V/P", "Volume / pan of every track"},
                          {"Click", "Select an event (Shift-click: more)"},
                          {"Drag", "Select in a frame (start on an empty lane)"},
                          {"Cmd/Ctrl|A", "Select all events"},
                          {"\xe2\x86\x91/\xe2\x86\x93", "Move the selection one track up / down"},
                          {"M", "Mute / unmute"},
                          {"G", "Stereo meter for a stereo event"},
                          {"Shift|S", "Solo the selected event's track"},
                          {"Delete/Backspace", "Remove / restore"},
                          {"Drag names", "Order tracks, put them in folders"},
                          {"Double-click", "Rename (Tab: the next track\xe2\x80\x99s name)"},
                          {"C", "Two selected mono tracks into stereo"},
                          {"Shift|F", "Show the event\xe2\x80\x99s file (Finder / Explorer)"},
                          {"Shift|C", "Copy the event\xe2\x80\x99s file path"}};

const double kRowH = 26, kHeadingH = 24, kBlockGap = 10;

// Returns the height of a block of shortcuts with its heading.
template <size_t N> constexpr double blockHeight(const KeyRow (&)[N]) { return kHeadingH + N * kRowH + kBlockGap; }

// Draws one key cap at x and moves x past it.
void keyCap(State *st, const Gfx &g, double &x, double y, const std::string &key) {
  const double w = std::max(24.0, g.width(st->fKey, key) + 14);
  g.rbox(x, y, x + w, y + 22, 5, kLine, mixColor(kPanel, kInk, 0.08));
  g.text(st->fKey, kInk, key, x, y, x + w, y + 22, DT_CENTER);
  x += w + 4;
}

// Draws the key caps of one shortcut, with a "+" between keys pressed together.
void keyCaps(State *st, const Gfx &g, double x, double y, const std::string &keys) {
  for (size_t start = 0;;) {
    const size_t end = keys.find_first_of("|/", start);
    keyCap(st, g, x, y + 2, keys.substr(start, end == std::string::npos ? end : end - start));
    if (end == std::string::npos) return;
    if (keys[end] == '|') {
      g.text(st->fSmall, kMute, "+", x - 2, y, x + 8, y + kRowH, DT_CENTER);
      x += 10;
    } else {
      x += 2;
    }
    start = end + 1;
  }
}

// Draws a block of shortcuts under its heading and moves y below it.
template <size_t N>
void block(State *st, const Gfx &g, double x, double &y, const char *heading, const KeyRow (&rows)[N]) {
  g.text(st->fSmall, kMute, heading, x, y, x + 380, y + 20, DT_LEFT);
  y += kHeadingH;
  for (const KeyRow &row : rows) {
    keyCaps(st, g, x, y, row.keys);
    g.text(st->fBody, kInk, row.what, x + 150, y, x + 412, y + kRowH, DT_LEFT);
    y += kRowH;
  }
  y += kBlockGap;
}

} // namespace

// Draws the help window with the keyboard shortcuts, over everything (the footer too) and always inside the window:
// three blocks on the left, one on the right.
void paintHelp(State *st, const Gfx &g) {
  const double w = 860, h = 74 + blockHeight(kListening) + blockHeight(kView) + blockHeight(kWindow) + 52;
  const double l = (W - w) / 2, r = l + w, t = std::max(8.0, std::min(kTopH + 6, H - h - 8));
  popover(st, g, l, t, r, t + h, 16, H_HELP_BG);

  g.text(st->fHead, kInk, "Help and keyboard shortcuts", l + 24, t + 16, r - 200, t + 40, DT_LEFT);
  g.text(st->fSmall, kMute, "The same keys on Mac and Windows. Hover over anything in OLAAF for a short hint.", l + 24,
         t + 40, r - 60, t + 58, DT_LEFT);
  button(st, g, r - 44, t + 14, r - 16, t + 42, "\xc3\x97", H_HELP_CLOSE, 0, "Close (Esc).");
  const char *manual = "Read manual";
  button(st, g, r - 80 - g.width(st->fBody, manual), t + 14, r - 52, t + 42, manual, H_HELP_MANUAL, 0,
         "Open the OLAAF manual on dmajorsound.com in your browser.");

  double leftY = t + 74, rightY = t + 74;
  block(st, g, l + 24, leftY, "Listening", kListening);
  block(st, g, l + 24, leftY, "View", kView);
  block(st, g, l + 24, leftY, "Window", kWindow);
  block(st, g, l + 424, rightY, "Events and tracks", kEvents);

  const double y = std::max(leftY, rightY) + 2;
  g.fill(l + 24, y, r - 24, y + 1, kLine);
  g.text(st->fSmall, kMute,
         "Set where the AAF starts in REAPER on top, choose what comes along under Options, then Import. "
         "Clip gain, fades, folders and video",
         l + 24, y + 8, r - 24, y + 26, DT_LEFT);
  g.text(st->fSmall, kMute,
         "come into REAPER as you see them here. V " OLAAF_VERSION_STRING " \xc2\xb7 dmajorsound.com", l + 24, y + 26,
         r - 24, y + 44, DT_LEFT);
}

} // namespace olaaf
