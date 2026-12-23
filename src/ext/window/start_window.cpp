// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The start window. Shown when OLAAF opens: what it does in three steps, which file type, the AAFs opened before and
// one button to choose the file. It uses the same State and drawing helpers as the import window, at its own layout
// size.

#include "start_window.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../native_window.h"
#include "../theme.h"
#include "../update.h"
#include "brand.h"
#include "colors.h"
#include "error_log_panel.h"
#include "gfx.h"
#include "hit_test.h"
#include "layout.h"
#include "session_info.h"
#include "start_view.h"
#include "state.h"
#include "update_note.h"
#include "widgets.h"

// macOS and Linux: SWELL builds the (empty) window from this resource; everything in it is drawn by hand.
#define IDD_OLAAF_START 4713
#ifndef _WIN32
#include "../../../third_party/reaper-sdk/WDL/swell/swell-dlggen.h"
#ifndef SWELL_DLG_WS_DEFAULT_SCALING
#define SWELL_DLG_WS_DEFAULT_SCALING 0
#endif
// SWELL's resource macros are not C++ statements, so clang-format leaves this block as it is.
// clang-format off
SWELL_DEFINE_DIALOG_RESOURCE_BEGIN(IDD_OLAAF_START, SWELL_DLG_WS_FLIPPED | SWELL_DLG_WS_NOAUTOSIZE | SWELL_DLG_WS_OPAQUE | SWELL_DLG_WS_RESIZABLE,
                                   "OLAAF", 760, 540, 1.0)
BEGIN
END
SWELL_DEFINE_DIALOG_RESOURCE_END(IDD_OLAAF_START)
// clang-format on
#undef min
#undef max
#endif

