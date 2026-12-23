// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What a click does, for every clickable area of the import window.

#include "clicks.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "../../core/audiofile.h"
#include "../../core/choices.h"
#include "../../core/track_template.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "brand.h"
#include "colors.h"
#include "edits.h"
#include "embedded_audio.h"
#include "error_log_panel.h"
#include "file_dialogs.h"
#include "hit_test.h"
#include "import_window.h"
#include "layout.h"
#include "menus.h"
#include "missing_panel.h"
#include "moves.h"
#include "playback.h"
#include "popovers.h"
#include "questions.h"
#include "reel_tabs.h"
#include "rows.h"
#include "rules_panel.h"
#include "session_info.h"
#include "state.h"
#include "stereo_meter.h"
#include "text_edit.h"
#include "update_note.h"
#include "view.h"
#include "widgets.h"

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

// A click at device x, y: does what the area under the mouse stands for. Open questions take every click first,
// popovers and panels close on a click outside them, and edits keep an undo step first.
void handleClick(State *st, int x, int y, bool shift) {
  Session &s = st->imp->session();
  ImportOptions &opt = *st->opt;
  const Hit *h = hitAt(st, x, y);
  int id = h ? h->id : H_NONE;
  if (st->reelAsk && id != H_REEL_SHARE && id != H_REEL_OWN) return; // answer the question first
  if (!st->reelAsk && st->embedAsk) {
    if (id == H_EMBED_LOAD || id == H_EMBED_SKIP) {
      embedAnswer(st, id == H_EMBED_LOAD);
      InvalidateRect(st->hwnd, NULL, FALSE);
    }
    return;
  }
  bool inFolderPop = id == H_FOLD_ASSIGN || id == H_FOLD_NONE || id == H_FOLD_RENAME || id == H_FOLD_DELETE ||
                     id == H_FOLD_NEW || id == H_FOLD_POP || id == H_FOLD_COLOR;
  bool inPal = id == H_PAL || id == H_PAL_CUSTOM || id == H_PAL_NONE || id == H_PAL_BG;
  bool palOpen = st->palTrack >= 0 || !st->palFolder.empty();

  // A click outside a popover closes it; a click on empty space only closes it.
  if (palOpen && !inPal && id != H_TRACK_COLOR && id != H_FOLD_COLOR && id != H_FROW_COLOR) {
    st->palTrack = -1;
    st->palFolder.clear();
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE || id == H_FOLD_POP) return;
  }
  if (isEditHit(id)) pushUndo(st);
  bool inOpts = id == H_OPTS_BG || id == H_FADES || id == H_MERGE || id == H_MARKERS || id == H_FOLDERS ||
                id == H_SAMPLES || id == H_GAIN_ITEMS || id == H_GAIN_TRACK || id == H_GAIN_OFF || id == H_VIDEO ||
                id == H_VIDEO_CHOOSE || id == H_COPY_YES || id == H_COPY_NO || id == H_SUBDIR || id == H_DEST_CHOOSE ||
                id == H_LOCATE;
  if (st->logOpen && !(id >= H_LOG && id <= H_LOG_CLOSE)) { // a click elsewhere closes the error log
    st->logOpen = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE) return;
  }
  if (logClick(st, id)) return;
  if (st->helpOpen && id != H_HELP_BG && id != H_HELP) { // a click anywhere else closes the help
    st->helpOpen = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    return;
  }
  if (st->themeMenu && id != H_THEME && id != H_THEME_BG && id != H_THEME_PICK) {
    st->themeMenu = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE) return;
  }
  if (st->rulesOpen && !(id >= H_RULES && id <= H_RULES_CLOSE)) {
    st->rulesOpen = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE) return;
  }
  if (st->missingOpen && id != H_MISS_BG && id != H_MISS_PICK && id != H_MISS_OPEN && id != H_LOCATE &&
      id != H_MISS_PAGE && id != H_MISS_CLOSE) {
    st->missingOpen = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE) return;
  }
  if (st->optsOpen && !inOpts && id != H_OPTS) {
    st->optsOpen = false;
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE) return;
  }
  bool inDest =
      id == H_DEST_NEW || id == H_DEST_MATCHALL || id == H_DEST_PICK || id == H_DEST_POP || id == H_DEST_OVERWRITE;
  if (st->destTrack >= 0 && !inDest && id != H_TRACK_DEST) {
    st->destTrack = -1;
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE) return;
  }
  if (st->folderTrack >= 0 && !inFolderPop && !inPal && id != H_TRACK_FOLDERMENU) {
    st->folderTrack = -1;
    InvalidateRect(st->hwnd, NULL, FALSE);
    if (id == H_LANES || id == H_NONE) return;
  }
  if (id == H_NONE && !shift && !st->selTracks.empty()) { // a click on nothing: the selected tracks are let go
    st->selTracks.clear();
    InvalidateRect(st->hwnd, NULL, FALSE);
    return;
  }
  switch (id) {
  case H_LANES: {
    const ClipHit *c = clipAt(st, x, y);
    if (st->playClip && (!c || c->id != st->playClip)) stopPlay(st);
    if (!st->playTL && !shift && c == nullptr) { // a click on empty lane space puts the playhead there
      double spp = st->viewLen / (kTlr - kTlx);
      st->playhead = std::max(0.0, st->viewStart + ((x - st->ox) / st->scale - kTlx) * spp);
    }
    if (!c) {
      if (!shift) { // a click into empty space: nothing selected any more, events and tracks
        st->sel.clear();
        st->selTracks.clear();
      }
    } else if (shift) {
      if (st->sel.count(c->id)) st->sel.erase(c->id);
      else st->sel.insert(c->id);
    } else {
      st->sel.clear();
      st->sel.insert(c->id);
    }
    break;
  }
  case H_TRACK_CHECK: s.tracks[(size_t)h->idx].import = !s.tracks[(size_t)h->idx].import; break;
  case H_TRACK_NAME: {
    int t = h->idx;
    if (shift || ctrlDown()) {
      if (st->selTracks.count(t)) st->selTracks.erase(t);
      else st->selTracks.insert(t);
    } else {
      st->selTracks.clear();
      st->selTracks.insert(t);
    }
    break;
  }
  case H_TRACK_DEST: {
    bool same = st->destTrack == h->idx;
    st->destTrack = same ? -1 : h->idx;
    st->folderTrack = st->palTrack = -1;
    st->palFolder.clear();
    if (!same) {
      st->projTracks = st->host->projectTracks ? st->host->projectTracks() : decltype(st->projTracks)();
      st->destScroll = 0;
    }
    st->dpX = (h->r.left - st->ox) / st->scale - 120;
    st->dpY = (h->r.bottom - st->oy) / st->scale + 2;
    st->dpY0 = (h->r.top - st->oy) / st->scale - 2;
    break;
  }
  case H_DEST_NEW:
  case H_DEST_PICK: {
    // The clicked track, or every selected track when it is one of them.
    std::set<int> which;
    if (st->selTracks.count(st->destTrack)) which = st->selTracks;
    else which.insert(st->destTrack);
    for (int t : which) {
      Track &tr = s.tracks[(size_t)t];
      if (id == H_DEST_NEW) {
        tr.target.clear();
        tr.targetName.clear();
      } else {
        tr.target = st->projTracks[(size_t)h->idx].first;
        tr.targetName = st->projTracks[(size_t)h->idx].second;
        tr.group.clear(); // an existing track is not put into a new folder
      }
    }
    st->destTrack = -1;
    break;
  }
  case H_DEST_MATCHALL: {
    int n = 0;
    for (auto &tr : s.tracks) {
      for (auto &p : st->projTracks)
        if (lower(p.second) == lower(tr.name)) {
          tr.target = p.first;
          tr.targetName = p.second;
          tr.group.clear();
          n++;
          break;
        }
    }
    st->tip = n ? strprintf("%d track%s matched by name.", n, n == 1 ? "" : "s")
                : std::string("No track names match your project.");
    st->destTrack = -1;
    break;
  }
  case H_DEST_POP: return;
  case H_DEST_OVERWRITE: opt.overwriteEnvelopes = !opt.overwriteEnvelopes; break;
  case H_TRACK_FOLDERMENU: {
    bool same = st->folderTrack == h->idx;
    st->folderTrack = same ? -1 : h->idx;
    st->palTrack = -1;
    st->palFolder.clear();
    st->fpX = std::min((h->r.left - st->ox) / st->scale, (double)kL + 20);
    st->fpY = (h->r.bottom - st->oy) / st->scale + 2;
    st->fpY0 = (h->r.top - st->oy) / st->scale - 2;
    break;
  }
  case H_TRACK_DELETE:
    if (st->imp->removeCreatedTrack(h->idx, st->moveAutomation)) {
      st->selTracks.clear();
      st->folderTrack = st->palTrack = -1;
      st->palFolder.clear();
    }
    break;
  case H_NEW_FOLDER: {
    // A new folder, with the selected tracks in it; then type its name.
    std::string key = st->imp->addFolder("New folder");
    for (int t : st->selTracks) s.tracks[(size_t)t].group = key;
    opt.folders = true;
    st->selTracks.clear();
    buildRows(st);
    int ri = 0;
    for (size_t i = 0; i < st->rows.size(); i++)
      if (st->rows[i].kind == 1 && st->rows[i].folder == key) ri = (int)i;
    if (ri < st->scrollRow || ri >= st->scrollRow + kRows) st->scrollRow = std::max(0, ri - 2);
    double ry = kLT + (ri - st->scrollRow) * kRowH;
    startEdit(st, 2, devRect(st, kL + 26, ry + 4, kL + kHdr - 32, ry + kRowH - 4), "New folder", key);
    return;
  }
  case H_TRACK_COLOR: {
    bool same = st->palTrack == h->idx;
    st->palTrack = same ? -1 : h->idx;
    st->palFolder.clear();
    st->folderTrack = -1;
    st->palX = (h->r.right - st->ox) / st->scale + 2;
    st->palY = (h->r.bottom - st->oy) / st->scale;
    st->palY0 = (h->r.top - st->oy) / st->scale;
    break;
  }
  case H_FOLD_COLOR:
  case H_FROW_COLOR: {
    std::string key = s.folders[(size_t)h->idx].key;
    bool same = st->palFolder == key;
    st->palFolder = same ? std::string() : key;
    st->palTrack = -1;
    st->palX = (h->r.right - st->ox) / st->scale + 2;
    st->palY = (h->r.bottom - st->oy) / st->scale;
    st->palY0 = (h->r.top - st->oy) / st->scale;
    break;
  }
  case H_PAL:
  case H_PAL_NONE:
  case H_PAL_CUSTOM: {
    uint32_t *target = nullptr;
    if (!st->palFolder.empty()) {
      if (Folder *f = s.folder(st->palFolder)) target = &f->color;
    } else if (st->palTrack >= 0 && st->palTrack < (int)s.tracks.size()) target = &s.tracks[(size_t)st->palTrack].color;
    if (target) {
      if (id == H_PAL) *target = kPalette[h->idx];
      else if (id == H_PAL_NONE) *target = 0;
      else {
        uint32_t c = *target;
        if (st->host->pickColor && st->host->pickColor(st->hwnd, &c)) *target = c ? c : 1;
      }
    }
    st->palTrack = -1; // the folder popover stays open after picking a folder color
    st->palFolder.clear();
    break;
  }
  case H_PAL_BG: return;
  case H_FOLD_ASSIGN:
    s.tracks[(size_t)st->folderTrack].group = s.folders[(size_t)h->idx].key;
    st->folderTrack = -1;
    break;
  case H_FOLD_NONE:
    s.tracks[(size_t)st->folderTrack].group.clear();
    st->folderTrack = -1;
    break;
  case H_FOLD_DELETE: st->imp->removeFolder(s.folders[(size_t)h->idx].key); break;
  case H_FOLD_RENAME: {
    const Folder &f = s.folders[(size_t)h->idx];
    startEdit(st, 2, folderNameRect(st, h->idx), f.name, f.key);
    return;
  }
  case H_FROW_RENAME: {
    const Folder &f = s.folders[(size_t)h->idx];
    RECT r = h->r;
    RECT nr = devRect(st, kL + 26, (r.top - st->oy) / st->scale, kL + kHdr - 32, (r.bottom - st->oy) / st->scale);
    startEdit(st, 2, nr, f.name, f.key);
    return;
  }
  case H_FOLD_NEW: {
    std::string key = st->imp->addFolder("New folder");
    s.tracks[(size_t)st->folderTrack].group = key;
    startEdit(st, 2, folderNameRect(st, (int)s.folders.size() - 1), "New folder", key);
    return;
  }
  case H_FOLD_POP: return;
  case H_ZOOM_FIT: {
    double a, b;
    sessionRange(s, &a, &b);
    st->viewStart = a - (b - a) * 0.02;
    st->viewLen = (b - a) * 1.04;
    break;
  }
  case H_ZOOM_IN: zoomBy(st, 0.5, (kTlx + kTlr) / 2); break;
  case H_ZOOM_OUT: zoomBy(st, 2.0, (kTlx + kTlr) / 2); break;
  case H_MERGE:
    st->undo.clear();
    st->redo.clear();
    {
      st->merge = !st->merge;
      keepTrackChoices(st, [&]() { st->imp->setMergeStereo(st->merge); });
      opt.mergeStereo = st->merge;
      st->sel.clear();
      st->edited = false;
      break;
    }
  case H_FADES: opt.fades = !opt.fades; break;
  case H_SHOW_AUTO: opt.showAutomation = !opt.showAutomation; break;
  case H_OPTS:
    st->optsOpen = !st->optsOpen;
    st->folderTrack = st->destTrack = st->palTrack = -1;
    st->palFolder.clear();
    break;
  case H_OPTS_BG: return;
  case H_THEME: st->themeMenu = !st->themeMenu; break;
  case H_THEME_BG: return;
  case H_THEME_PICK: pickTheme(st, h ? h->idx : 0); break;
  case H_MISS_BG: return;
  case H_MISS_CLOSE: st->missingOpen = false; break;
  case H_MISS_PAGE: st->missScroll += (h ? h->idx : 1) * ((int)kMissRows - 1); break;
  case H_REEL: switchReel(st, h ? h->idx : 0); break;
  case H_REEL_SHARE:
  case H_REEL_OWN:
  case H_REEL_MODE: {
    reelAnswer(st, id == H_REEL_SHARE ? true : id == H_REEL_OWN ? false : !opt.reelsShareTracks);
    break;
  }
  case H_REEL_ADD: {
    if (!st->host || !st->host->addReels) break;
    stopPlay(st);
    int before = reelCount(st);
    int added = st->host->addReels(st->hwnd, &st->reelMsg);
    st->reelViews.resize((size_t)reelCount(st));
    if (added > 0) {
      switchReel(st, before);
      if (st->reelMsg.empty())
        st->reelMsg = strprintf("%d reel%s added at %s own timecode.", added, added == 1 ? "" : "s",
                                added == 1 ? "its" : "their");
      askAboutReels(st);
    }
    st->tip = st->reelMsg;
    break;
  }
  case H_REEL_REMOVE: { // close a tab: that AAF is not imported
    int i = h ? h->idx : 0;
    std::vector<int> sh = shownReels(st);
    if (i < 0 || i >= reelCount(st) || sh.size() < 2 || !st->host || !st->host->removeReel) break;
    std::string gone;
    {
      Importer *ri;
      ImportOptions *ro;
      gone = reelAt(st, i, &ri, &ro) ? baseName(ri->session().aafPath) : std::string("The AAF");
    }
    if (st->reel == i) { // show a neighbour first
      size_t k = std::find(sh.begin(), sh.end(), i) - sh.begin();
      switchReel(st, k + 1 < sh.size() ? sh[k + 1] : sh[k - 1]);
    }
    int shownNow = st->reel;
    { // its audio may still be unpacking: stop that before the AAF goes away
      Importer *ri;
      ImportOptions *ro;
      if (reelAt(st, i, &ri, &ro)) embedCancel(st, ri);
    }
    st->host->removeReel(i);
    st->laneShow.clear(); // the tabs after it move up
    if (i >= 1) {         // gone from the list: the ones after it move up
      if (i < (int)st->reelViews.size()) st->reelViews.erase(st->reelViews.begin() + i);
      if (shownNow > i) shownNow--;
    }
    st->reel = shownNow;
    st->tip = gone + " is closed and won't be imported.";
    break;
  }
  case H_FRESH: { // back to the AAF as it is (undoable, unless the .L / .R setting changes with it)
    if (opt.mergeStereo != st->fresh.opt.mergeStereo) {
      st->undo.clear();
      st->redo.clear();
      st->imp->setMergeStereo(st->fresh.opt.mergeStereo);
    } else pushUndo(st);
    s.tracks = st->fresh.tracks;
    s.folders = st->fresh.folders;
    s.video = st->fresh.video;
    {
      bool share = opt.reelsShareTracks; // one setting for all tabs: not part of this tab's fresh start
      opt = st->fresh.opt;
      opt.reelsShareTracks = share;
    }
    st->merge = opt.mergeStereo;
    st->choicesBack = false;
    st->edited = false;
    st->freshNow = true;
    st->sel.clear();
    buildRows(st);
    st->tip = reelCount(st) > 1 ? "Started fresh: this tab's AAF as it is (the other tabs keep their changes)."
                                : "Started fresh: the AAF as it is.";
    break;
  }
  case H_RULES:
    st->rulesOpen = true;
    st->optsOpen = false;
    break;
  case H_RULES_BG: return;
  case H_RULES_CLOSE: st->rulesOpen = false; break;
  case H_RULE_COLOR: { // the system's color picker
    std::vector<SortRule> rules = sortRules();
    int i = h ? h->idx : -1;
    if (i < 0 || i >= (int)rules.size() || !st->host || !st->host->pickColor) break;
    uint32_t c = rules[(size_t)i].color;
    if (!st->host->pickColor(st->hwnd, &c)) break;
    rules[(size_t)i].color = c ? c : 1;
    saveRules(st, rules);
    for (auto &f : st->imp->session().folders) // the folder in this AAF takes the color right away
      if (f.key == rules[(size_t)i].name) f.color = rules[(size_t)i].color;
    break;
  }
  case H_RULE_NAME:
  case H_RULE_WORDS: { // typed right in the field
    std::vector<SortRule> rules = sortRules();
    int i = h ? h->idx : -1;
    if (i < 0 || i >= (int)rules.size() || !h) break;
    std::string v = rules[(size_t)i].name;
    if (id == H_RULE_WORDS) {
      v.clear();
      for (size_t k = 0; k < rules[(size_t)i].words.size(); k++) v += (k ? ", " : "") + rules[(size_t)i].words[k];
    }
    startEdit(st, id == H_RULE_WORDS ? 5 : 6, h->r, v, std::to_string(i));
    return;
  }
  case H_RULES_RESET:
    saveRules(st, defaultSortRules());
    st->tip = "OLAAF's own folders and words are back.";
    break;
  case H_RULES_SORT:
    st->imp->assignDefaultFolders(st->opt->subFolders);
    if (!st->opt->folders) st->opt->folders = true;
    st->edited = true;
    buildRows(st);
    st->tip = st->imp->session().folders.empty() ? "The names point to one folder only: the tracks stay as they are."
                                                 : "The tracks are sorted into the folders again.";
    break;
  case H_TPL_CHOOSE: {
    std::string p;
    if (!st->host || !st->host->pickFile ||
        !st->host->pickFile("OLAAF: choose a track template (.RTrackTemplate)", &p) || p.empty())
      break;
    std::vector<olaaf::TemplateTrack> tt;
    std::string err;
    if (!olaaf::readTrackTemplate(p, &tt, &err)) {
      st->tip = err;
      break;
    }
    st->opt->trackTemplate = p;
    if (st->host->setSetting) st->host->setSetting("template", p);
    break;
  }
  case H_TPL_CLEAR:
    st->opt->trackTemplate.clear();
    if (st->host && st->host->setSetting) st->host->setSetting("template", "");
    break;
  case H_MISS_OPEN:
    st->missingOpen = !st->missingOpen;
    st->optsOpen = false;
    break;
  case H_MISS_PICK: locateOne(st, h ? h->idx : -1); break;
  case H_HELP:
    st->helpOpen = !st->helpOpen;
    st->optsOpen = false;
    break;
  case H_HELP_BG:
  case H_GONIO_BG: return;
  case H_GONIO_CLOSE: st->gonioOpen = false; break;
  case H_GONIO_TOGGLE: st->gonioOpen = !st->gonioOpen; break;
  case H_TRACK_SOLO: {
    int idx = h ? h->idx : -1;
    if (idx < 0 || idx >= (int)s.tracks.size()) break;
    int uid = s.tracks[(size_t)idx].uid;
    bool was = st->solo.count(uid) > 0; // one track at a time
    st->solo.clear();
    if (!was) st->solo.insert(uid);
    if (st->playTL) { // hear it right away
      double at = st->playhead;
      stopPlay(st);
      st->playhead = at;
      toggleTimeline(st);
    }
    break;
  }
  case H_EV_SWAP: {
    bool any = false, all = true;
    for (int sid : st->sel)
      if (Clip *k = st->imp->findClip(sid))
        if (clipIsStereo(st, *k)) {
          any = true;
          all = all && k->swapLR;
        }
    if (!any) break;
    for (int sid : st->sel)
      if (Clip *k = st->imp->findClip(sid))
        if (clipIsStereo(st, *k)) k->swapLR = !all;
    st->edited = true;
    if (st->playClip) stopPlay(st);
    break;
  }
  case H_TRACK_STEREO: toggleStereo(st, h ? h->idx : -1); break;
  case H_HELP_CLOSE: st->helpOpen = false; break;
  case H_HELP_MANUAL:
    if (st->host && st->host->openUrl) st->host->openUrl("https://dmajorsound.com/software/olaaf/manual.html");
    return;
  case H_UPDATE: updateClick(st); return;
  case H_SAMPLES:
    st->showSamples = !st->showSamples;
    if (st->host && st->host->setSetting) st->host->setSetting("samples", st->showSamples ? "1" : "0");
    break;
  case H_GAIN_ITEMS:
    opt.clipGain = true;
    opt.clipGainToTrack = false;
    break;
  case H_GAIN_TRACK:
    opt.clipGain = true;
    opt.clipGainToTrack = true;
    break;
  case H_GAIN_OFF: opt.clipGain = false; break;
  case H_FPS_OK: st->fpsDismissed = true; break;
  case H_FPS_SHOW: st->fpsDismissed = false; break;
  case H_VIDEO: opt.video = !opt.video; break;
  case H_VIDEO_CHOOSE: { // the AAF has no picture (or a chosen one is replaced): pick the file by hand
    std::string path;
    if (st->host->pickFile && st->host->pickFile("OLAAF: choose the video for this AAF", &path) && !path.empty()) {
      if (!s.video.empty() && !s.video[0].manual) { // the AAF's own (missing) picture: keep its place
        s.video[0].foundPath = path;
        opt.video = true;
        st->tip = "Video found: " + baseName(path) + ", placed where the AAF puts it.";
        break;
      }
      VideoClip v;
      v.foundPath = path;
      v.name = baseName(path);

      // The file's own timecode (MOV / MP4 timecode track, MXF) when it has one, otherwise where the AAF starts.
      double tc = 0;
      bool hasTc = videoStartTimecode(path, &tc) && (tc > 0 || s.firstClip() < 1.0);
      v.pos = hasTc ? tc : s.firstClip();
      std::string tipBuf =
          hasTc ? "Video placed at its own timecode " + formatTC(tc, s.fps) + "."
                : "The video has no timecode: placed where the AAF starts, " + formatTC(v.pos, s.fps) + ".";
      st->tip = tipBuf;
      v.manual = true;
      s.video.clear();
      s.video.push_back(v);
      opt.video = true;
    }
    break;
  }
  case H_MARKERS: opt.markers = !opt.markers; break;
  case H_FOLDERS:
    opt.folders = !opt.folders;
    st->folderTrack = -1;
    break;
  case H_COPY_YES: opt.copyToSubdir = true; break;
  case H_COPY_NO: opt.copyToSubdir = false; break;
  case H_SUBDIR: startEdit(st, 3, st->subRc, opt.subdir.empty() ? defaultSubdir(s) : opt.subdir); return;
  case H_DEST_CHOOSE: {
    std::string p;
    if (pickFolder(st->hwnd, "OLAAF: choose where the audio subfolder goes", opt.destDir, &p)) opt.destDir = p;
    break;
  }
  case H_LOCATE: {
    std::string p;
    if (pickFolder(st->hwnd, "OLAAF: choose the folder that holds the media", dirName(s.aafPath), &p)) {
      opt.searchFolders.insert(opt.searchFolders.begin(), p); // searched first, remembered for next time
      st->imp->locateMedia(opt);
      st->mediaRev++;
      st->mediaRev++;
      st->peaks.start(s);
      SetTimer(st->hwnd, kPeakTimer, 150, NULL);
    }
    break;
  }
  case H_REMOVE_EMPTY: { // checked again, track by track, right before deleting
    std::string done;
    std::vector<std::string> names;
    int n = st->imp->removeEmptyTracks(&names);
    if (n > 0) {
      st->selTracks.clear();
      st->solo.clear();
      st->folderTrack = st->palTrack = st->destTrack = -1;
      st->edited = true;
      std::string list;
      for (size_t i = 0; i < names.size() && i < 6; i++) list += (i ? ", " : "") + names[i];
      if (names.size() > 6) list += strprintf(" and %zu more", names.size() - 6);
      done = strprintf("%d empty track%s deleted: %s. Cmd/Ctrl+Z brings %s back.", n, n == 1 ? "" : "s", list.c_str(),
                       n == 1 ? "it" : "them");
    } else done = "No empty tracks: nothing was deleted.";
    st->tip = done;
    buildRows(st);
    break;
  }
  case H_FOLD_TOGGLE: { // Alt / Option-click: every folder the same way
    int fi = h ? h->idx : -1;
    if (fi < 0 || fi >= (int)s.folders.size()) break;
    bool close = !st->closedFolders.count(s.folders[(size_t)fi].key);
    if (GetAsyncKeyState(VK_MENU) & 0x8000) {
      st->closedFolders.clear();
      if (close)
        for (auto &f : s.folders) st->closedFolders.insert(f.key);
    } else if (close) st->closedFolders.insert(s.folders[(size_t)fi].key);
    else st->closedFolders.erase(s.folders[(size_t)fi].key);
    buildRows(st);
    st->scrollRow = std::max(0, std::min(st->scrollRow, (int)st->rows.size() - kRows));
    break;
  }
  case H_SORT_NOW: // the same as "Sort the tracks now" in the sorting panel
    st->imp->assignDefaultFolders(st->opt->subFolders);
    st->opt->folders = true;
    st->closedFolders.clear();
    st->edited = true;
    buildRows(st);
    st->tip = st->imp->session().folders.empty()
                  ? "The names point to one folder only: the tracks stay as they are."
                  : "The tracks are sorted into DX, FX, MX and BG by their names (Cmd/Ctrl+Z undoes it).";
    break;
  case H_SORT_SUBS: { // groups on / off; already sorted: sort again right away
    st->opt->subFolders = !st->opt->subFolders;
    Session &ss = st->imp->session();
    if (st->opt->folders && !ss.folders.empty()) {
      st->imp->assignDefaultFolders(st->opt->subFolders);
      st->closedFolders.clear();
      st->edited = true;
      buildRows(st);
      int subs = 0;
      for (auto &f : ss.folders) subs += !f.parent.empty();
      st->tip = !st->opt->subFolders ? "Sub groups off: sorted into DX, FX, MX and BG only (Cmd/Ctrl+Z undoes it)."
                : subs ? strprintf("Sorted again: %d group%s got a folder of their own (Cmd/Ctrl+Z undoes it).", subs,
                                   subs == 1 ? "" : "s")
                       : std::string("No numbered groups found (like FX A 1, FX A 2): the folders stay as they are.");
    } else
      st->tip = st->opt->subFolders ? "Sub groups on: Sort also makes folders for numbered groups like FX A 1, FX A 2."
                                    : "Sub groups off: Sort makes DX, FX, MX and BG only.";
    break;
  }
  case H_SORT_RESET: // no folders, the AAF's track order
    st->imp->clearFolders();
    st->closedFolders.clear();
    st->selTracks.clear();
    st->folderTrack = st->destTrack = st->palTrack = -1;
    st->edited = true;
    buildRows(st);
    st->tip = "Unsorted: no folders, the tracks in the AAF's order (Cmd/Ctrl+Z brings the folders back).";
    break;
  case H_TC_RESET:
    st->tcAbs = 0;
    st->tcMinus = false;
    st->tip = "Back at the AAF's own timecode.";
    break;
  case H_TC_VALUE: startEdit(st, 1, st->tcRc, formatTC(s.firstClip() + tcOffset(st), s.fps)); return;
  case H_TC_CURSOR: {
    if (st->host->editCursor) {
      double d = st->host->editCursor() - s.firstClip();
      st->tcAbs = std::fabs(d);
      st->tcMinus = d < 0;
    }
    break;
  }
  case H_EV_REMOVE:
    st->imp->setExcluded(selection(st), true);
    st->edited = true;
    break;
  case H_EV_RESTORE:
    st->imp->setExcluded(selection(st), false);
    st->edited = true;
    break;
  case H_EV_MUTE: toggleMute(st); break;
  case H_EV_PLAY: togglePlay(st); break;
  case H_TL_PLAY: toggleTimeline(st); break;
  case H_RULER: {
    double spp = st->viewLen / (kTlr - kTlx);
    double lx = (x - st->ox) / st->scale;
    bool was = st->playTL;
    if (was) stopPlay(st);
    st->playhead = std::max(0.0, st->viewStart + (lx - kTlx) * spp);
    if (was) toggleTimeline(st);
    break;
  }
  case H_EV_UP:
  case H_EV_DOWN: {
    int d = id == H_EV_UP ? -1 : 1;
    buildRows(st);
    if (!freeDelta(st, d, nullptr) && !st->undo.empty()) st->undo.pop_back(); // nothing changes: no undo step
    moveSelectionBy(st, d);
    break;
  }
  case H_EV_AUTOMATION: st->moveAutomation = !st->moveAutomation; break;
  case H_EV_RESET:
    keepTrackChoices(st, [&]() { st->imp->setMergeStereo(st->merge); });
    for (auto &t : s.tracks)
      for (auto &c : t.clips) c.mute = c.swapLR = false;
    st->sel.clear();
    st->edited = false;
    break;
  case H_CANCEL: closeDialog(st, false); return;
  case H_IMPORT:
    opt.tcOffset = tcOffset(st);
    closeDialog(st, true);
    return;
  default: break;
  }
  InvalidateRect(st->hwnd, NULL, FALSE);
}

} // namespace olaaf
