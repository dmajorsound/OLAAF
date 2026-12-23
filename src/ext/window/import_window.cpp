// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The import window: painting it from its parts, its window procedure, and opening and closing it.

#include "import_window.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>

#include "../../core/choices.h"
#include "../dialog.h"
#include "../native_window.h"
#include "../theme.h"
#include "arrange_view.h"
#include "brand.h"
#include "colors.h"
#include "edits.h"
#include "embedded_audio.h"
#include "error_log_panel.h"
#include "event_bar.h"
#include "footer.h"
#include "gfx.h"
#include "help_panel.h"
#include "hit_test.h"
#include "keys.h"
#include "layout.h"
#include "media_search.h"
#include "menus.h"
#include "missing_panel.h"
#include "mouse.h"
#include "options_panel.h"
#include "playback.h"
#include "popovers.h"
#include "questions.h"
#include "reel_tabs.h"
#include "rules_panel.h"
#include "session_info.h"
#include "state.h"
#include "stereo_meter.h"
#include "text_edit.h"
#include "top_bar.h"
#include "update_note.h"
#include "widgets.h"

// macOS and Linux: SWELL builds the (empty) window from this resource; everything in it is drawn by hand.
#define IDD_OLAAF_IMPORT 4712
#ifndef _WIN32
#include "../../../third_party/reaper-sdk/WDL/swell/swell-dlggen.h"
#ifndef SWELL_DLG_WS_DEFAULT_SCALING
#define SWELL_DLG_WS_DEFAULT_SCALING 0
#endif
// SWELL's resource macros are not C++ statements, so clang-format leaves this block as it is.
// clang-format off
SWELL_DEFINE_DIALOG_RESOURCE_BEGIN(IDD_OLAAF_IMPORT, SWELL_DLG_WS_FLIPPED | SWELL_DLG_WS_NOAUTOSIZE | SWELL_DLG_WS_OPAQUE | SWELL_DLG_WS_RESIZABLE,
                                   "OLAAF", 1180, 800, 1.0)
BEGIN
END
SWELL_DEFINE_DIALOG_RESOURCE_END(IDD_OLAAF_IMPORT)
// clang-format on
#undef min
#undef max
#endif

