// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Clicks on the AAF tabs: showing, adding and closing them, whether they share tracks, and starting an AAF fresh.

#include <algorithm>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "click_handlers.h"
#include "edits.h"
#include "embedded_audio.h"
#include "layout.h"
#include "playback.h"
#include "questions.h"
#include "reel_tabs.h"
#include "rows.h"
#include "session_info.h"
#include "state.h"

namespace olaaf {

// "+": adds AAFs to this import, shows the first new one and asks whether they share tracks.
static void addReels(State *st) {
  if (!st->host || !st->host->addReels) return;
  stopPlay(st);
  const int before = reelCount(st);
  const int added = st->host->addReels(st->hwnd, &st->reelMsg);
  st->reelViews.resize((size_t)reelCount(st));
  if (added > 0) {
    switchReel(st, before);
    if (st->reelMsg.empty())
      st->reelMsg =
          strprintf("%d reel%s added at %s own timecode.", added, added == 1 ? "" : "s", added == 1 ? "its" : "their");
    askAboutReels(st);
  }
  st->tip = st->reelMsg;
}

// Closes a tab: that AAF is not imported. A neighbor is shown first when it was the shown one.
static void closeReel(State *st, int reel) {
  const std::vector<int> shown = shownReels(st);
  if (reel < 0 || reel >= reelCount(st) || shown.size() < 2 || !st->host || !st->host->removeReel) return;
  Importer *imp;
  ImportOptions *opt;
  const bool loaded = reelAt(st, reel, &imp, &opt);
  const std::string name = loaded ? baseName(imp->session().aafPath) : std::string("The AAF");
  if (st->reel == reel) {
    const size_t k = std::find(shown.begin(), shown.end(), reel) - shown.begin();
    switchReel(st, k + 1 < shown.size() ? shown[k + 1] : shown[k - 1]);
  }
  if (loaded) embedCancel(st, imp); // its audio may still be unpacking: that stops before the AAF goes away
  st->host->removeReel(reel);
  st->laneShow.clear(); // its keys hold the tab's number, and the tabs after it move up
  if (reel >= 1) {      // the first AAF stays loaded, only its tab goes
    if (reel < (int)st->reelViews.size()) st->reelViews.erase(st->reelViews.begin() + reel);
    if (st->reel > reel) st->reel--;
  }
  st->tip = name + " is closed and won't be imported.";
}

// "Start fresh": back to the AAF as it is, without the last import's choices. It can be undone, unless combining
// .L / .R pairs changes with it, which rebuilds the tracks.
static void startFresh(State *st) {
  Session &s = st->imp->session();
  ImportOptions &opt = *st->opt;
  if (opt.mergeStereo != st->fresh.opt.mergeStereo) {
    st->undo.clear();
    st->redo.clear();
    st->imp->setMergeStereo(st->fresh.opt.mergeStereo);
  } else pushUndo(st);
  s.tracks = st->fresh.tracks;
  s.folders = st->fresh.folders;
  s.video = st->fresh.video;
  const bool share = opt.reelsShareTracks; // one setting for all tabs: not part of this tab's fresh start
  opt = st->fresh.opt;
  opt.reelsShareTracks = share;
  st->merge = opt.mergeStereo;
  st->choicesBack = false;
  st->edited = false;
  st->freshNow = true;
  st->clearSelection();
  buildRows(st);
  st->tip = reelCount(st) > 1 ? "Started fresh: this tab's AAF as it is (the other tabs keep their changes)."
                              : "Started fresh: the AAF as it is.";
}

// The AAF tabs (see click_handlers.h).
bool clickReel(State *st, const Hit &hit) {
  switch (hit.id) {
  case H_REEL: switchReel(st, hit.idx); break;
  case H_REEL_ADD: addReels(st); break;
  case H_REEL_REMOVE: closeReel(st, hit.idx); break;
  case H_REEL_SHARE: reelAnswer(st, true); break;
  case H_REEL_OWN: reelAnswer(st, false); break;
  case H_REEL_MODE: reelAnswer(st, !st->opt->reelsShareTracks); break;
  case H_FRESH: startFresh(st); break;
  default: return false;
  }
  return true;
}

} // namespace olaaf
