// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Switching between the AAF tabs, and putting back the choices of the last import.

#include "reel_tabs.h"

#include <string>
#include <utility>

#include "../../core/choices.h"
#include "../dialog.h"
#include "embedded_audio.h"
#include "media_search.h"
#include "playback.h"
#include "rows.h"
#include "session_info.h"
#include "state.h"
#include "text_edit.h"
#include "view.h"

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

// The last import's choices for this AAF, when it is the same edit.
static void restoreChoices(State *st) {
  Session &s = st->imp->session();
  st->fresh = {s.tracks, s.folders, s.video, *st->opt};
  if (!st->host || !st->host->loadChoices) return;
  std::string text = st->host->loadChoices(choicesFileName(s.aafPath));
  if (text.empty()) return;
  std::string why;
  st->choicesBack = applyChoices(text, *st->imp, *st->opt, &why);
  st->merge = st->opt->mergeStereo;
}

// Sets up the view of an AAF that is shown for the first time: its last choices back and its whole edit in view.
void showFirstTime(State *st) {
  st->visited = true;
  restoreChoices(st);
  fitView(st);
  setTcOffset(st, st->opt->tcOffset);
}

// Shows another AAF's tab: keeps the shown one's view, undo steps and options, then shows the other one as it was
// left (or, the first time, its whole edit with its last choices back).
void switchReel(State *st, int to) {
  const int n = reelCount(st);
  if (to < 0 || to >= n || to == st->reel || reelHidden(st, to)) return;
  Importer *imp;
  ImportOptions *opt;
  if (!st->host || !st->host->reelAt || !st->host->reelAt(to, &imp, &opt)) return;
  stopPlay(st);
  endEdit(st, true);
  st->closePanels();
  st->closePopovers();
  st->opt->tcOffset = tcOffset(st);
  copyShared(*st->opt, *opt);

  // The view changes places with the other tab's.
  if ((int)st->reelViews.size() < n) st->reelViews.resize((size_t)n);
  ReelView &shown = *st;
  st->reelViews[(size_t)st->reel] = std::move(shown);
  shown = std::move(st->reelViews[(size_t)to]);
  st->reel = to;
  st->imp = imp;
  st->opt = opt;
  if (!st->visited) {
    const ImportOptions shared = *opt;
    showFirstTime(st);
    copyShared(shared, *opt); // its own last choices may set other options: the shared ones stay as shown
  }
  st->merge = st->opt->mergeStereo;
  buildRows(st);
  startWaveforms(st);
  st->peakSeen = -1;
  embedCheck(st);
}

} // namespace olaaf
