// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The import window: painting it from its parts, its window procedure, and opening and closing it.

#include "import_window.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <utility>

#include "../../core/choices.h"
#include "../dialog.h"
#include "../native_window.h"
#include "../theme.h"
#include "arrange_view.h"
#include "brand.h"
#include "clicks.h"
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
#include "menus.h"
#include "missing_panel.h"
#include "moves.h"
#include "options_panel.h"
#include "playback.h"
#include "popovers.h"
#include "questions.h"
#include "reel_tabs.h"
#include "rows.h"
#include "rules_panel.h"
#include "session_info.h"
#include "start_window.h"
#include "state.h"
#include "stereo_meter.h"
#include "text_edit.h"
#include "top_bar.h"
#include "update_note.h"
#include "view.h"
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

// The import dialog's window procedure: setup, painting, mouse, keys, timers, resizing and closing.
static INT_PTR CALLBACK importWindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  State *st = (State *)windowData(hwnd);
  // Why (2026-11-25, bug, commit a6e4740): a mouse move that arrived before the window was set up could hit a missing
  // state (null pointer).
  if (!st && msg != WM_INITDIALOG) return 0; // before set-up or after the window is gone: the default handling
  switch (msg) {
  case WM_INITDIALOG: {
    st = (State *)lp;
    setWindowData(hwnd, st);
    st->hwnd = hwnd;
    g_open = st;
    st->base = st->scale = monitorScale(hwnd); // sharp on every screen
    fitWindow(hwnd, W, H, st->base);
    olSetText(hwnd, "OLAAF \xe2\x80\x93 AAF Import for Reaper");
    restoreChoices(st);
    st->reelViews.resize((size_t)reelCount(st));

    // The size it had last time (whole window, as the system measures it), centered on REAPER.
    if (st->host && st->host->getSetting) {
      int w = atoi(st->host->getSetting("winW").c_str()), h = atoi(st->host->getSetting("winH").c_str());
      if (w >= 400 && h >= 300 && w < 10000 && h < 10000) {
        RECT pr = {0, 0, 0, 0};
        HWND par = GetParent(hwnd);
        if (par) GetWindowRect(par, &pr);
        int x = par ? (int)(pr.left + pr.right - w) / 2 : 0, y = par ? (int)(pr.top + pr.bottom - h) / 2 : 0;
        SetWindowPos(hwnd, NULL, std::max(0, x), std::max(0, y), w, h, SWP_NOZORDER);
      }
    }
    relayout(st);
    double a, b;
    sessionRange(st->imp->session(), &a, &b);
    st->viewStart = a - (b - a) * 0.02;
    st->viewLen = (b - a) * 1.04;
    st->tcAbs = std::fabs(st->opt->tcOffset);
    st->tcMinus = st->opt->tcOffset < 0;
    if (st->host && st->host->getSetting) st->showSamples = st->host->getSetting("samples") == "1";
    st->peaks.start(st->imp->session()); // waveforms fill in as the files are read
    SetTimer(hwnd, kPeakTimer, 150, NULL);
    embedCheck(st);                                   // audio inside the AAF: unpack it for waveforms, or items only?
    if (shownReels(st).size() > 1) askAboutReels(st); // several AAFs chosen at once
    SetTimer(hwnd, kUpdTimer, 1000, NULL);            // is there a newer OLAAF?
    SetTimer(hwnd, kLogTimer, 700, NULL);             // new entries in the error log, and its blinking dot
    return 0;
  }
  case WM_TIMER:
    if (st && wp == kBlinkTimer) {
      st->blinkOn = !st->blinkOn;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (st && wp == kLogTimer) {
      logTick(st);
      return 0;
    }
    if (st && wp == kDlTimer) {
      updatePoll(st);
      return 0;
    }
    if (st && wp == kUpdTimer) { // the update check runs in the background; stop asking after a while
      std::string tag, url;
      int u = st->host && st->host->updateState ? st->host->updateState(&tag, &url) : 2;
      if (u == 1) {
        st->updTag = tag;
        st->updUrl = url;
        SetTimer(hwnd, kBlinkTimer, 700, NULL);
        InvalidateRect(hwnd, NULL, FALSE);
      }
      if (u != 0 || ++st->updPolls > 20) KillTimer(hwnd, kUpdTimer);
      return 0;
    }
    if (st && wp == kPlayTimer) {
      double p = st->host && st->host->previewPos ? st->host->previewPos() : -1;
      if (p < 0) stopPlay(st);
      else {
        st->playPos = p;
        if (st->playClip) gonioUpdate(st);
        if (st->playTL) { // the playhead moves; the view follows when it runs off the right
          st->playhead = p;
          if (p > st->viewStart + st->viewLen * 0.95) st->viewStart = p - st->viewLen * 0.05;
        }
      }
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (st && wp == kPeakTimer) {
      if (st->embedJob) {
        embedPoll(st);
        InvalidateRect(hwnd, NULL, FALSE);
      }
      if (st->peaks.version() != st->peakSeen) InvalidateRect(hwnd, NULL, FALSE);
      if (!st->embedJob && !st->peaks.busy() && st->peaks.version() == st->peakSeen) KillTimer(hwnd, kPeakTimer);
    }
    return 0;
  case WM_ERASEBKGND: return 1;
#ifdef _WIN32
  case 0x02E0: // WM_DPICHANGED: moved to a screen with another scaling - take the size Windows suggests, redraw sharp
    if (st) {
      st->base = HIWORD(wp) / 96.0;
      const RECT *r = (const RECT *)lp;
      SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      relayout(st);
      InvalidateRect(hwnd, NULL, FALSE);
    }
    return 0;
#endif
  case WM_SIZE:
    if (st) {
      if (st->editKind) endEdit(st, true);
      relayout(st);
      InvalidateRect(hwnd, NULL, FALSE);
    }
    return 0;
  case WM_GETMINMAXINFO: {
    MINMAXINFO *mm = (MINMAXINFO *)lp;
    double b = st ? st->base : 1.0;
    mm->ptMinTrackSize.x = (LONG)(W * b * 0.6);
    mm->ptMinTrackSize.y = (LONG)(H * b * 0.6);
    return 0;
  }
#ifdef _WIN32
  case WM_GETDLGCODE: // the dialog wants the arrow keys and letters for the selected events
    SetWindowLongPtr(hwnd, DWLP_MSGRESULT, DLGC_WANTARROWS | DLGC_WANTCHARS | DLGC_WANTTAB);
    return TRUE;
#endif
  case WM_SYSKEYDOWN: // Alt / Option + V or P
    if (st && (wp == 'V' || wp == 'P') && handleKey(st, (int)wp)) return 1;
    break;
  case WM_KEYDOWN:
    if (st && handleKey(st, (int)wp)) return 1;
    return 0;
  case WM_PAINT: paintWindow(hwnd, [st](HDC dc) { paintImportWindow(st, dc); }); return 0;
  // Why (2026-11-25, bug, commit 73a2d71): double-clicks arrive as their own message and were dropped, so renaming a
  // track only worked with slow clicks.
  case WM_LBUTTONDBLCLK: // the second click of a double-click (Windows / macOS send it instead of a down)
  case WM_LBUTTONDOWN: {
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    if (st->reelAsk || st->embedAsk) { // a question waits for its answer: no drags, no selections underneath
      st->drag = 0;                    // the buttons answer on release (click)
      return 0;
    }
    if (st->editKind && !PtInRect(&st->editRc, p)) endEdit(st, true); // clicking elsewhere applies what was typed
    if (!st->editKind) SetFocus(hwnd);                                // so the arrow keys reach the selected events
    st->dragMoved = false;
    st->pressedClip = 0;
    int nrows = (int)st->rows.size();
    bool popOpen = st->palTrack >= 0 || !st->palFolder.empty() || st->folderTrack >= 0 || st->destTrack >= 0;
    if (PtInRect(&st->vTrack, p) && nrows > kRows) {
      if (PtInRect(&st->vThumb, p)) {
        st->drag = 1;
        st->dragFromY = p.y;
        st->dragValue = st->scrollRow;
      } else st->scrollRow += p.y < st->vThumb.top ? -kRows : kRows;
      SetCapture(hwnd);
    } else if (PtInRect(&st->hTrack, p)) {
      if (PtInRect(&st->hThumb, p)) {
        st->drag = 2;
        st->dragFromX = p.x;
        st->dragValue = st->viewStart;
      } else st->viewStart += p.x < st->hThumb.left ? -st->viewLen * 0.9 : st->viewLen * 0.9;
      SetCapture(hwnd);
    } else if (!popOpen && hitAt(st, p.x, p.y) && hitAt(st, p.x, p.y)->id == H_TRACK_NAME) {
      // Track names: select now (or on release with a modifier) and maybe drag into a folder
      // selected name: drag moves the selection; unselected name: drag selects a range.
      int t = hitAt(st, p.x, p.y)->idx;
      st->nameRc = hitAt(st, p.x, p.y)->r;
      st->pressedTrack = -1;
      if (shiftDown() || ctrlDown() || st->selTracks.count(t)) {
        st->pressedTrack = t;
        st->drag = st->selTracks.count(t) && !shiftDown() && !ctrlDown() ? 4 : 0;
      } else {
        st->selTracks.clear();
        st->selTracks.insert(t);
        st->anchorTrack = t;
        st->drag = 5;
        st->rangeFromRow = rowAtY(st, p.y);
      }
      if (shiftDown() || ctrlDown()) st->drag = 6; // decided on release
      st->dragFromY = p.y;
      st->dragMouseY = p.y;
      st->dropRow = -1;
      SetCapture(hwnd);
    } else if (!popOpen) {
      if (const ClipHit *c = clipAt(st, p.x, p.y)) {
        // Pressing an unselected event selects it, so it can be dragged right away.
        if (!st->sel.count(c->id) && !shiftDown()) {
          st->sel.clear();
          st->sel.insert(c->id);
        } else st->pressedClip = c->id; // shift-click or click on a selected event: decided on release
        int t = -1;
        st->imp->findClip(c->id, &t);
        st->dragFromPos = posOfTrack(st, t);
        st->drag = 3;
        st->dragFromY = p.y;
        st->dragRows = 0;
        SetCapture(hwnd);
      } else if (const Hit *hl = hitAt(st, p.x, p.y)) {
        if (hl->id == H_LANES) { // empty lane: drag a frame to select events (click alone: playhead)
          st->drag = 7;
          st->mqX0 = st->mqX1 = p.x;
          st->mqY0 = st->mqY1 = p.y;
          st->mqBase = shiftDown() ? st->sel : std::set<int>();
          SetCapture(hwnd);
        }
      }
    }
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  }
  case WM_LBUTTONUP: {
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    int drag = st->drag;
    bool moved = st->dragMoved;
    if (GetCapture() == hwnd) ReleaseCapture();
    st->drag = 0;
    st->dragMoved = false;
    if (drag == 4 || drag == 5 || drag == 6) {
      // A double-click on a name (without moving) renames the track.
      int hitTrack = -1;
      if (const Hit *hh = hitAt(st, p.x, p.y))
        if (hh->id == H_TRACK_NAME) hitTrack = hh->idx;
      unsigned now = GetTickCount();
      if (!moved && hitTrack >= 0 && hitTrack == st->lastNameTrack && now - st->lastNameClick < 450 && !shiftDown() &&
          !ctrlDown()) {
        st->lastNameTrack = -1;
        st->selTracks.clear();
        st->selTracks.insert(hitTrack);
        st->editTrack = hitTrack;
        startEdit(st, 4, st->nameRc, st->imp->session().tracks[(size_t)hitTrack].name);
        st->pressedTrack = -1;
        return 0;
      }
      if (!moved) {
        st->lastNameClick = now;
        st->lastNameTrack = hitTrack;
      }
      if (drag == 4 && moved && st->dropRow >= 0) {
        pushUndo(st);
        dropTracks(st, st->dropRow);
      } else if (drag != 5 && st->pressedTrack >= 0) {
        int t = st->pressedTrack;
        if (shiftDown()) { // Shift: everything from the last clicked track to this one (as shown)
          int a = posOfTrack(st, st->anchorTrack >= 0 ? st->anchorTrack : t), b = posOfTrack(st, t);
          if (a < 0) a = b;
          st->selTracks.clear();
          for (int i = std::min(a, b); i <= std::max(a, b) && i < (int)st->order.size(); i++)
            st->selTracks.insert(st->order[(size_t)i]);
        } else if (ctrlDown()) { // Cmd / Ctrl: add or take away one
          if (st->selTracks.count(t)) st->selTracks.erase(t);
          else st->selTracks.insert(t);
          st->anchorTrack = t;
        } else {
          st->selTracks.clear();
          st->selTracks.insert(t);
          st->anchorTrack = t;
        }
      }
      st->dropRow = -1;
      st->pressedTrack = -1;
      st->tip.clear();
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (drag == 7) {
      st->marquee = false;
      if (!moved) handleClick(st, p.x, p.y, shiftDown());
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (drag == 3) {
      if (moved && st->dragRows) {
        if (freeDelta(st, st->dragRows, nullptr)) pushUndo(st);
        moveSelectionBy(st, st->dragRows); // a taken spot: the next free track, the footer says so
      } else if (st->pressedClip) handleClick(st, p.x, p.y, shiftDown());
      bool keepTip = st->tip.find(" is taken by ") != std::string::npos;
      st->dragRows = 0;
      st->dragBlocked = false;
      if (!keepTip) st->tip.clear();
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    bool onBar = PtInRect(&st->vTrack, p) || PtInRect(&st->hTrack, p);
    if (!drag && !onBar) handleClick(st, p.x, p.y, shiftDown());
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  }
  case WM_MOUSEMOVE: {
    if (st && st->drag == 7) {
      double mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
      if (std::fabs(mx - st->mqX0) + std::fabs(my - st->mqY0) > 5 * st->scale) st->dragMoved = true;
      if (st->dragMoved) {
        st->marquee = true;
        st->mqX1 = mx;
        st->mqY1 = my;
        RECT q = {(LONG)std::min(st->mqX0, mx), (LONG)std::min(st->mqY0, my), (LONG)std::max(st->mqX0, mx),
                  (LONG)std::max(st->mqY0, my)};
        st->sel = st->mqBase;
        for (auto &ch : st->clipHits) {
          RECT x;
          if (IntersectRect(&x, &q, &ch.r)) st->sel.insert(ch.id);
        }
        InvalidateRect(hwnd, NULL, FALSE);
      }
      return 0;
    }
    int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
    if (st->drag == 1) {
      double span = (double)(st->vTrack.bottom - st->vTrack.top) - (double)(st->vThumb.bottom - st->vThumb.top);
      int range = (int)st->rows.size() - kRows;
      if (span > 0 && range > 0) st->scrollRow = (int)std::lround(st->dragValue + (my - st->dragFromY) * range / span);
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (st->drag == 2) {
      double span = (double)(st->hTrack.right - st->hTrack.left) - (double)(st->hThumb.right - st->hThumb.left);
      double range = (st->rangeB - st->rangeA) - st->viewLen;
      if (span > 0 && range > 0) st->viewStart = st->dragValue + (mx - st->dragFromX) * range / span;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (st->drag == 5) { // select every track between the pressed name and here
      double ly = (my - st->oy) / st->scale;
      if (ly < kLT + 4 && st->scrollRow > 0) st->scrollRow--;
      if (ly > kLB - 4 && st->scrollRow + kRows < (int)st->rows.size()) st->scrollRow++;
      int r = rowAtY(st, my);
      if (r < 0) r = ly < kLT ? st->scrollRow : std::min((int)st->rows.size() - 1, st->scrollRow + kRows - 1);
      int a = std::min(st->rangeFromRow, r), b = std::max(st->rangeFromRow, r);
      st->selTracks.clear();
      for (int i = std::max(0, a); i <= b && i < (int)st->rows.size(); i++)
        if (st->rows[(size_t)i].kind == 0) st->selTracks.insert(st->rows[(size_t)i].track);
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (st->drag == 4) {
      if (std::abs(my - st->dragFromY) > (int)std::lround(5 * st->scale)) st->dragMoved = true;
      if (st->dragMoved) {
        st->dragMouseY = my;
        st->dropRow = slotAtY(st, my);
        double ly = (my - st->oy) / st->scale;
        if (ly < kLT + 4 && st->scrollRow > 0) st->scrollRow--; // scroll while dragging
        if (ly > kLB - 4 && st->scrollRow + kRows < (int)st->rows.size()) st->scrollRow++;
        std::string key = dropKey(st, st->dropRow);
        Folder *f = key.empty() ? nullptr : st->imp->session().folder(key);
        st->tip = f ? "Release to put the selected tracks into " + f->name + "."
                    : std::string("Release to put the selected tracks here, outside any folder.");
        InvalidateRect(hwnd, NULL, FALSE);
      }
      return 0;
    }
    if (st->drag == 3) {
      int dy = my - st->dragFromY;
      if (std::abs(dy) > (int)std::lround(5 * st->scale)) st->dragMoved = true;
      if (st->dragMoved) {
        int target = posAtY(st, my);
        st->dragRows = std::max(target, 0) - st->dragFromPos;
        std::string dragTip;
        st->dragEff = freeDelta(st, st->dragRows, &dragTip);
        st->dragBlocked = st->dragRows != 0 && st->dragEff == 0;
        if (!dragTip.empty()) { // "went to" while still dragging: "goes to"
          size_t w = dragTip.find(" went to ");
          if (w != std::string::npos) dragTip.replace(w, 9, " goes to ");
        }
        st->tip = !dragTip.empty()
                      ? dragTip
                      : "Release to move the selected events to this track. Below the last track a new one is added.";
        InvalidateRect(hwnd, NULL, FALSE);
      }
      return 0;
    }
    const Hit *h = hitAt(st, mx, my);
    const std::string tip = h ? h->tip : std::string();
    double lx = (mx - st->ox) / st->scale;
    int hr = (lx >= kL && lx < kL + kHdr && !st->optsOpen) ? rowAtY(st, my) : -1;
    st->mouseLX = (mx - st->ox) / st->scale;
    st->mouseLY = (my - st->oy) / st->scale;

    if (st->tip != tip || hr != st->hoverRow) {
      st->tip = tip;
      st->hoverRow = hr;
      InvalidateRect(hwnd, NULL, FALSE);
    }
    return 0;
  }
  case WM_MOUSEHWHEEL: {
    int delta = (short)HIWORD(wp);
    st->viewStart += st->viewLen * 0.05 * (delta > 0 ? 1 : -1);
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  }
  case WM_RBUTTONUP: { // the event's file / the track: their menus
    if (st && (st->reelAsk || st->embedAsk)) return 0;
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    rightClick(st, p);
    return 0;
  }
  case WM_CONTEXTMENU: { // some systems send this instead (or as well): the same menus, once
    if (st && (st->reelAsk || st->embedAsk)) return 0;
    if (GetTickCount() - st->menuTick < 600) return 0;
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    if (p.x == -1 && p.y == -1) return 0; // from the keyboard: no place to point at
    ScreenToClient(hwnd, &p);
    rightClick(st, p);
    return 0;
  }
  case WM_MOUSEWHEEL: {
    int delta = (short)HIWORD(wp);
    if (st->missingOpen) { // scrolls the list of missing files
      st->missScroll += delta > 0 ? -3 : 3;
      if (st->missScroll < 0) st->missScroll = 0; // the top end is kept when painting
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (st->destTrack >= 0) { // scrolls the track list of the "put on" popover
      st->destScroll += delta > 0 ? -1 : 1;
      if (st->destScroll < 0) st->destScroll = 0;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (altDown()) { // Alt / Option + wheel: zoom around the mouse
      POINT mp = {(short)LOWORD(lp), (short)HIWORD(lp)};
      ScreenToClient(hwnd, &mp);
      zoomBy(st, delta > 0 ? 0.8 : 1.25, (mp.x - st->ox) / st->scale);
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (shiftDown()) st->viewStart -= st->viewLen * 0.1 * (delta > 0 ? 1 : -1);
    else st->scrollRow += delta > 0 ? -1 : 1;
    if (st->scrollRow < 0) st->scrollRow = 0;
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  }
  case WM_COMMAND:
    if (LOWORD(wp) == IDC_TCEDIT) {
      if (HIWORD(wp) == EN_KILLFOCUS) endEdit(st, true);
      return 0;
    }
    if (LOWORD(wp) == IDOK) {
      if (st->editKind) endEdit(st, true); // Return applies what was typed
      return 0;
    }
    if (LOWORD(wp) == IDCANCEL) {
      if (st->editKind) endEdit(st, false); // Esc leaves the field, not the dialog
      else if (st->folderTrack >= 0 || st->palTrack >= 0 || !st->palFolder.empty() || st->destTrack >= 0) {
        st->folderTrack = st->palTrack = st->destTrack = -1;
        st->palFolder.clear();
        InvalidateRect(hwnd, NULL, FALSE);
      } else closeDialog(st, false);
    }
    return 0;
#ifdef _WIN32
  case WM_CTLCOLOREDIT: {
    if (st->editBrush) DeleteObject(st->editBrush);
    bool counter = st->editKind == 1;
    st->editBrush = CreateSolidBrush(counter ? kCounterBg : kPanel);
    SetTextColor((HDC)wp, counter ? kCounterInk : kInk);
    SetBkColor((HDC)wp, counter ? kCounterBg : kPanel);
    return (INT_PTR)st->editBrush;
  }
#endif
  case WM_CLOSE:
    if (st) closeDialog(st, false);
    return 0;
  case WM_DESTROY:
    if (st && st->host && st->host->setSetting) { // remember the size for next time
      RECT wr;
      if (GetWindowRect(hwnd, &wr) && wr.right - wr.left >= 400) {
        st->host->setSetting("winW", std::to_string(wr.right - wr.left));
        st->host->setSetting("winH", std::to_string(std::abs(wr.bottom - wr.top)));
      }
    }
    if (g_open == st) g_open = nullptr;
    KillTimer(hwnd, kPeakTimer);
    KillTimer(hwnd, kUpdTimer);
    KillTimer(hwnd, kBlinkTimer);
    KillTimer(hwnd, kLogTimer);
    if (st) stopPlay(st);
    if (st) embedCancel(st, nullptr); // waits for the file being unpacked; the import uses the AAF next
    if (st) st->peaks.stop();
    if (st) {
      freeFonts(st);
      if (st->editBrush) DeleteObject(st->editBrush);
    }
    if (st && st->modeless) {
      setWindowData(hwnd, nullptr);
      delete st;
    }
    return 0;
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
