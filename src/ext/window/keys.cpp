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
#include "hit_test.h"
#include "import_window.h"
#include "layout.h"
#include "menus.h"
#include "missing_panel.h"
#include "moves.h"
#include "playback.h"
#include "questions.h"
#include "reel_tabs.h"
#include "rows.h"
#include "rules_panel.h"
#include "session_info.h"
#include "start_window.h"
#include "state.h"
#include "text_edit.h"
#include "view.h"

namespace olaaf {

// The modifier keys that are down with a key.
struct Modifiers {
  bool shift, cmd, alt; // cmd: Cmd on macOS, Ctrl on Windows; alt: Option on macOS
  bool none() const { return !shift && !cmd && !alt; }
};

// The up / down and page keys scroll the list of missing files while it is open. Returns false for other keys.
static bool scrollMissing(State *st, int vk) {
  const bool page = vk == VK_PRIOR || vk == VK_NEXT;
  if (!st->missingOpen || (!page && vk != VK_UP && vk != VK_DOWN)) return false;
  const int step = page ? (int)kMissRows - 1 : 1;
  st->missScroll = std::max(0, st->missScroll + (vk == VK_UP || vk == VK_PRIOR ? -step : step));
  return true;
}

// Returns the zoom factor a key stands for: below 1 zooms in, above 1 zooms out, 0 for any other key.
// Why (2026-11-25, 0.7.3, commit a6e4740): R and T first zoomed the other way round (commit fde25ea, 2026-11-24);
// they were swapped to match Pro Tools.
static double zoomFactor(int vk, const Modifiers &mod) {
  bool in = vk == VK_ADD || vk == 0xBB /* VK_OEM_PLUS */;
  bool out = vk == VK_SUBTRACT || vk == 0xBD /* VK_OEM_MINUS */;
#ifndef _WIN32
  in = in || vk == '+' || vk == '=';
  out = out || vk == '-';
#endif
  if (!mod.cmd) { // as in Pro Tools: T zooms in, R zooms out
    in = in || vk == 'T' || vk == 't';
    out = out || vk == 'R' || vk == 'r';
  }
  return in ? 0.5 : out ? 2.0 : 0;
}

// Shift + S: solo for the selected event's track.
static void soloSelected(State *st) {
  int track = -1;
  if (!st->sel.empty() && st->imp->findClip(*st->sel.begin(), &track)) toggleSolo(st, track);
}

// Returns the tracks that V and P act on: the selected ones, by name or by a selected event, else the one under the
// mouse.
static std::set<int> pointedTracks(State *st) {
  const Session &s = st->imp->session();
  std::set<int> tracks = st->selTracks;
  for (size_t t = 0; t < s.tracks.size(); t++)
    for (auto &c : s.tracks[t].clips)
      if (st->sel.count(c.id)) tracks.insert((int)t);
  if (tracks.empty() && st->mouseLX >= kL && st->mouseLX < kTlr && st->mouseLY >= kLT && st->mouseLY < kLB) {
    const int row = st->scrollRow + (int)std::floor((st->mouseLY - kLT) / kRowH);
    if (row < (int)st->rows.size() && st->rows[(size_t)row].kind == RowKind::Track)
      tracks.insert(st->rows[(size_t)row].track);
  }
  return tracks;
}

// V and P: show the volume or the pan automation of the pointed tracks, with Alt / Option of every track. When all of
// them show it already, it is hidden again.
static void toggleAutomationLanes(State *st, bool volume, bool everyTrack) {
  const Session &s = st->imp->session();
  std::set<int> tracks;
  if (!everyTrack) tracks = pointedTracks(st);
  else
    for (size_t t = 0; t < s.tracks.size(); t++) tracks.insert((int)t);
  if (tracks.empty()) {
    st->tip = volume ? "Select a track or point at it, then V shows its volume (Alt / Option + V: every track)."
                     : "Select a track or point at it, then P shows its pan (Alt / Option + P: every track).";
    return;
  }
  const int bit = volume ? 1 : 2;
  std::vector<int *> lanes; // what each of the tracks shows
  bool allShown = true;
  for (int t : tracks)
    if (t >= 0 && t < (int)s.tracks.size()) {
      lanes.push_back(&st->laneShow[laneKey(st, s.tracks[(size_t)t].uid)]);
      allShown = allShown && (*lanes.back() & bit);
    }
  for (int *shown : lanes) *shown = allShown ? (*shown & ~bit) : (*shown | bit);
  st->tip = strprintf("%s %s on %s.", volume ? "Volume (blue)" : "Pan (purple)", allShown ? "hidden" : "shown",
                      everyTrack           ? "every track"
                      : tracks.size() == 1 ? "this track"
                                           : "the selected tracks");
}

// 1 to 9: shows that AAF tab.
static void showTab(State *st, size_t number) {
  const std::vector<int> tabs = shownReels(st);
  if (number <= tabs.size()) switchReel(st, tabs[number - 1]);
  else st->tip = "There's no tab with that number.";
}

// Shows the next (1) or previous (-1) AAF tab, round and round.
static void stepTab(State *st, int dir) {
  const std::vector<int> tabs = shownReels(st);
  const size_t n = tabs.size();
  size_t k = std::find(tabs.begin(), tabs.end(), st->reel) - tabs.begin();
  if (k >= n) k = 0;
  switchReel(st, tabs[(k + (dir > 0 ? 1 : n - 1)) % n]);
}

// Selects every event.
static void selectAll(State *st) {
  st->sel.clear();
  for (auto &tr : st->imp->session().tracks)
    for (auto &c : tr.clips) st->sel.insert(c.id);
}

// The keys that change the selected events: up and down, M, and Delete. Returns false for other keys, and when nothing
// is selected.
static bool editKey(State *st, int vk) {
  if (st->sel.empty()) return false;
  switch (vk) {
  case VK_UP:
  case VK_DOWN: {
    const int delta = vk == VK_UP ? -1 : 1;
    buildRows(st);
    if (freeDelta(st, delta, nullptr)) pushUndo(st); // no undo step when nothing can move
    moveSelectionBy(st, delta);
    return true;
  }
  case 'M':
    pushUndo(st);
    toggleMute(st);
    return true;
  case VK_DELETE:
  case VK_BACK:
    pushUndo(st);
    toggleExcluded(st);
    return true;
  }
  return false;
}

// Does what a key stands for, except Return. Returns false when the key means nothing here.
static bool keyAction(State *st, int vk, const Modifiers &mod) {
  if (scrollMissing(st, vk)) return true;
  if (const double factor = zoomFactor(vk, mod)) {
    zoomBy(st, factor, (kTlx + kTlr) / 2);
    return true;
  }
  const bool tabs = shownReels(st).size() > 1;
  if (vk >= '1' && vk <= '9' && mod.none() && tabs) { // the number row, not the number pad
    showTab(st, (size_t)(vk - '0'));
    return true;
  }

  // Why (2026-11-24, commit d3eefd8): [ and ] switched reels first, but they need Option / AltGr on German keyboards,
  // where OLAAF never sees them. The number keys only switch reels without Option / Alt / Shift.
  if ((vk == VK_LEFT || vk == VK_RIGHT) && mod.shift && tabs) {
    stepTab(st, vk == VK_RIGHT ? 1 : -1);
    return true;
  }

  switch (vk) {
  case VK_TAB: trackStep(st, mod.shift ? -1 : 1); return true;
  case 'H':
  case VK_F1:
    st->helpOpen = !st->helpOpen;
    st->optsOpen = false;
    return true;
  case 'O':
    st->optsOpen = !st->optsOpen;
    st->helpOpen = false;
    return true;

  // Why (2026-11-23, commit f2e73f9): the stereo meter opens on demand (Meter button or G) instead of opening by itself
  // whenever a stereo event plays.
  case 'G': st->gonioOpen = !st->gonioOpen; return true;

  // Why (2026-11-24, commits 3042edb and 8bd83b0): Space played the selected event for a short while; the same day it
  // went back to the timeline, with Shift + Space for the selected event. Since 2026-11-25 (commit 3775787) P shows the
  // pan automation instead of playing.
  case VK_SPACE:
    if (st->playClip || st->playTL) stopPlay(st);
    else if (mod.shift) togglePlay(st);
    else toggleTimeline(st);
    return true;
  case 'S':
    if (!mod.shift) break;
    soloSelected(st);
    return true;
  case 'V':
  case 'P':
    if (mod.cmd) break;
    toggleAutomationLanes(st, vk == 'V', mod.alt);
    return true;
  case 'A':
    if (mod.cmd) selectAll(st);
    else {
      bool &on = st->opt->showAutomation;
      on = !on;
      st->tip = on ? "Volume (blue) and pan (purple) automation on every track." : "Automation hidden.";
    }
    return true;
  case 'F':
    if (mod.shift && !mod.cmd) revealSelected(st);
    else fitView(st);
    return true;
  case 'C':
    if (mod.none()) combineSelected(st);
    else if (mod.shift && !mod.cmd) copySelectedPath(st);
    else break;
    return true;
  case 'Z':
    if (mod.cmd) undoRedo(st, !mod.shift);
    else zoomToSelection(st);
    return true;
  case 'Y':
    if (!mod.cmd) break;
    undoRedo(st, false);
    return true;
  }
  return editKey(st, vk);
}

// Keys for the open dialog: + and - zoom; arrows, M and Delete act on the selected events, and more (see the help
// window). Returns true when the key was used. Return imports, so the window may be closed after this.
bool handleKey(State *st, int vk) {
  if (!st || st->editing()) return false;
  if (vk == VK_RETURN) {
    closeDialog(st, true);
    return true;
  }
  if (!keyAction(st, vk, {shiftDown(), ctrlDown(), altDown()})) return false;
  st->repaint();
  return true;
}

// Tab while the words of a sorting rule are being typed: keeps them and goes on to the next (1) or previous (-1) rule.
static void stepRuleWords(State *st, int dir) {
  const int rule = atoi(st->editKey.c_str()) + dir;
  endEdit(st, true);
  UpdateWindow(st->hwnd); // painted now: the text field goes where the words are drawn
  for (auto &hit : st->hits)
    if (hit.id == H_RULE_WORDS && hit.idx == rule) {
      editRule(st, EditKind::RuleWords, hit.r, rule);
      return;
    }
}

// A key press while something is being typed: Return applies it, Esc cancels it, Tab goes on to the next track name or
// rule. Returns true when the key was used; the text field gets all others.
static bool typingKey(State *st, WPARAM vk) {
  const int dir = shiftDown() ? -1 : 1;
  if (vk == VK_RETURN || vk == VK_ESCAPE) endEdit(st, vk == VK_RETURN);
  else if (vk == VK_TAB && st->editKind == EditKind::TrackName) trackStep(st, dir);
  else if (vk == VK_TAB && st->editKind == EditKind::RuleWords) stepRuleWords(st, dir);
  else return false;
  return true;
}

// A key press while a question is open. About the reels, Return and Esc take the suggested answer; about embedded
// audio, Return loads the waveforms and Esc shows the items only. Other keys do nothing.
static void questionKey(State *st, WPARAM vk) {
  if (vk != VK_RETURN && vk != VK_ESCAPE) return;
  if (st->reelAsk) reelAnswer(st, st->reelAskRelated);
  else embedAnswer(st, vk == VK_RETURN);
  st->repaint();
}

// REAPER hands every key press to registered extensions first; otherwise its own shortcuts, like M, would take them.
// Returns 1 when the dialog used the key, -1 to let the window have it, and 0 when it is not ours.
int dialogTranslateKey(MSG *msg) {
  if (!msg) return 0;
  const HWND start = startWindowHwnd();
  if (start && (msg->hwnd == start || IsChild(start, msg->hwnd)))
    return -1; // the start window takes its keys itself (Return, Esc), not REAPER
  State *st = openImportState();
  if (!st || !st->hwnd) return 0;
  if (msg->hwnd != st->hwnd && !IsChild(st->hwnd, msg->hwnd)) return 0;
  const bool down = msg->message == WM_KEYDOWN;
  if (st->editing()) return down && typingKey(st, msg->wParam) ? 1 : -1;
  if (down && (st->reelAsk || st->embedAsk)) {
    questionKey(st, msg->wParam);
    return 1;
  }
  if (down && msg->wParam == VK_ESCAPE) { // closes what is open first, then the window
    if (st->panelOpen() || st->logOpen || st->popoverOpen()) {
      st->closePanels();
      st->logOpen = false;
      st->closePopovers();
      st->repaint();
    } else SendMessage(st->hwnd, WM_COMMAND, IDCANCEL, 0);
    return 1;
  }

  // Alt / Option + V or P arrive as system keys on Windows.
  const bool altVP = msg->message == WM_SYSKEYDOWN && (msg->wParam == 'V' || msg->wParam == 'P');
  if ((down || altVP) && handleKey(st, (int)msg->wParam)) return 1;
  return down || msg->message == WM_CHAR || msg->message == WM_KEYUP ? -1 : 0;
}

} // namespace olaaf