namespace olaaf {

// The start window, while it is open.
static HWND g_startHwnd = nullptr;
HWND startWindowHwnd() { return g_startHwnd; }

// Shows the file chooser; when AAFs were picked, the start window closes with them.
static void startPick(State *st) {
  if (!st->start || !st->start->pick) return;
  std::vector<std::string> files = st->start->pick(st->hwnd);
  if (files.empty()) return; // cancelled: the start window stays
  st->start->result = files;
  EndDialog(st->hwnd, 1);
}

// Prepares the window when it opens: size, title, layout and the timers for the update note and the error log.
static void startOpened(State *st, HWND hwnd) {
  setWindowData(hwnd, st);
  st->hwnd = hwnd;
  st->base = st->scale = monitorScale(hwnd);
  fitWindow(hwnd, kStartW, kStartH, st->base);
  olSetText(hwnd, "OLAAF \xe2\x80\x93 AAF Import for Reaper");
  g_startHwnd = hwnd;
  relayout(st, kStartW, kStartH);
  SetTimer(hwnd, kUpdTimer, 1000, NULL); // is there a newer OLAAF?
  SetTimer(hwnd, kLogTimer, 700, NULL);  // new entries in the error log, and its blinking dot
  SetFocus(hwnd);
}

// Cleans up when the window closes.
static void startClosed(State *st, HWND hwnd) {
  KillTimer(hwnd, kUpdTimer);
  KillTimer(hwnd, kBlinkTimer);
  KillTimer(hwnd, kLogTimer);
  if (g_startHwnd == hwnd) g_startHwnd = nullptr;
  freeFonts(st);
}

// Runs what belongs to one timer.
static void startTimer(State *st, WPARAM timer) {
  if (timer == kUpdTimer) updateCheckTick(st);
  else if (timer == kDlTimer) updatePoll(st);
  else if (timer == kBlinkTimer) updateBlinkTick(st);
  else if (timer == kLogTimer) logTick(st);
}

// Shows the hint of what is under the mouse and highlights a recent file.
static void startMouseMove(State *st, int x, int y) {
  const Hit *h = hitAt(st, x, y);
  const std::string tip = h ? h->tip : std::string();
  const int hover = h && h->id == H_START_RECENT ? h->idx : -1;
  if (tip == st->tip && hover == st->startHover) return;
  st->tip = tip;
  st->startHover = hover;
  st->repaint();
}

// Opens the update note's menu, the only context menu here. `p` is in window coordinates.
static void startContextMenu(State *st, POINT p) {
  const Hit *h = hitAt(st, p.x, p.y);
  if (!h || h->id != H_UPDATE) return;
  ClientToScreen(st->hwnd, &p);
  updateMenu(st, p);
}

// Handles a click. A click outside an open look menu or error log only closes it.
static void startClick(State *st, int x, int y) {
  const Hit *h = hitAt(st, x, y);
  if (st->themeMenu && (!h || (h->id != H_THEME && h->id != H_THEME_BG && h->id != H_THEME_PICK))) {
    st->themeMenu = false;
    st->repaint();
    return;
  }
  if (st->logOpen && (!h || h->id < H_LOG || h->id > H_LOG_CLOSE)) {
    st->logOpen = false;
    st->repaint();
    return;
  }
  if (!h || logClick(st, h->id)) return;

  switch (h->id) {
  case H_THEME:
    st->themeMenu = !st->themeMenu;
    st->repaint();
    break;
  case H_THEME_PICK:
    pickTheme(st, h->idx);
    st->repaint();
    break;
  case H_START_PICK: startPick(st); break;
  case H_UPDATE: updateClick(st); break;
  case H_START_CANCEL: EndDialog(st->hwnd, 0); break;
  case H_START_RECENT:
    if (st->start && h->idx >= 0 && h->idx < (int)st->start->recent.size()) {
      st->start->result = {st->start->recent[(size_t)h->idx]};
      EndDialog(st->hwnd, 1);
    }
    break;
  }
}

// Handles a key: Return picks a file, Esc closes the look menu or the error log first, then the window. Returns
// whether the key was one of them.
static bool startKey(State *st, WPARAM key) {
  if (key == VK_RETURN) {
    startPick(st);
    return true;
  }
  if (key != VK_ESCAPE) return false;
  if (st->themeMenu || st->logOpen) {
    st->themeMenu = st->logOpen = false;
    st->repaint();
  } else {
    EndDialog(st->hwnd, 0);
  }
  return true;
}

// The start window's procedure: hands each message to its function above.
static INT_PTR CALLBACK startProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  State *st = (State *)windowData(hwnd);
  if (!st && msg != WM_INITDIALOG) return 0;
  switch (msg) {
  case WM_INITDIALOG: startOpened((State *)lp, hwnd); return 0;
  case WM_DESTROY: startClosed(st, hwnd); return 0;
  case WM_CLOSE: EndDialog(hwnd, 0); return 0;
  case WM_TIMER: startTimer(st, wp); return 0;
  case WM_ERASEBKGND: return 1;
  case WM_PAINT: paintWindow(hwnd, [st](HDC dc) { paintStart(st, dc); }); return 0;
  case WM_SIZE:
    relayout(st, kStartW, kStartH);
    st->repaint();
    return 0;
  case WM_GETMINMAXINFO: {
    MINMAXINFO *mm = (MINMAXINFO *)lp;
    mm->ptMinTrackSize.x = (LONG)(kStartW * st->base * 0.7);
    mm->ptMinTrackSize.y = (LONG)(kStartH * st->base * 0.7);
    return 0;
  }
  case WM_MOUSEMOVE: startMouseMove(st, (short)LOWORD(lp), (short)HIWORD(lp)); return 0;
  case WM_LBUTTONUP: startClick(st, (short)LOWORD(lp), (short)HIWORD(lp)); return 0;
  case WM_RBUTTONUP:
  case WM_CONTEXTMENU: {
    if (GetTickCount() - st->menuTick < 600) return 0; // the same click, sent as both messages
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    if (msg == WM_CONTEXTMENU) {
      if (p.x == -1 && p.y == -1) return 0; // the menu key: no position
      ScreenToClient(hwnd, &p);
    }
    startContextMenu(st, p);
    return 0;
  }
#ifdef _WIN32
  case WM_GETDLGCODE: SetWindowLongPtr(hwnd, DWLP_MSGRESULT, DLGC_WANTALLKEYS); return TRUE;
#endif
  case WM_KEYDOWN: return startKey(st, wp);
  case WM_COMMAND:
    if (LOWORD(wp) == IDOK) startPick(st);
    else if (LOWORD(wp) == IDCANCEL) EndDialog(hwnd, 0);
    return 0;
  }
  return 0;
}

// Shows the start window and waits until it is closed (see dialog.h).
std::vector<std::string> showStartWindow(HWND parent, const std::vector<std::string> &recent,
                                         std::function<std::vector<std::string>(HWND parent)> pick,
                                         std::function<void(const char *key)> saveTheme) {
  StartData sd;
  sd.recent = recent;
  sd.pick = std::move(pick);
  sd.saveTheme = std::move(saveTheme);
  State st;
  st.start = &sd;
  const WindowSpec spec = {IDD_OLAAF_START, WindowFrame::Resizable, 380, 270};
  runWindow(parent, spec, (DLGPROC)startProc, &st);
  return sd.result;
}

} // namespace olaaf
