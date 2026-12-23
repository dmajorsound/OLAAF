// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The keyboard: what every key does in the import window, and the hook that takes the keys before REAPER does.

#include "keys.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "edits.h"
#include "embedded_audio.h"
#include "import_window.h"
#include "layout.h"
#include "menus.h"
#include "missing_panel.h"
#include "moves.h"
#include "playback.h"
#include "questions.h"
#include "reel_tabs.h"
#include "rows.h"
#include "session_info.h"
#include "start_window.h"
#include "state.h"
#include "text_edit.h"
#include "view.h"

namespace olaaf {

// Keys for the open dialog: + and - zoom; arrows, M and Delete act on the selected events, and more (see the help
// window). Returns true when the key was used.
bool handleKey(State *st, int vk) {
  if (!st || st->editKind) return false;
  if (vk == VK_TAB) { // the next / previous track
    trackStep(st, (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
    return true;
  }
  if (st->missingOpen && (vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR || vk == VK_NEXT)) { // the missing files list
    int step = (vk == VK_PRIOR || vk == VK_NEXT) ? (int)kMissRows - 1 : 1;
    st->missScroll = std::max(0, st->missScroll + ((vk == VK_UP || vk == VK_PRIOR) ? -step : step));
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  bool in = vk == VK_ADD || vk == 0xBB /* VK_OEM_PLUS */;
  bool out = vk == VK_SUBTRACT || vk == 0xBD /* VK_OEM_MINUS */;
#ifndef _WIN32
  in = in || vk == '+' || vk == '=';
  out = out || vk == '-';
#endif
  // Why (2026-11-25, 0.7.3, commit a6e4740): R and T first zoomed the other way round (commit fde25ea, 2026-11-24);
  // they were swapped to match Pro Tools.
  if (!(GetAsyncKeyState(VK_CONTROL) & 0x8000)) { // as in Pro Tools: T zooms in, R zooms out
    in = in || vk == 'T' || vk == 't';
    out = out || vk == 'R' || vk == 'r';
  }
  if (in || out) {
    zoomBy(st, in ? 0.5 : 2.0, (kTlx + kTlr) / 2);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == 'H' || vk == VK_F1) {
    st->helpOpen = !st->helpOpen;
    st->optsOpen = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == 'O') {
    st->optsOpen = !st->optsOpen;
    st->helpOpen = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == 'Z' &&
      !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) { // Z: the selected events fill the view, playhead at the start
    zoomToSelection(st);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if ((vk == 'F' || vk == 'C') && (GetAsyncKeyState(VK_SHIFT) & 0x8000) && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
    if (vk == 'F') revealSelected(st);
    else copySelectedPath(st);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == 'F') {
    double a, b;
    sessionRange(st->imp->session(), &a, &b);
    st->viewStart = a - (b - a) * 0.02;
    st->viewLen = (b - a) * 1.04;
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == 'S' && (GetAsyncKeyState(VK_SHIFT) & 0x8000)) { // Shift + S: solo the selected event's track
    int ti = -1;
    if (!st->sel.empty() && st->imp->findClip(*st->sel.begin(), &ti) && ti >= 0) {
      int uid = st->imp->session().tracks[(size_t)ti].uid;
      bool was = st->solo.count(uid) > 0; // one track at a time
      st->solo.clear();
      if (!was) st->solo.insert(uid);
      if (st->playTL) {
        double at = st->playhead;
        stopPlay(st);
        st->playhead = at;
        toggleTimeline(st);
      }
      InvalidateRect(st->hwnd, NULL, FALSE);
    }
    return true;
  }
  // Why (2026-11-23, commit f2e73f9): the stereo meter opens on demand (Meter button or G) instead of opening by itself
  // whenever a stereo event plays.
  if (vk == 'G') { // the stereo meter
    st->gonioOpen = !st->gonioOpen;
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == 'C' && !(GetAsyncKeyState(VK_CONTROL) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000) &&
      !(GetAsyncKeyState(VK_SHIFT) & 0x8000)) {
    combineSelected(st);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == 'A' && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) { // A: volume and pan on every track
    bool &on = st->opt->showAutomation;
    on = !on;
    st->tip = on ? "Volume (blue) and pan (purple) automation on every track." : "Automation hidden.";
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if ((vk == 'V' || vk == 'P') && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
    // V: volume, P: pan of the selected tracks (by name or by a selected event), else of the track under the mouse.
    // Alt / Option + V or P: of every track. Pressed again: hidden again.
    Session &s = st->imp->session();
    bool all = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    std::set<int> idx;
    if (all)
      for (size_t t = 0; t < s.tracks.size(); t++) idx.insert((int)t);
    else {
      idx = st->selTracks;
      for (size_t t = 0; t < s.tracks.size(); t++)
        for (auto &c : s.tracks[t].clips)
          if (st->sel.count(c.id)) idx.insert((int)t);
      if (idx.empty() && st->mouseLX >= kL && st->mouseLX < kTlr && st->mouseLY >= kLT && st->mouseLY < kLB) {
        int ri = st->scrollRow + (int)std::floor((st->mouseLY - kLT) / kRowH);
        if (ri >= 0 && ri < (int)st->rows.size() && st->rows[(size_t)ri].kind == 0)
          idx.insert(st->rows[(size_t)ri].track);
      }
    }
    int bit = vk == 'V' ? 1 : 2;
    if (idx.empty()) {
      st->tip = vk == 'V' ? "Select a track or point at it, then V shows its volume (Alt / Option + V: every track)."
                          : "Select a track or point at it, then P shows its pan (Alt / Option + P: every track).";
    } else {
      bool allOn = true;
      for (int t : idx)
        if (t >= 0 && t < (int)s.tracks.size() && !(st->laneShow[laneKey(st, s.tracks[(size_t)t].uid)] & bit))
          allOn = false;
      for (int t : idx)
        if (t >= 0 && t < (int)s.tracks.size()) {
          int &m = st->laneShow[laneKey(st, s.tracks[(size_t)t].uid)];
          m = allOn ? (m & ~bit) : (m | bit);
        }
      const char *what = vk == 'V' ? "Volume (blue)" : "Pan (purple)";
      st->tip = strprintf("%s %s on %s.", what, allOn ? "hidden" : "shown",
                          all               ? "every track"
                          : idx.size() == 1 ? "this track"
                                            : "the selected tracks");
    }
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }

  // 1-9 on the number row (not the number pad): show that reel.
  if (vk >= '1' && vk <= '9' && !(GetAsyncKeyState(VK_CONTROL) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000) &&
      !(GetAsyncKeyState(VK_SHIFT) & 0x8000) && shownReels(st).size() > 1) {
    std::vector<int> sh = shownReels(st);
    size_t r = (size_t)(vk - '1');
    if (r < sh.size()) switchReel(st, sh[r]);
    else st->tip = "There's no tab with that number.";
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }

  // Shift + left / right: previous / next reel (the same on every keyboard layout).
  // Why (2026-11-24, commit d3eefd8): [ and ] switched reels first, but they need Option / AltGr on German keyboards,
  // where OLAAF never sees them. The number keys only switch reels without Option / Alt / Shift.
  const bool shiftKey = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
  const bool prevReel = shiftKey && vk == VK_LEFT, nextReel = shiftKey && vk == VK_RIGHT;
  if ((prevReel || nextReel) && shownReels(st).size() > 1) {
    std::vector<int> sh = shownReels(st);
    size_t k = std::find(sh.begin(), sh.end(), st->reel) - sh.begin();
    if (k >= sh.size()) k = 0;
    switchReel(st, sh[(k + (nextReel ? 1 : sh.size() - 1)) % sh.size()]);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (vk == VK_RETURN) {
    st->opt->tcOffset = tcOffset(st);
    closeDialog(st, true);
    return true;
  }
  // Why (2026-11-24, commits 3042edb and 8bd83b0): Space played the selected event for a short while; the same day it
  // went back to the timeline, with Shift + Space for the selected event. Since 2026-11-25 (commit 3775787) P shows the pan
  // automation instead of playing.
  if (vk == VK_SPACE) { // Space: the timeline; Shift + Space: the selected event
    bool event = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    if (st->playClip || st->playTL) stopPlay(st);
    else if (event) togglePlay(st);
    else toggleTimeline(st);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  bool cmd = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0; // Cmd on the Mac, Ctrl on Windows
  bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
  if (cmd && (vk == 'Z' || vk == 'Y')) {
    undoRedo(st, vk == 'Z' && !shift);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (cmd && vk == 'A') { // select every event (that is not removed)
    st->sel.clear();
    for (auto &tr : st->imp->session().tracks)
      for (auto &c : tr.clips) st->sel.insert(c.id);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return true;
  }
  if (st->sel.empty()) return false;
  buildRows(st);
  bool blockedMove = (vk == VK_UP || vk == VK_DOWN) && !freeDelta(st, vk == VK_UP ? -1 : 1, nullptr);
  if ((vk == VK_UP || vk == VK_DOWN || vk == 'M' || vk == 'm' || vk == VK_DELETE || vk == VK_BACK) && !blockedMove)
    pushUndo(st);
  if (vk == VK_UP) moveSelectionBy(st, -1);
  else if (vk == VK_DOWN) moveSelectionBy(st, 1);
  else if (vk == 'M' || vk == 'm') toggleMute(st);
  else if (vk == VK_DELETE || vk == VK_BACK) toggleExcluded(st);
  else return false;
  InvalidateRect(st->hwnd, NULL, FALSE);
  return true;
}

// REAPER hands every key press to registered extensions first; otherwise its own shortcuts, like M, would take them.
// Returns 1 when the dialog used the key, -1 to let the window have it, and 0 when it is not ours.
int dialogTranslateKey(MSG *msg) {
  const HWND start = startWindowHwnd();
  if (start && msg && (msg->hwnd == start || IsChild(start, msg->hwnd)))
    return -1; // the start window takes its keys itself (Return, Esc), not REAPER
  State *st = openImportState();
  if (!st || !st->hwnd || !msg) return 0;
  if (msg->hwnd != st->hwnd && !IsChild(st->hwnd, msg->hwnd)) return 0;
  if (st->editKind) { // typing in a field: Return applies, Esc cancels, Tab goes on to the next track name
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_TAB && st->editKind == 4) {
      trackStep(st, (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
      return 1;
    }
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_TAB && st->editKind == 5) { // the next folder's words
      int i = atoi(st->editKey.c_str()) + ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
      endEdit(st, true);
      UpdateWindow(st->hwnd);
      for (auto &hh : st->hits)
        if (hh.id == H_RULE_WORDS && hh.idx == i) {
          std::vector<SortRule> rules = sortRules();
          std::string v;
          for (size_t k = 0; k < rules[(size_t)i].words.size(); k++) v += (k ? ", " : "") + rules[(size_t)i].words[k];
          startEdit(st, 5, hh.r, v, std::to_string(i));
          break;
        }
      return 1;
    }
    if (msg->message == WM_KEYDOWN && (msg->wParam == VK_RETURN || msg->wParam == VK_ESCAPE)) {
      endEdit(st, msg->wParam == VK_RETURN);
      return 1;
    }
    return -1;
  }
  if (!st->reelAsk && st->embedAsk && msg->message == WM_KEYDOWN) { // Return: load waveforms, Esc: items only
    if (msg->wParam == VK_RETURN || msg->wParam == VK_ESCAPE) {
      embedAnswer(st, msg->wParam == VK_RETURN);
      InvalidateRect(st->hwnd, NULL, FALSE);
    }
    return 1;
  }
  if (st->reelAsk && msg->message == WM_KEYDOWN) { // the reel question: Return / Esc take the suggested answer
    if (msg->wParam == VK_RETURN || msg->wParam == VK_ESCAPE) {
      reelAnswer(st, st->reelAskRelated);
      InvalidateRect(st->hwnd, NULL, FALSE);
    }
    return 1;
  }
  if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
    if (st->helpOpen || st->optsOpen || st->missingOpen || st->rulesOpen || st->themeMenu || st->logOpen ||
        st->folderTrack >= 0 || st->destTrack >= 0 || st->palTrack >= 0 || !st->palFolder.empty()) {
      st->optsOpen = st->helpOpen = st->missingOpen = st->rulesOpen = st->themeMenu = st->logOpen =
          false; // Esc closes an open panel first
      st->folderTrack = st->destTrack = st->palTrack = -1;
      st->palFolder.clear();
      InvalidateRect(st->hwnd, NULL, FALSE);
      return 1;
    }
    SendMessage(st->hwnd, WM_COMMAND, IDCANCEL, 0);
    return 1;
  }

  // Alt / Option + V or P arrive as system keys on Windows.
  bool altVP = msg->message == WM_SYSKEYDOWN && (msg->wParam == 'V' || msg->wParam == 'P');
  if ((msg->message == WM_KEYDOWN || altVP) && handleKey(st, (int)msg->wParam)) return 1;
  if (msg->message == WM_KEYDOWN || msg->message == WM_CHAR || msg->message == WM_KEYUP) return -1;
  return 0;
}

} // namespace olaaf
