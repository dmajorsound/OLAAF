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

// Draws a key cap with its label at x and moves x past it.
static void keyCap(State *st, const Gfx &g, double &x, double y, const std::string &k) {
  double w = std::max(24.0, g.width(st->fKey, k) + 14);
  g.rbox(x, y, x + w, y + 22, 5, kLine, mixColor(kPanel, kInk, 0.08));
  g.text(st->fKey, kInk, k, x, y, x + w, y + 22, DT_CENTER);
  x += w + 4;
}

// Draws the help window with the keyboard shortcuts, over everything.
void paintHelp(State *st, const Gfx &g) {
  // Three blocks left, one right; drawn over everything (footer too), always inside the window.
  const double rowH = 26, w = 860, h = 74 + (24 + 3 * rowH + 10) + (24 + 6 * rowH + 10) + (24 + 8 * rowH + 10) + 52;
  double l = (W - w) / 2, t = std::max(8.0, std::min(kTopH + 6, H - h - 8));
  g.rfill(l - 1, t + 2, l + w + 3, t + h + 6, 16, mixColor(kFace, RGB(0, 0, 0), olaaf::darkTheme() ? 0.35 : 0.10));
  g.rbox(l, t, l + w, t + h, 16, kLine, kPop);
  addHit(st, l, t, l + w, t + h, H_HELP_BG, 0);
  g.text(st->fHead, kInk, "Help and keyboard shortcuts", l + 24, t + 16, l + w - 200, t + 40, DT_LEFT);
  g.text(st->fSmall, kMute, "The same keys on Mac and Windows. Hover over anything in OLAAF for a short hint.", l + 24,
         t + 40, l + w - 60, t + 58, DT_LEFT);
  button(st, g, l + w - 44, t + 14, l + w - 16, t + 42, "\xc3\x97", H_HELP_CLOSE, 0, "Close (Esc).");
  { // the manual on dmajorsound.com, in the browser
    const char *ml = "Read manual";
    double mw = g.width(st->fBody, ml) + 28;
    button(st, g, l + w - 52 - mw, t + 14, l + w - 52, t + 42, ml, H_HELP_MANUAL, 0,
           "Open the OLAAF manual on dmajorsound.com in your browser.");
  }

  struct KeyRow {
    const char *keys;
    const char *what;
  };

  // Keys separated by '|', several ways by '/'.
  const KeyRow play[] = {{"Space", "Play / stop from the playhead"},
                         {"Shift|Space", "Play / stop the selected event"},
                         {"Click ruler", "Move the playhead"}};
  const KeyRow view[] = {{"+/\xe2\x88\x92/T/R", "Zoom in / out (T in, R out)"},
                         {"Alt|Wheel", "Zoom (Option on the Mac)"},
                         {"Shift|Wheel", "Move through time"},
                         {"F", "Show the whole AAF"},
                         {"Z", "Zoom to the selection, playhead to it"},
                         {"A", "All automation on / off"}};
  const KeyRow ev[] = {{"V/P", "Volume / pan of a track (selected or pointed)"},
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
  const KeyRow win[] = {{"Cmd/Ctrl|Z", "Undo (Shift: redo)"},
                        {"Return", "Import"},
                        {"O", "Options"},
                        {"H", "This help"},
                        {"1/2/3", "Show reel 1, 2, 3\xe2\x80\xa6"},
                        {"Shift|\xe2\x86\x90/\xe2\x86\x92", "Previous / next reel"},
                        {"Tab", "Next track (Shift + Tab: previous)"},
                        {"Esc", "Close a panel, then the window"}};
  auto block = [&](double x, double &y, const char *head, const KeyRow *rows, int n) {
    g.text(st->fSmall, kMute, head, x, y, x + 380, y + 20, DT_LEFT);
    y += 24;
    for (int i = 0; i < n; i++) {
      double kx = x;
      std::string keys = rows[i].keys;
      size_t a = 0;
      while (a <= keys.size()) {
        size_t b = keys.find_first_of("|/", a);
        std::string k = keys.substr(a, b == std::string::npos ? std::string::npos : b - a);
        keyCap(st, g, kx, y + 2, k);
        if (b == std::string::npos) break;
        if (keys[b] == '|') {
          g.text(st->fSmall, kMute, "+", kx - 2, y, kx + 8, y + 26, DT_CENTER);
          kx += 10;
        } else kx += 2;
        a = b + 1;
      }
      g.text(st->fBody, kInk, rows[i].what, x + 150, y, x + 412, y + 26, DT_LEFT);
      y += rowH;
    }
    y += 10;
  };
  double y1 = t + 74, y2 = t + 74;
  block(l + 24, y1, "Listening", play, 3);
  block(l + 24, y1, "View", view, (int)(sizeof(view) / sizeof(view[0])));
  block(l + 24, y1, "Window", win, 8);
  block(l + 424, y2, "Events and tracks", ev, (int)(sizeof(ev) / sizeof(ev[0])));
  double y = std::max(y1, y2) + 2;
  g.fill(l + 24, y, l + w - 24, y + 1, kLine);
  g.text(st->fSmall, kMute,
         "Set where the AAF starts in REAPER on top, choose what comes along under Options, then Import. "
         "Clip gain, fades, folders and video",
         l + 24, y + 8, l + w - 24, y + 26, DT_LEFT);
  g.text(st->fSmall, kMute,
         "come into REAPER as you see them here. V " OLAAF_VERSION_STRING " \xc2\xb7 dmajorsound.com", l + 24, y + 26,
         l + w - 24, y + 44, DT_LEFT);
}

} // namespace olaaf
