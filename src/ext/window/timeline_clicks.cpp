// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Clicks in the arrange view and in the bar under it: events, ruler, zoom, playback and where the AAF starts.

#include <algorithm>

#include "click_handlers.h"
#include "edits.h"
#include "hit_test.h"
#include "layout.h"
#include "moves.h"
#include "playback.h"
#include "rows.h"
#include "session_info.h"
#include "state.h"
#include "stereo_meter.h"
#include "text_edit.h"
#include "view.h"

namespace olaaf {

// A click in the lanes: selects the event there (Shift adds it or takes it away). On empty space it lets go of the
// selection and puts the playhead there.
static void clickLanes(State *st, POINT at, bool shift) {
  const ClipHit *clip = clipAt(st, at.x, at.y);
  if (st->playClip && (!clip || clip->id != st->playClip)) stopPlay(st);
  if (!clip) {
    if (shift) return;
    if (!st->playTL) st->playhead = std::max(0.0, timeAtX(st, st->layoutX(at.x)));
    st->clearSelection();
  } else if (!shift) st->selectOnlyEvent(clip->id);
  else if (!st->sel.erase(clip->id)) st->sel.insert(clip->id);
}

// Exchanges left and right of the selected stereo events, or puts them back when all of them are exchanged.
static void swapSelected(State *st) {
  std::vector<Clip *> stereo;
  bool all = true;
  for (int id : st->sel) {
    Clip *c = st->imp->findClip(id);
    if (!c || !clipIsStereo(st, *c)) continue;
    stereo.push_back(c);
    all = all && c->swapLR;
  }
  if (stereo.empty()) return;
  for (Clip *c : stereo) c->swapLR = !all;
  st->edited = true;
  if (st->playClip) stopPlay(st);
}

// Moves the selected events one track up (-1) or down (1). The click pushed an undo step; it goes when nothing moves.
static void moveOneTrack(State *st, int delta) {
  buildRows(st);
  if (!freeDelta(st, delta, nullptr) && !st->undo.empty()) st->undo.pop_back();
  moveSelectionBy(st, delta);
}

// Puts every event back on the track it has in the AAF, not muted and not exchanged.
static void resetEvents(State *st) {
  keepTrackChoices(st, [&]() { st->imp->setMergeStereo(st->merge); });
  for (auto &t : st->imp->session().tracks)
    for (auto &c : t.clips) c.mute = c.swapLR = false;
  st->clearSelection();
  st->edited = false;
}

// The arrange view and the bar under it (see click_handlers.h).
bool clickTimeline(State *st, const Hit &hit, POINT at, bool shift) {
  Session &s = st->imp->session();
  const double center = (kTlx + kTlr) / 2;
  switch (hit.id) {
  case H_LANES: clickLanes(st, at, shift); break;
  case H_RULER: movePlayhead(st, std::max(0.0, timeAtX(st, st->layoutX(at.x)))); break;
  case H_ZOOM_FIT: fitView(st); break;
  case H_ZOOM_IN: zoomBy(st, 0.5, center); break;
  case H_ZOOM_OUT: zoomBy(st, 2.0, center); break;
  case H_SHOW_AUTO: st->opt->showAutomation = !st->opt->showAutomation; break;

  // Listening
  case H_EV_PLAY: togglePlay(st); break;
  case H_TL_PLAY: toggleTimeline(st); break;
  case H_GONIO_TOGGLE: st->gonioOpen = !st->gonioOpen; break;
  case H_GONIO_CLOSE: st->gonioOpen = false; break;

  // The selected events
  case H_EV_REMOVE:
  case H_EV_RESTORE:
    st->imp->setExcluded(selection(st), hit.id == H_EV_REMOVE);
    st->edited = true;
    break;
  case H_EV_MUTE: toggleMute(st); break;
  case H_EV_SWAP: swapSelected(st); break;
  case H_EV_UP: moveOneTrack(st, -1); break;
  case H_EV_DOWN: moveOneTrack(st, 1); break;
  case H_EV_AUTOMATION: st->moveAutomation = !st->moveAutomation; break;
  case H_EV_RESET: resetEvents(st); break;

  // Where the AAF starts in REAPER
  case H_TC_VALUE: startEdit(st, EditKind::Timecode, st->tcRc, formatTC(s.firstClip() + tcOffset(st), s.fps)); break;
  case H_TC_CURSOR:
    if (st->host->editCursor) setTcOffset(st, st->host->editCursor() - s.firstClip());
    break;
  case H_TC_RESET:
    setTcOffset(st, 0);
    st->tip = "Back at the AAF's own timecode.";
    break;
  default: return false;
  }
  return true;
}

} // namespace olaaf
