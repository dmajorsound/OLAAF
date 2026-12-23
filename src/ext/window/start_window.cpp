// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The start window. Shown when OLAAF opens: what it does in three steps, which file type, the AAFs opened before and
// one button to choose the file. It uses the same State and drawing helpers as the import window, at its own layout
// size.

#include "start_window.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../native_window.h"
#include "../logo.h"
#include "../theme.h"
#include "../update.h"
#include "brand.h"
#include "colors.h"
#include "error_log_panel.h"
#include "gfx.h"
#include "hit_test.h"
#include "layout.h"
#include "session_info.h"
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

const double SW = 760, SH = 540;

// Works out the start window's zoom and centered origin for its size, and makes new fonts when the scale changed.
void relayoutStart(State *st) {
  RECT cr;
  GetClientRect(st->hwnd, &cr);
  double zoom = std::max(0.5, std::min(cr.right / (SW * st->base), cr.bottom / (SH * st->base)));
  double scale = st->base * zoom;
  st->ox = std::max(0.0, std::floor((cr.right - SW * scale) / 2));
  st->oy = std::max(0.0, std::floor((cr.bottom - SH * scale) / 2));
  if (std::fabs(scale - st->scale) > 1e-6 || !st->fBody) {
    st->scale = scale;
    freeFonts(st);
    makeFonts(st);
  }
}