namespace olaaf {

// Paints the whole import dialog, from the bottom layer up: the bars and the arrange window, then the questions,
// popovers and panels, the footer, help, the look menu and the stereo meter on top.
void paintImportWindow(State *st, HDC dc) {
  Gfx g{dc, st->scale, st->ox, st->oy};
  st->hits.clear();
  RECT cr;
  GetClientRect(st->hwnd, &cr);
  {
    HBRUSH br = CreateSolidBrush(kFace);
    FillRect(dc, &cr, br);
    DeleteObject(br);
  }
  paintTopBar(st, g);
  paintArrange(st, g);
  paintEventBar(st, g);
  paintFpsWarning(st, g);
  paintReelAsk(st, g);
  paintEmbedAsk(st, g);
  if (st->folderTrack >= 0 && st->opt->folders) paintFolderPopover(st, g);
  if (st->destTrack >= 0) paintDestPopover(st, g);
  if (st->palTrack >= 0 || !st->palFolder.empty()) paintPalette(st, g);
  if (st->optsOpen) paintOptions(st, g);
  if (st->missingOpen) paintMissing(st, g);
  if (st->rulesOpen) paintRules(st, g);
  paintFooter(st, g);
  if (st->helpOpen) paintHelp(st, g); // over the footer too
  if (st->themeMenu) paintThemeMenu(st, g);
  if (st->logOpen) paintLogPopover(st, g, W - 8);
  paintGonio(st, g);
}

// Closes the window: modal -> EndDialog, modeless -> destroy it, then hand the result on.
void closeDialog(State *st, bool accepted) {
  st->accepted = accepted;
  st->opt->tcOffset = tcOffset(st);
  for (int i = 0; i < reelCount(st); i++) { // every reel: the shared options, and its choices kept for next time
    Importer *imp;
    ImportOptions *opt;
    if (!reelAt(st, i, &imp, &opt) || reelHidden(st, i)) continue;
    if (i != st->reel) copyShared(*st->opt, *opt);
    if (accepted && st->host && st->host->saveChoices)
      st->host->saveChoices(choicesFileName(imp->session().aafPath), choicesToText(imp->session(), *opt));
  }
  if (!st->modeless) {
    EndDialog(st->hwnd, accepted ? 1 : 0);
    return;
  }
  std::function<void(bool)> cb = st->onClose;
  DestroyWindow(st->hwnd); // deletes st (WM_DESTROY)
  if (cb) cb(accepted);
}

// The import window that is open, if any (there is only ever one).
static State *g_open = nullptr;
State *openImportState() { return g_open; }

// Gives the window the size it had last time (as the system measures it, with its frame), centered on REAPER.
static void restoreSize(State *st) {
  if (!st->host || !st->host->getSetting) return;
  const int w = atoi(st->host->getSetting("winW").c_str()), h = atoi(st->host->getSetting("winH").c_str());
  if (w < 400 || h < 300 || w >= 10000 || h >= 10000) return;
  int x = 0, y = 0;
  if (HWND parent = GetParent(st->hwnd)) {
    RECT r = {0, 0, 0, 0};
    GetWindowRect(parent, &r);
    x = std::max(0, (int)(r.left + r.right - w) / 2);
    y = std::max(0, (int)(r.top + r.bottom - h) / 2);
  }
  SetWindowPos(st->hwnd, NULL, x, y, w, h, SWP_NOZORDER);
}

// Keeps the window's size for next time.
static void keepSize(State *st) {
  RECT r;
  if (!GetWindowRect(st->hwnd, &r) || r.right - r.left < 400) return;
  st->saveSetting("winW", std::to_string(r.right - r.left));
  st->saveSetting("winH", std::to_string(std::abs(r.bottom - r.top)));
}

// Sets the new window up: its size, the shown AAF with its last choices, the waveforms, the questions to ask first,
// and the timers.
static void openWindow(State *st, HWND hwnd) {
  st->hwnd = hwnd;
  g_open = st;
  st->base = st->scale = monitorScale(hwnd); // sharp on every screen
  fitWindow(hwnd, W, H, st->base);
  olSetText(hwnd, "OLAAF \xe2\x80\x93 AAF Import for Reaper");
  st->reelViews.resize((size_t)reelCount(st));
  showFirstTime(st);
  restoreSize(st);
  relayout(st);
  if (st->host && st->host->getSetting) st->showSamples = st->host->getSetting("samples") == "1";
  startWaveforms(st);
  embedCheck(st);                                   // audio inside the AAF: unpack it for waveforms, or items only?
  if (shownReels(st).size() > 1) askAboutReels(st); // several AAFs chosen at once
  SetTimer(hwnd, kUpdTimer, 1000, NULL);            // is there a newer OLAAF?
  SetTimer(hwnd, kLogTimer, 700, NULL);             // new entries in the error log, and its blinking dot
}

// The window is going away: stops everything that still runs for it and frees what it holds. A modeless window's State
// was made for it (openImportDialog) and goes with it.
static void destroyWindow(State *st) {
  keepSize(st);
  if (g_open == st) g_open = nullptr;
  for (int timer : {kPeakTimer, kUpdTimer, kBlinkTimer, kLogTimer}) KillTimer(st->hwnd, timer);
  stopPlay(st);
  embedCancel(st, nullptr); // waits for the file being unpacked; the import uses the AAF next
  st->peaks.stop();
  freeFonts(st);
  if (st->editBrush) DeleteObject(st->editBrush);
  if (st->modeless) {
    setWindowData(st->hwnd, nullptr);
    delete st;
  }
}

// The playback timer: moves the playhead, turns the page when it runs off the right, and feeds the stereo meter.
static void playTick(State *st) {
  const double pos = st->host && st->host->previewPos ? st->host->previewPos() : -1;
  if (pos < 0) stopPlay(st);
  else {
    st->playPos = pos;
    if (st->playClip) gonioUpdate(st);
    if (st->playTL) {
      st->playhead = pos;
      if (pos > st->viewStart + st->viewLen * 0.95) st->viewStart = pos - st->viewLen * 0.05;
    }
  }
  st->repaint();
}

// The waveform timer: shows what was unpacked or read since the last paint, and stops once everything is there.
static void waveformTick(State *st) {
  const bool unpacking = st->embedJob != nullptr;
  if (unpacking) embedPoll(st);
  const bool news = st->peaks.version() != st->peakSeen;
  if (unpacking || news) st->repaint();
  if (!st->embedJob && !st->peaks.busy() && st->peaks.version() == st->peakSeen) KillTimer(st->hwnd, kPeakTimer);
}

// Hands a timer to the part of the window it belongs to.
static void onTimer(State *st, WPARAM timer) {
  switch (timer) {
  case kPeakTimer: waveformTick(st); break;
  case kPlayTimer: playTick(st); break;
  case kLogTimer: logTick(st); break;
  case kUpdTimer: updateCheckTick(st); break;
  case kBlinkTimer: updateBlinkTick(st); break;
  case kDlTimer: updatePoll(st); break;
  }
}

// Messages from the text field, and Return and Esc as the system's dialog handling sends them. Esc leaves the field
// first, then closes the popovers, then the window.
static void onCommand(State *st, int id, int notification) {
  if (id == IDC_TCEDIT) {
    if (notification == EN_KILLFOCUS) endEdit(st, true);
  } else if (id == IDOK) endEdit(st, true);
  else if (id == IDCANCEL) {
    if (st->editing()) endEdit(st, false);
    else if (st->popoverOpen()) {
      st->closePopovers();
      st->repaint();
    } else closeDialog(st, false);
  }
}

// Returns the mouse position that a message carries: in the window, or on the screen for the wheel and context menus.
static POINT mousePoint(LPARAM lp) { return {(short)LOWORD(lp), (short)HIWORD(lp)}; }

// The import dialog's window procedure: hands every message to the part of the window it is for. Mouse and keys are in
// mouse.cpp and keys.cpp.
static INT_PTR CALLBACK importWindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  State *st = (State *)windowData(hwnd);
  // Why (2026-11-25, bug, commit a6e4740): a mouse move that arrived before the window was set up could hit a missing
  // state (null pointer).
  if (!st && msg != WM_INITDIALOG) return 0; // before set-up or after the window is gone: the default handling
  switch (msg) {
  case WM_INITDIALOG:
    setWindowData(hwnd, (State *)lp);
    openWindow((State *)lp, hwnd);
    return 0;
  case WM_TIMER: onTimer(st, wp); return 0;
  case WM_ERASEBKGND: return 1;
  case WM_PAINT: paintWindow(hwnd, [st](HDC dc) { paintImportWindow(st, dc); }); return 0;
  case WM_SIZE:
    endEdit(st, true);
    relayout(st);
    st->repaint();
    return 0;
  case WM_GETMINMAXINFO: {
    MINMAXINFO *mm = (MINMAXINFO *)lp;
    mm->ptMinTrackSize.x = (LONG)(W * st->base * 0.6);
    mm->ptMinTrackSize.y = (LONG)(H * st->base * 0.6);
    return 0;
  }
#ifdef _WIN32
  case 0x02E0: { // WM_DPICHANGED: moved to a screen with another scaling; takes the size Windows suggests, drawn sharp
    st->base = HIWORD(wp) / 96.0;
    const RECT *r = (const RECT *)lp;
    SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
    relayout(st);
    st->repaint();
    return 0;
  }
  case WM_GETDLGCODE: // the dialog wants the arrow keys and letters for the selected events
    SetWindowLongPtr(hwnd, DWLP_MSGRESULT, DLGC_WANTARROWS | DLGC_WANTCHARS | DLGC_WANTTAB);
    return TRUE;
  case WM_CTLCOLOREDIT: { // the text field takes the colors of the place it is typed in
    if (st->editBrush) DeleteObject(st->editBrush);
    const bool counter = st->editKind == EditKind::Timecode;
    st->editBrush = CreateSolidBrush(counter ? kCounterBg : kPanel);
    SetTextColor((HDC)wp, counter ? kCounterInk : kInk);
    SetBkColor((HDC)wp, counter ? kCounterBg : kPanel);
    return (INT_PTR)st->editBrush;
  }
#endif

  // Keys
  case WM_SYSKEYDOWN: // Alt / Option + V or P
    return (wp == 'V' || wp == 'P') && handleKey(st, (int)wp);
  case WM_KEYDOWN: return handleKey(st, (int)wp);

  // The mouse
  // Why (2026-11-25, bug, commit 73a2d71): double-clicks arrive as their own message and were dropped, so renaming a
  // track only worked with slow clicks.
  case WM_LBUTTONDBLCLK: // the second click of a double-click (Windows / macOS send it instead of a down)
  case WM_LBUTTONDOWN: mouseDown(st, mousePoint(lp)); return 0;
  case WM_LBUTTONUP: mouseUp(st, mousePoint(lp)); return 0;
  case WM_MOUSEMOVE: mouseMove(st, mousePoint(lp)); return 0;
  case WM_MOUSEHWHEEL: mouseWheelSideways(st, (short)HIWORD(wp)); return 0;
  case WM_MOUSEWHEEL: {
    POINT p = mousePoint(lp);
    ScreenToClient(hwnd, &p);
    mouseWheel(st, (short)HIWORD(wp), p);
    return 0;
  }
  case WM_RBUTTONUP: // the event's file or the track: their menus
    if (!st->reelAsk && !st->embedAsk) rightClick(st, mousePoint(lp));
    return 0;
  case WM_CONTEXTMENU: { // some systems send this instead (or as well): the same menus, once
    POINT p = mousePoint(lp);
    const bool fromKeyboard = p.x == -1 && p.y == -1; // no place to point at
    if (st->reelAsk || st->embedAsk || GetTickCount() - st->menuTick < 600 || fromKeyboard) return 0;
    ScreenToClient(hwnd, &p);
    rightClick(st, p);
    return 0;
  }

  case WM_COMMAND: onCommand(st, LOWORD(wp), HIWORD(wp)); return 0;
  case WM_CLOSE: closeDialog(st, false); return 0;
  case WM_DESTROY: destroyWindow(st); return 0;
  }
  return 0;
}

