// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The note about a newer OLAAF: drawing it, its click and its right-click menu, and following the download.

#include "update_note.h"

#include <string>
#include <utility>

#include "../../core/util.h"
#include "../theme.h"
#include "../system_open.h"
#include "../update.h"
#include "colors.h"
#include "file_dialogs.h"
#include "gfx.h"
#include "layout.h"
#include "popup_menu.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// Returns the footer's note about a newer OLAAF, such as "1.0.4 is out".
static std::string updateNote(State *st) {
  std::string v = st->updTag;
  if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v = v.substr(1);
  return v + " is out";
}

// Draws the note about a newer OLAAF in the footer, as in every dmajorsound tool: a light red dot that blinks and
// "1.0.4 is out", right-aligned to `right`. While downloading it shows the percentage, then "downloaded" or "Download
// failed". Returns its left edge, or `right` when there is no newer OLAAF.
// Why (2026-11-25, 0.8.1, commit f3f9123): the update note first blinked by the OLAAF name and moved to the footer,
// left of dmajorsound.com, so it sits where every dmajorsound tool has it.
double paintUpdateNote(State *st, const Gfx &g, double right, double t, double b) {
  if (st->updTag.empty()) return right;
  double prog = 0;
  std::string path, err;
  int dl = updateDownloadState(&prog, &path, &err);
  bool direct = !updateAssetUrl().empty(); // an installer for this system on GitHub
  std::string v = updateNote(st);
  v = v.substr(0, v.size() - 7); // "0.8.7"
  std::string note = updateNote(st);
  std::string tip;
  if (dl == 1) {
    note = prog >= 0 ? strprintf("Downloading %s \xe2\x80\xa6 %d%%", v.c_str(), (int)(prog * 100 + 0.5))
                     : "Downloading " + v + " \xe2\x80\xa6";
    tip = "OLAAF " + v + " is coming from GitHub into " + updateFolder() + ".";
  } else if (dl == 2) {
    note = v + " downloaded";
    tip = "OLAAF " + v + " is in " + updateFolder() +
          ". Click to install it (quit REAPER before you click Install). "
          "Right-click for more.";
  } else if (dl == 3) {
    note = "Download failed";
    tip = "OLAAF " + v + " could not be downloaded (" + err +
          "). Click to try again, right-click to open the page instead.";
  } else
    tip = direct ? "OLAAF " + v +
                       " is out. Click to download and install it. Right-click: download only, the download folder, "
                       "what's new."
                 : "OLAAF " + v + " is out. Click to open the download page.";
  double tw = g.width(st->fSmall, note), cy = (t + b) / 2, x = right - tw - 13;
  COLORREF dot = RGB(0xF0, 0x6E, 0x6E);
  if (dl == 1 || dl == 2) // downloading: a ring that fills up; there: a full dot, no more blinking
    g.rbox(x, cy - 3.5, x + 7, cy + 3.5, 3.5, dot, dl == 2 || prog >= 0.5 ? dot : kFace);
  else if (st->blinkOn) g.rfill(x, cy - 3.5, x + 7, cy + 3.5, 3.5, dot);
  else g.rbox(x, cy - 3.5, x + 7, cy + 3.5, 3.5, dot, kFace);
  g.text(st->fSmall, kRed, note, x + 13, t + 1, right + 8, b, DT_LEFT); // a little room: "…" and "%" measure short
  addHit(st, x - 4, t + 4, right + 4, b - 4, H_UPDATE, 0, std::move(tip));
  return x;
}

// A click on the update note: download and install (or install what is there, or try again). Without an installer for
// this system it opens the release page.
void updateClick(State *st) {
  if (st->updTag.empty()) return;
  std::string path;
  int dl = updateDownloadState(nullptr, &path, nullptr);
  if (updateAssetUrl().empty()) openWebPage(st->updUrl);
  else if (dl == 2) openInstaller(path);
  else if (dl != 1) {
    updateDownloadStart(true);
    SetTimer(st->hwnd, kDlTimer, 300, NULL);
  }
  st->repaint();
}

// A right-click on the update note: a menu with download and install, download only, the download folder and the
// release page.
void updateMenu(State *st, POINT screen) {
  if (st->updTag.empty()) return;
  std::string path;
  int dl = updateDownloadState(nullptr, &path, nullptr);
  bool direct = !updateAssetUrl().empty();
  std::string dir = updateFolder(), shortDir = dir.substr(dir.find_last_of("/\\") + 1);
  HMENU m = CreatePopupMenu();
  if (dl == 2) {
    menuAdd(m, 3, "Install now", true);
    menuAdd(m, 4, kShowIn, true);
  } else {
    menuAdd(m, 1, "Download and install", direct && dl != 1);
    menuAdd(m, 2, "Download only (install later)", direct && dl != 1);
  }
  menuSep(m);
  menuAdd(m, 5, "Download to: " + (shortDir.empty() ? dir : shortDir) + " \xe2\x80\xa6", dl != 1);
  menuAdd(m, 6, "What's new (release page)", true);
  int cmd = TrackPopupMenu(m, TPM_NONOTIFY | TPM_RETURNCMD, screen.x, screen.y, 0, st->hwnd, NULL);
  DestroyMenu(m);
  st->menuTick = GetTickCount();
  if (cmd == 1 || cmd == 2) {
    updateDownloadStart(cmd == 1);
    SetTimer(st->hwnd, kDlTimer, 300, NULL);
  } else if (cmd == 3) openInstaller(path);
  else if (cmd == 4) revealInFileBrowser(path);
  else if (cmd == 5) {
    std::string p;
    if (pickFolder(st->hwnd, "OLAAF: choose where updates are downloaded to", dir, &p)) setUpdateFolder(p, true);
  } else if (cmd == 6) openWebPage(st->updUrl);
  st->repaint();
}

// Called on the update check timer: the check runs in the background. A newer OLAAF shows its note and starts to blink;
// without an answer the window stops asking after 20 times.
void updateCheckTick(State *st) {
  std::string tag, url;
  const int state = updateCheckState(&tag, &url); // 0 still asking, 1 there is a newer one, 2 there is none
  if (state == 1) {
    st->updTag = tag;
    st->updUrl = url;
    SetTimer(st->hwnd, kBlinkTimer, 700, NULL);
    st->repaint();
  }
  if (state != 0 || ++st->updPolls > 20) KillTimer(st->hwnd, kUpdTimer);
}

// Called on the blink timer: the dot of the update note goes on or off.
void updateBlinkTick(State *st) {
  st->blinkOn = !st->blinkOn;
  st->repaint();
}

// Called on the download timer: repaints the percentage, and stops the timers once the download is there or failed.
// The installer opens on its own when asked for (see updateDownloadStart).
void updatePoll(State *st) {
  std::string path;
  if (updateDownloadState(nullptr, &path, nullptr) != 1) {
    KillTimer(st->hwnd, kDlTimer);
    KillTimer(st->hwnd, kBlinkTimer); // no more blinking once it is there or failed
    st->blinkOn = true;
  }
  st->repaint();
}

} // namespace olaaf