// Paints the start window: the brand, the three steps, the recent AAFs, the button and the footer.
void paintStart(State *st, HDC dc) {
  Gfx g{dc, st->scale, st->ox, st->oy};
  st->hits.clear();
  RECT cr;
  GetClientRect(st->hwnd, &cr);
  {
    HBRUSH br = CreateSolidBrush(kFace);
    FillRect(dc, &cr, br);
    DeleteObject(br);
  }
  const double L = 32, R = SW - 32, colR = 484;

  // Top: the OLAAF mark, and dmajorsound on the right.
  g.fill(0, kTopH - 1, SW, kTopH, kLine);
  { // a click on the OLAAF logo: System / Dark / Light, as in the import window
    double mid = kTopH / 2, wordR = brandRight(st, g);
    if (st->themeMenu) g.rbox(10, mid - 21, wordR + 6, mid + 21, 8, kBlue, kBlueSoft);
    addHit(st, 10, mid - 21, wordR + 6, mid + 21, H_THEME, 0, "The look: System, Dark or Light.");
  }
  paintBrand(st, g, kTopH / 2);
  { // dmajorsound on the right, and left of it the error log note while the log has entries
    int dl = drawDmajorLogo(g.dc, g.X(R), g.Y(kTopH / 2), g.S(16), kMute, kMute, st->fSmall);
    paintLogNote(st, g, (dl - st->ox) / st->scale - 20, kTopH / 2);
  }

  // The headline, with a paper plane coming in to land.
  g.text(st->fHero, kInk, "Prepare for landing", L, 86, R, 124, DT_LEFT);
  double px = L + g.width(st->fHero, "Prepare for landing") + 16;
  g.polyAA({{px + 40, 120}, {px, 98}, {px + 18, 99}}, kBlue);
  g.polyAA({{px + 40, 120}, {px + 18, 99}, {px + 17, 84}}, theme().blueLine);
  g.fill(px - 2, 123, px + 54, 125, kLine); // the runway
  bool cut = false;
  double y = 130;
  for (auto &ln :
       fitLines(g, st->fBody,
                "Bring an edit from the picture department into REAPER: its tracks, clips, fades and levels, "
                "at the right timecode.",
                R - L, 2, &cut)) {
    g.text(st->fBody, kMute, ln, L, y, R, y + 19, DT_LEFT);
    y += 19;
  }

  // Three steps
  struct Step {
    const char *title, *text;
  };
  static const Step steps[3] = {
      {"Choose the file", "The AAF the editor sent you. Several reels? Choose them all at once."},
      {"Look it over", "Tracks, timecode and missing audio. Nothing changes until you import."},
      {"Land in REAPER", "OLAAF builds the tracks in the project you have open."}};
  y = 190;
  for (int i = 0; i < 3; i++) {
    g.rfill(L, y, L + 26, y + 26, 13, kBlue);
    g.text(st->fBold, kWhiteFixed, strprintf("%d", i + 1), L, y, L + 26, y + 26, DT_CENTER);
    g.text(st->fBold, kInk, steps[i].title, L + 40, y + 2, colR - 32, y + 22, DT_LEFT);
    double ty = y + 24;
    for (auto &ln : fitLines(g, st->fSmall, steps[i].text, colR - 32 - (L + 40), 2, &cut)) {
      g.text(st->fSmall, kMute, ln, L + 40, ty, colR - 32, ty + 17, DT_LEFT);
      ty += 17;
    }
    y += 62;
  }

  // The file type
  g.text(st->fSmall, kMute, "What did you get?", L, 382, colR - 32, 400, DT_LEFT);
  struct Fmt {
    const char *name, *from;
    bool ready;
  };
  static const Fmt fmts[2] = {{"AAF", "from Avid, Premiere, Resolve, Pro Tools, Nuendo, Logic", true},
                              {"DAWproject", "from Cubase, Bitwig, Studio One \xc2\xb7 coming soon", false}};
  for (int i = 0; i < 2; i++) {
    double ry = 404 + i * 36;
    bool on = i == 0;
    if (on) g.rbox(L - 8, ry, colR - 24, ry + 32, 8, theme().blueLine, kBlueSoft);
    double cx = L + 8, cy = ry + 16;
    if (on) {
      g.rfill(cx - 8, cy - 8, cx + 8, cy + 8, 8, kBlue);
      g.rfill(cx - 3, cy - 3, cx + 3, cy + 3, 3, kWhiteFixed);
    } else g.rbox(cx - 8, cy - 8, cx + 8, cy + 8, 8, kLine, kPanel);
    double nx = L + 26, nw = g.width(st->fBold, fmts[i].name);
    g.text(st->fBold, fmts[i].ready ? kInk : kMute, fmts[i].name, nx, ry, nx + nw + 4, ry + 32, DT_LEFT);
    std::vector<std::string> fl = fitLines(g, st->fSmall, fmts[i].from, colR - 32 - (nx + nw + 10), 1, &cut);
    g.text(st->fSmall, kMute, fl.empty() ? "" : fl[0], nx + nw + 10, ry, colR - 32, ry + 32, DT_LEFT);
    addHit(st, L - 8, ry, colR - 24, ry + 32, fmts[i].ready ? H_START_FMT : H_NONE, i,
           fmts[i].ready ? "AAF: the usual way to hand an edit to sound. Most picture editors can export it."
                         : "DAWproject files can't be opened yet. Ask for an AAF in the meantime.");
  }

  // The AAFs opened before.
  g.fill(colR - 8, 190, colR - 7, 470, kLine);
  g.text(st->fSmall, kMute, "Opened before", colR + 12, 186, R, 204, DT_LEFT);
  const StartData *sd = st->start;
  if (!sd || sd->recent.empty()) {
    double ey = 210;
    for (auto &ln : fitLines(g, st->fSmall, "The AAFs you open show up here, so the next landing is one click away.",
                             R - colR - 12, 3, &cut)) {
      g.text(st->fSmall, kMute, ln, colR + 12, ey, R, ey + 17, DT_LEFT);
      ey += 17;
    }
  } else
    for (size_t i = 0; i < sd->recent.size() && i < 6; i++) {
      double ry = 210 + i * 44;
      const std::string &path = sd->recent[i];
      bool there = fileExists(path);
      bool hov = st->startHover == (int)i;
      if (hov && there) g.rfill(colR + 4, ry, R + 4, ry + 40, 8, kBlueSoft);
      std::vector<std::string> nl = fitLines(g, st->fBody, baseName(path), R - colR - 16, 1, &cut);
      g.text(st->fBody, there ? kInk : kMute, nl.empty() ? "" : nl[0], colR + 12, ry + 3, R, ry + 22, DT_LEFT);
      std::string where =
          there ? shortPath(dirName(path), 60) : std::string("Not found: ") + shortPath(dirName(path), 48);
      std::vector<std::string> wl = fitLines(g, st->fTiny, where, R - colR - 16, 1, &cut);
      g.text(st->fTiny, there ? kMute : kRed, wl.empty() ? "" : wl[0], colR + 12, ry + 22, R, ry + 38, DT_LEFT);
      if (there) addHit(st, colR + 4, ry, R + 4, ry + 40, H_START_RECENT, (int)i, "Open this AAF again.");
      else
        addHit(st, colR + 4, ry, R + 4, ry + 40, H_NONE, (int)i,
               "This AAF isn't where it was. Choose it with the button below.");
    }

  // Bottom: a hint, Cancel and the one main button.
  g.fill(0, SH - 60, SW, SH - 59, kLine);
  double bt = SH - 46, bb = SH - 14;
  const char *pl = "Choose AAF\xe2\x80\xa6";
  double pw = std::max(150.0, g.width(st->fBold, pl) + 40);
  button(st, g, R - pw, bt, R, bb, pl, H_START_PICK, 0, "Opens the file chooser (Return).", true);
  double cw = g.width(st->fBody, "Cancel") + 24;
  g.text(st->fBody, kMute, "Cancel", R - pw - 8 - cw, bt, R - pw - 8, bb, DT_CENTER);
  addHit(st, R - pw - 8 - cw, bt, R - pw - 8, bb, H_START_CANCEL, 0, "Close OLAAF (Esc).");
  double hintR = R - pw - 16 - cw;
  { // a newer OLAAF: right before Cancel, like in the import window's footer
    double nl = paintUpdateNote(st, g, hintR, bt, bb);
    if (nl < hintR) hintR = nl - 16;
  }
  const std::string hint = !st->tip.empty() ? st->tip : "Return opens the file chooser, Esc closes this window.";
  std::vector<std::string> hl = fitLines(g, st->fSmall, hint, hintR - L, 2, &cut);
  double hy = (bt + bb) / 2 - hl.size() * 8.5;
  for (auto &ln : hl) {
    g.text(st->fSmall, st->tip.empty() ? kMute : kInk, ln, L, hy, hintR, hy + 17, DT_LEFT);
    hy += 17;
  }
  if (st->themeMenu) paintThemeMenu(st, g); // over everything
  if (st->logOpen) paintLogPopover(st, g, SW - 8);
}

