// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Switching between the AAF tabs, and putting back the choices of the last import.

#include "reel_tabs.h"

#include <cmath>
#include <string>
#include <utility>

#include "../../core/choices.h"
#include "../dialog.h"
#include "embedded_audio.h"
#include "layout.h"
#include "playback.h"
#include "rows.h"
#include "session_info.h"
#include "state.h"
#include "text_edit.h"

namespace olaaf {

// The options every reel shares (not where it lands, its .L / .R setting or its picture).
void copyShared(const ImportOptions &from, ImportOptions &to) {
  ImportOptions keep = to;
  to = from;
  to.tcOffset = keep.tcOffset;
  to.mergeStereo = keep.mergeStereo;
  to.video = keep.video;
  to.read = keep.read;
}

// A reel shown for the first time: its whole edit in view, its last choices back.
static void initReelView(State *st) {
  restoreChoices(st);
  double a, b;
  sessionRange(st->imp->session(), &a, &b);
  st->viewStart = a - (b - a) * 0.02;
  st->viewLen = (b - a) * 1.04;
  st->tcAbs = std::fabs(st->opt->tcOffset);
  st->tcMinus = st->opt->tcOffset < 0;
  st->scrollRow = 0;
  st->playhead = -1;
  st->sel.clear();
  st->solo.clear();
  st->undo.clear();
  st->redo.clear();
  st->edited = false;
  st->freshNow = false;
}

// Shows another AAF's tab: keeps the shown one's view, undo steps and options, then shows the other one as it was
// left (or fresh the first time).
void switchReel(State *st, int to) {
  int n = reelCount(st);
  if (to < 0 || to >= n || to == st->reel || reelHidden(st, to)) return;
  Importer *imp;
  ImportOptions *opt;
  if (!st->host || !st->host->reelAt || !st->host->reelAt(to, &imp, &opt)) return;
  stopPlay(st);
  if (st->editKind) endEdit(st, true);
  st->optsOpen = st->helpOpen = st->missingOpen = st->rulesOpen = st->themeMenu = false;
  st->palTrack = st->folderTrack = st->destTrack = -1;
  st->palFolder.clear();
  st->opt->tcOffset = tcOffset(st);
  if ((int)st->reelViews.size() < n) st->reelViews.resize((size_t)n);
  State::ReelView &v = st->reelViews[(size_t)st->reel];
  v.inited = true;
  v.scrollRow = st->scrollRow;
  v.viewStart = st->viewStart;
  v.viewLen = st->viewLen;
  v.tcAbs = st->tcAbs;
  v.tcMinus = st->tcMinus;
  v.playhead = st->playhead;
  v.edited = st->edited;
  v.merge = st->merge;
  v.choicesBack = st->choicesBack;
  v.freshNow = st->freshNow;
  v.sel = st->sel;
  v.solo = st->solo;
  v.undo = std::move(st->undo);
  v.redo = std::move(st->redo);
  v.fresh = st->fresh;
  copyShared(*st->opt, *opt);
  st->reel = to;
  st->imp = imp;
  st->opt = opt;
  State::ReelView &w = st->reelViews[(size_t)to];
  if (!w.inited) {
    ImportOptions shared = *opt;
    initReelView(st); // its own last choices may set other options: the shared ones stay as shown
    copyShared(shared, *opt);
  } else {
    st->scrollRow = w.scrollRow;
    st->viewStart = w.viewStart;
    st->viewLen = w.viewLen;
    st->tcAbs = w.tcAbs;
    st->tcMinus = w.tcMinus;
    st->playhead = w.playhead;
    st->edited = w.edited;
    st->merge = w.merge;
    st->choicesBack = w.choicesBack;
    st->freshNow = w.freshNow;
    st->sel = w.sel;
    st->solo = w.solo;
    st->undo = std::move(w.undo);
    st->redo = std::move(w.redo);
    st->fresh = w.fresh;
  }
  st->merge = st->opt->mergeStereo;
  buildRows(st);
  st->peaks.start(st->imp->session());
  st->peakSeen = -1;
  if (st->hwnd) SetTimer(st->hwnd, kPeakTimer, 150, NULL);
  embedCheck(st);
}

// The last import's choices for this AAF, when it is the same edit.
void restoreChoices(State *st) {
  Session &s = st->imp->session();
  st->fresh = {s.tracks, s.folders, s.video, *st->opt};
  if (!st->host || !st->host->loadChoices) return;
  std::string text = st->host->loadChoices(choicesFileName(s.aafPath));
  if (text.empty()) return;
  std::string why;
  st->choicesBack = applyChoices(text, *st->imp, *st->opt, &why);
  st->merge = st->opt->mergeStereo;
}

} // namespace olaaf
