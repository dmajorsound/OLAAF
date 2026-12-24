// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What a click does, for every clickable area of the import window.

#include "clicks.h"

#include <initializer_list>

#include "../../core/util.h"
#include "../dialog.h"
#include "brand.h"
#include "click_handlers.h"
#include "edits.h"
#include "embedded_audio.h"
#include "error_log_panel.h"
#include "hit_test.h"
#include "import_window.h"
#include "layout.h"
#include "session_info.h"
#include "state.h"
#include "update_note.h"

namespace olaaf {

// True for the clicks that change the edit, so an undo step is kept before them.
static bool isEditHit(int id) {
  switch (id) {
  case H_TRACK_CHECK:
  case H_PAL:
  case H_PAL_CUSTOM:
  case H_PAL_NONE:
  case H_FOLD_ASSIGN:
  case H_FOLD_NONE:
  case H_FOLD_DELETE:
  case H_FOLD_NEW:
  case H_EV_REMOVE:
  case H_EV_RESTORE:
  case H_EV_UP:
  case H_EV_DOWN:
  case H_EV_RESET:
  case H_EV_MUTE:
  case H_NEW_FOLDER:
  case H_TRACK_DELETE:
  case H_DEST_NEW:
  case H_DEST_MATCHALL:
  case H_DEST_PICK:
  case H_EV_SWAP:
  case H_RULES_SORT:
  case H_REMOVE_EMPTY:
  case H_TRACK_STEREO:
  case H_SORT_NOW:
  case H_SORT_RESET:
  case H_SORT_SUBS: return true;
  }
  return false;
}

// True when `id` is one of `ids`.
static bool isOneOf(int id, std::initializer_list<int> ids) {
  for (int i : ids)
    if (i == id) return true;
  return false;
}

// Closes the panels and popovers that the click is not in. Returns true when the click is used up by that: it only
// closed something, because there is nothing to click where it landed.
static bool closeOutside(State *st, int id) {
  const bool onNothing = id == H_LANES || id == H_NONE;
  const bool inPalette = isOneOf(id, {H_PAL, H_PAL_CUSTOM, H_PAL_NONE, H_PAL_BG});
  const bool inLog = id >= H_LOG && id <= H_LOG_CLOSE;
  if (st->paletteOpen() && !inPalette && !isOneOf(id, {H_TRACK_COLOR, H_FOLD_COLOR, H_FROW_COLOR})) {
    st->closePalette();
    if (onNothing || id == H_FOLD_POP) return true;
  }
  if (inLog) return false; // the error log opens over the other panels
  if (st->logOpen) {
    st->logOpen = false;
    if (onNothing) return true;
  }
  if (st->helpOpen && !isOneOf(id, {H_HELP_BG, H_HELP})) { // help covers the window: every click elsewhere closes it
    st->helpOpen = false;
    return true;
  }
  if (st->themeMenu && !isOneOf(id, {H_THEME, H_THEME_BG, H_THEME_PICK})) {
    st->themeMenu = false;
    if (onNothing) return true;
  }
  if (st->rulesOpen && !(id >= H_RULES && id <= H_RULES_CLOSE)) {
    st->rulesOpen = false;
    if (onNothing) return true;
  }
  if (st->missingOpen && !isOneOf(id, {H_MISS_BG, H_MISS_PICK, H_MISS_OPEN, H_LOCATE, H_MISS_PAGE, H_MISS_CLOSE})) {
    st->missingOpen = false;
    if (onNothing) return true;
  }
  if (st->optsOpen &&
      !isOneOf(id, {H_OPTS, H_OPTS_BG, H_FADES, H_MERGE, H_MARKERS, H_FOLDERS, H_SAMPLES, H_GAIN_ITEMS, H_GAIN_TRACK,
                    H_GAIN_OFF, H_VIDEO, H_VIDEO_CHOOSE, H_COPY_YES, H_COPY_NO, H_SUBDIR, H_DEST_CHOOSE, H_LOCATE})) {
    st->optsOpen = false;
    if (onNothing) return true;
  }
  if (st->destTrack >= 0 &&
      !isOneOf(id, {H_TRACK_DEST, H_DEST_NEW, H_DEST_MATCHALL, H_DEST_PICK, H_DEST_POP, H_DEST_OVERWRITE})) {
    st->destTrack = -1;
    if (onNothing) return true;
  }
  if (st->folderTrack >= 0 && !inPalette &&
      !isOneOf(id, {H_TRACK_FOLDERMENU, H_FOLD_ASSIGN, H_FOLD_NONE, H_FOLD_RENAME, H_FOLD_DELETE, H_FOLD_NEW,
                    H_FOLD_POP, H_FOLD_COLOR})) {
    st->folderTrack = -1;
    if (onNothing) return true;
  }
  return false;
}

// What belongs to the window itself: the look, help, the update note and the frame rate warning. Returns false for the
// other areas.
static bool clickWindow(State *st, const Hit &hit) {
  switch (hit.id) {
  case H_THEME: st->themeMenu = !st->themeMenu; break;
  case H_THEME_PICK: pickTheme(st, hit.idx); break;
  case H_HELP:
    st->helpOpen = !st->helpOpen;
    st->optsOpen = false;
    break;
  case H_HELP_CLOSE: st->helpOpen = false; break;
  case H_HELP_MANUAL:
    if (st->host && st->host->openUrl) st->host->openUrl("https://dmajorsound.com/software/olaaf/manual.html");
    break;
  case H_UPDATE: updateClick(st); break;
  case H_FPS_OK: st->fpsDismissed = true; break;
  case H_FPS_SHOW: st->fpsDismissed = false; break;
  default: return false;
  }
  return true;
}

// A click at device x, y: does what the area under the mouse stands for. Open questions take every click first,
// popovers and panels close on a click outside them, and edits keep an undo step first.
void handleClick(State *st, int x, int y, bool shift) {
  // A copy: a file chooser opened by the click lets the window repaint, which builds State::hits anew.
  const Hit *under = hitAt(st, x, y);
  const Hit hit = under ? *under : Hit{{0, 0, 0, 0}, H_NONE, 0, {}};

  if (st->reelAsk && hit.id != H_REEL_SHARE && hit.id != H_REEL_OWN) return; // answer the question first
  if (!st->reelAsk && st->embedAsk) {
    if (hit.id != H_EMBED_LOAD && hit.id != H_EMBED_SKIP) return;
    embedAnswer(st, hit.id == H_EMBED_LOAD);
    st->repaint();
    return;
  }

  if (closeOutside(st, hit.id)) {
    st->repaint();
    return;
  }
  if (hit.id == H_CANCEL || hit.id == H_IMPORT) {
    closeDialog(st, hit.id == H_IMPORT); // `st` may be gone after this
    return;
  }
  if (isEditHit(hit.id)) pushUndo(st);
  if (hit.id == H_NONE && !shift) st->selTracks.clear(); // a click on nothing: the selected tracks are let go

  // Each handler knows its own areas. Backgrounds belong to none: a click there does nothing.
  const POINT at = {x, y};
  clickTimeline(st, hit, at, shift) || clickTrack(st, hit, shift) || clickFolder(st, hit) || clickRules(st, hit) ||
      clickOptions(st, hit) || clickReel(st, hit) || clickWindow(st, hit) || logClick(st, hit.id);
  st->repaint();
}

} // namespace olaaf