// Shows the file chooser; when AAFs were picked, the start window closes with them.
static void startPick(State *st) {
  if (!st->start || !st->start->pick) return;
  std::vector<std::string> files = st->start->pick(st->hwnd);
  if (files.empty()) return; // cancelled: the start window stays
  st->start->result = files;
  EndDialog(st->hwnd, 1);
}

// The start window's procedure: setup, painting, hover, clicks, keys (Return picks, Esc closes) and timers.
static INT_PTR CALLBACK startProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  State *st = (State *)windowData(hwnd);
  if (!st && msg != WM_INITDIALOG) return 0;
  switch (msg) {
  case WM_INITDIALOG: {
    st = (State *)lp;
    setWindowData(hwnd, st);
    st->hwnd = hwnd;
    st->base = st->scale = monitorScale(hwnd);
    fitWindow(hwnd, SW, SH, st->base);
    olSetText(hwnd, "OLAAF \xe2\x80\x93 AAF Import for Reaper");
    g_startHwnd = hwnd;
    relayoutStart(st);
    SetTimer(hwnd, kUpdTimer, 1000, NULL); // is there a newer OLAAF?
    SetTimer(hwnd, kLogTimer, 700, NULL);  // new entries in the error log, and its blinking dot
    SetFocus(hwnd);
    return 0;
  }
  case WM_TIMER:
    if (wp == kUpdTimer) {
      std::string tag, url;
      int u = updateCheckState(&tag, &url);
      if (u == 1) {
        st->updTag = tag;
        st->updUrl = url;
        SetTimer(hwnd, kBlinkTimer, 700, NULL);
        InvalidateRect(hwnd, NULL, FALSE);
      }
      if (u != 0 || ++st->updPolls > 20) KillTimer(hwnd, kUpdTimer);
    } else if (wp == kDlTimer) updatePoll(st);
    else if (wp == kBlinkTimer) {
      st->blinkOn = !st->blinkOn;
      InvalidateRect(hwnd, NULL, FALSE);
    } else if (wp == kLogTimer) logTick(st);
    return 0;
  case WM_ERASEBKGND: return 1;
  case WM_SIZE:
    relayoutStart(st);
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  case WM_GETMINMAXINFO: {
    MINMAXINFO *mm = (MINMAXINFO *)lp;
    mm->ptMinTrackSize.x = (LONG)(SW * st->base * 0.7);
    mm->ptMinTrackSize.y = (LONG)(SH * st->base * 0.7);
    return 0;
  }
  case WM_PAINT: paintWindow(hwnd, [st](HDC dc) { paintStart(st, dc); }); return 0;
  case WM_MOUSEMOVE: {
    const Hit *h = hitAt(st, (short)LOWORD(lp), (short)HIWORD(lp));
    const std::string tip = h ? h->tip : std::string();
    int hov = h && h->id == H_START_RECENT ? h->idx : -1;
    if (tip != st->tip || hov != st->startHover) {
      st->tip = tip;
      st->startHover = hov;
      InvalidateRect(hwnd, NULL, FALSE);
    }
    return 0;
  }
  case WM_RBUTTONUP: // the update note's menu
  case WM_CONTEXTMENU: {
    if (GetTickCount() - st->menuTick < 600) return 0;
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    if (msg == WM_CONTEXTMENU) {
      if (p.x == -1 && p.y == -1) return 0;
      ScreenToClient(hwnd, &p);
    }
    const Hit *h = hitAt(st, p.x, p.y);
    if (h && h->id == H_UPDATE) {
      ClientToScreen(hwnd, &p);
      updateMenu(st, p);
    }
    return 0;
  }
  case WM_LBUTTONUP: {
    const Hit *h = hitAt(st, (short)LOWORD(lp), (short)HIWORD(lp));
    if (st->themeMenu && (!h || (h->id != H_THEME && h->id != H_THEME_BG && h->id != H_THEME_PICK))) {
      st->themeMenu = false; // a click elsewhere closes the look menu first
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (st->logOpen && (!h || h->id < H_LOG || h->id > H_LOG_CLOSE)) {
      st->logOpen = false; // a click elsewhere closes the error log first
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (!h) return 0;
    if (logClick(st, h->id)) return 0;
    if (h->id == H_THEME || h->id == H_THEME_PICK) {
      if (h->id == H_THEME) st->themeMenu = !st->themeMenu;
      else pickTheme(st, h->idx);
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    }
    if (h->id == H_START_PICK) startPick(st);
    else if (h->id == H_UPDATE) updateClick(st);
    else if (h->id == H_START_CANCEL) EndDialog(hwnd, 0);
    else if (h->id == H_START_RECENT && st->start && h->idx >= 0 && h->idx < (int)st->start->recent.size()) {
      st->start->result = {st->start->recent[(size_t)h->idx]};
      EndDialog(hwnd, 1);
    }
    return 0;
  }
#ifdef _WIN32
  case WM_GETDLGCODE: SetWindowLongPtr(hwnd, DWLP_MSGRESULT, DLGC_WANTALLKEYS); return TRUE;
#endif
  case WM_KEYDOWN:
    if (wp == VK_RETURN) {
      startPick(st);
      return 1;
    }
    if (wp == VK_ESCAPE) {
      if (st->themeMenu || st->logOpen) { // Esc closes the look menu or the error log first
        st->themeMenu = st->logOpen = false;
        InvalidateRect(hwnd, NULL, FALSE);
      } else EndDialog(hwnd, 0);
      return 1;
    }
    return 0;
  case WM_COMMAND:
    if (LOWORD(wp) == IDOK) startPick(st);
    else if (LOWORD(wp) == IDCANCEL) EndDialog(hwnd, 0);
    return 0;
  case WM_CLOSE: EndDialog(hwnd, 0); return 0;
  case WM_DESTROY:
    KillTimer(hwnd, kUpdTimer);
    KillTimer(hwnd, kBlinkTimer);
    KillTimer(hwnd, kLogTimer);
    if (g_startHwnd == hwnd) g_startHwnd = nullptr;
    freeFonts(st);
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