// Returns the open import window, or nullptr.
HWND openDialogHwnd() { return g_open ? g_open->hwnd : nullptr; }

// Opens the import dialog without blocking REAPER (see dialog.h). The State lives until the window is destroyed.
HWND openImportDialog(HWND parent, Importer &imp, ImportOptions &opt, const DialogHost &host,
                      std::function<void(bool accepted)> onClose) {
  if (g_open) { // one at a time
    ShowWindow(g_open->hwnd, SW_SHOW);
    SetForegroundWindow(g_open->hwnd);
    return nullptr;
  }
  State *st = new State;
  st->imp = &imp;
  st->opt = &opt;
  st->host = &host;
  st->merge = opt.mergeStereo;
  st->modeless = true;
  st->onClose = std::move(onClose);
  const WindowSpec spec = {IDD_OLAAF_IMPORT, WindowFrame::MaximizableAndMinimizable, 600, 400};
  HWND h = createWindow(parent, spec, (DLGPROC)importWindowProc, st);
  if (!h) {
    delete st;
    return nullptr;
  }
  ShowWindow(h, SW_SHOW);
  return h;
}

// Shows the import dialog and waits until it is closed (see dialog.h).
bool showImportDialog(HWND parent, Importer &imp, ImportOptions &opt, const DialogHost &host) {
  State st;
  st.imp = &imp;
  st.opt = &opt;
  st.host = &host;
  st.merge = opt.mergeStereo;
  const WindowSpec spec = {IDD_OLAAF_IMPORT, WindowFrame::Maximizable, 600, 400};
  runWindow(parent, spec, (DLGPROC)importWindowProc, &st);
  return st.accepted;
}

} // namespace olaaf
