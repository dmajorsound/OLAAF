// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The right-click menus on tracks and events, and what their entries do with an event's file.

#include "menus.h"

#include <algorithm>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "edits.h"
#include "hit_test.h"
#include "layout.h"
#include "playback.h"
#include "popup_menu.h"
#include "session_info.h"
#include "state.h"
#include "stereo_meter.h"
#include "text_edit.h"
#include "update_note.h"

namespace olaaf {

// "Locate…" for one missing file: its folder is searched for the others too.
void locateOne(State *st, int mi) {
  Session &s = st->imp->session();
  ImportOptions &opt = *st->opt;
  if (mi < 0 || mi >= (int)s.media.size() || !st->host || !st->host->pickFile) return;
  std::string p;
  std::string title = "OLAAF: locate " + s.media[(size_t)mi].name;
  if (!st->host->pickFile(title.c_str(), &p) || p.empty()) return;
  opt.searchFolders.insert(opt.searchFolders.begin(), dirName(p)); // the others may be next to it
  st->imp->locateMedia(opt);
  st->mediaRev++;
  s.media[(size_t)mi].foundPath = p; // the file chosen by hand wins
  st->peaks.start(s);
  SetTimer(st->hwnd, kPeakTimer, 150, NULL);
}

// Right-click on a track name: swap left and right for the whole track, combine / split .L / .R.
static void trackMenu(State *st, POINT screen, int idx) {
  Session &s = st->imp->session();
  if (idx < 0 || idx >= (int)s.tracks.size()) return;
  const Track &tr = s.tracks[(size_t)idx];
  bool stereo = false, sw = true;
  for (auto &c : tr.clips)
    if (clipIsStereo(st, c)) {
      stereo = true;
      sw = sw && c.swapLR;
    }
  bool combined = tr.channels == 2 && !tr.mergedFrom.empty();
  int partner = combined ? -1 : st->imp->stereoPartner(idx);
  HMENU m = CreatePopupMenu();
  menuAdd(m, 1, tr.name, false);
  menuSep(m);
  if (stereo) menuAdd(m, 10, sw ? "Put left and right back (whole track)" : "Swap left and right (whole track)", true);
  if (combined)
    menuAdd(m, 11,
            "Split into " + tr.mergedFrom.substr(0, tr.mergedFrom.find(" + ")) + " and " +
                tr.mergedFrom.substr(tr.mergedFrom.find(" + ") + 3),
            true);
  if (partner >= 0) menuAdd(m, 12, "Combine with " + s.tracks[(size_t)partner].name + " into one stereo track", true);
  int pl = -1, pr = -1;
  bool pair = st->selTracks.count(idx) && selectedPair(st, &pl, &pr);
  if (pair)
    menuAdd(m, 14,
            "Combine " + s.tracks[(size_t)pl].name + " (left) and " + s.tracks[(size_t)pr].name +
                " (right) into stereo   C",
            true);
  menuAdd(m, 13, "Rename\xe2\x80\xa6", true);
  if (!stereo && !combined && partner < 0 && !pair)
    menuAdd(m, 2, "Mono. To make it stereo: select it and its other side, then press C", false);
  int cmd = TrackPopupMenu(m, TPM_NONOTIFY | TPM_RETURNCMD, screen.x, screen.y, 0, st->hwnd, NULL);
  DestroyMenu(m);
  if (cmd == 10) {
    pushUndo(st);
    swapTrack(st, idx);
  } else if (cmd == 11 || cmd == 12) {
    pushUndo(st);
    toggleStereo(st, idx);
  } else if (cmd == 14) {
    combineSelected(st);
  } else if (cmd == 13) {
    for (auto &h : st->hits)
      if (h.id == H_TRACK_NAME && h.idx == idx) {
        st->selTracks.clear();
        st->selTracks.insert(idx);
        st->editTrack = idx;
        st->nameRc = h.r;
        startEdit(st, 4, h.r, tr.name, std::string());
        break;
      }
  }
  InvalidateRect(st->hwnd, NULL, FALSE);
}

// The file of an event (the first one; embedded audio: the AAF), for Show in Finder / Explorer and Copy path.
// `found` false: it is missing and the path is the one the AAF gave.
static std::string clipFilePath(State *st, const Clip &c, int side, bool *found) {
  const Session &s = st->imp->session();
  *found = false;
  if (side < 0 || side >= (int)c.sources.size()) return std::string();
  int mi = c.sources[(size_t)side].media;
  if (mi < 0 || mi >= (int)s.media.size()) return std::string();
  const Media &md = s.media[(size_t)mi];
  if (md.kind == MediaKind::Embedded) {
    *found = true;
    return s.aafPath;
  }
  if (!md.foundPath.empty()) {
    *found = true;
    return md.foundPath;
  }
  return uriToPath(md.originalUri);
}

// Returns the first selected event, or nullptr.
static const Clip *selectedClip(State *st) {
  if (st->sel.empty()) return nullptr;
  return st->imp->findClip(*st->sel.begin());
}

// Shift + F: the selected event's file in the Finder / Explorer; Shift + C: its path to the clipboard.
void revealSelected(State *st) {
  std::string tip;
  const Clip *c = selectedClip(st);
  bool found = false;
  std::string path = c ? clipFilePath(st, *c, 0, &found) : std::string();
  if (!c)
    tip = "Select an event first: Shift + F shows its file in the " +
          std::string(
#ifdef _WIN32
              "Explorer"
#else
              "Finder"
#endif
              ) +
          ", Shift + C copies its path.";
  else if (!found) tip = "Its file is missing, so it can't be shown. Right-click the event to locate it.";
  else {
    if (st->host && st->host->revealFile) st->host->revealFile(path);
    tip = "Shown: " + path;
  }
  st->tip = tip;
}

// Shift + C: copies the path of the selected event's file to the clipboard.
void copySelectedPath(State *st) {
  std::string tip;
  const Clip *c = selectedClip(st);
  bool found = false;
  std::string path = c ? clipFilePath(st, *c, 0, &found) : std::string();
  if (!c || path.empty()) tip = "Select an event first: Shift + C copies the path of its file.";
  else {
    if (st->host && st->host->copyText) st->host->copyText(st->hwnd, path);
    tip = (found ? "Path copied: " : "Path from the AAF copied (the file is missing): ") + path;
  }
  st->tip = tip;
}

// Right-click on an event: where its file is, show it in the Finder / Explorer, copy the path.
static void clipMenu(State *st, POINT screen, int clipId) {
  Session &s = st->imp->session();
  Clip *c = st->imp->findClip(clipId);
  if (!c || !st->host) return;
  std::vector<int> media; // each file once (a stereo pair: two)
  for (auto &src : c->sources)
    if (src.media >= 0 && src.media < (int)s.media.size() &&
        std::find(media.begin(), media.end(), src.media) == media.end())
      media.push_back(src.media);
  if (media.empty()) return;
  HMENU m = CreatePopupMenu();
  int idDis = 1; // grayed lines: information only
  for (size_t k = 0; k < media.size(); k++) {
    const Media &md = s.media[(size_t)media[k]];
    if (k) menuSep(m);
    std::string side = media.size() == 2 ? (k == 0 ? "  (left)" : "  (right)") : "";
    std::string name = md.name.empty() ? baseName(uriToPath(md.originalUri)) : md.name;
    menuAdd(m, idDis++, name + side, false);
    if (md.kind == MediaKind::Embedded) {
      menuAdd(m, idDis++, "Inside the AAF (written out as a file on import)", false);
      menuAdd(m, 100 + (int)k, std::string(kShowIn).replace(0, 4, "Show the AAF"), true);
    } else if (!md.foundPath.empty()) {
      menuAdd(m, idDis++, shortPath(md.foundPath, 90), false);
      std::string why = st->peaks.why(media[k]);
      if (!why.empty()) menuAdd(m, idDis++, "No waveform: " + why, false);
      menuAdd(m, 100 + (int)k, std::string(kShowIn) + (k == 0 ? "\tShift+F" : ""), true);
      menuAdd(m, 200 + (int)k, std::string("Copy the file path") + (k == 0 ? "\tShift+C" : ""), true);
    } else {
      menuAdd(m, idDis++, "Missing: " + shortPath(uriToPath(md.originalUri), 80), false);
      menuAdd(m, 300 + (int)k, "Locate\xe2\x80\xa6", true);
      menuAdd(m, 200 + (int)k, "Copy the path from the AAF", true);
    }
  }
  if (clipIsStereo(st, *c)) {
    menuSep(m);
    menuAdd(m, 900, c->swapLR ? "Put left and right back (this event)" : "Swap left and right (this event)", true);
  }
  int cmd = TrackPopupMenu(m, TPM_NONOTIFY | TPM_RETURNCMD, screen.x, screen.y, 0, st->hwnd, NULL);
  DestroyMenu(m);
  if (cmd == 900) {
    pushUndo(st);
    c->swapLR = !c->swapLR;
    st->edited = true;
    if (st->playClip || st->playTL) stopPlay(st);
    InvalidateRect(st->hwnd, NULL, FALSE);
    return;
  }
  if (cmd >= 100 && cmd < 400) {
    size_t k = (size_t)(cmd % 100);
    if (k >= media.size()) return;
    const Media &md = s.media[(size_t)media[k]];
    std::string path = md.kind == MediaKind::Embedded ? s.aafPath : md.foundPath;
    if (cmd < 200) {
      if (st->host->revealFile) st->host->revealFile(path);
    } else if (cmd < 300) {
      if (path.empty()) path = uriToPath(md.originalUri);
      if (st->host->copyText) st->host->copyText(st->hwnd, path);
      st->tip = "Path copied: " + path;
    } else locateOne(st, media[k]);
  }
  InvalidateRect(st->hwnd, NULL, FALSE);
}

// Right-click at a point of the window (client coordinates): the track menu on a track name,
// the file menu on an event.
void rightClick(State *st, POINT p) {
  if (st->drag) return;
  st->menuTick = GetTickCount();
  HWND hwnd = st->hwnd;
  if (const Hit *hu = hitAt(st, p.x, p.y))
    if (hu->id == H_UPDATE) { // the update note: download and install, download only, ...
      ClientToScreen(hwnd, &p);
      updateMenu(st, p);
      return;
    }
  if (const Hit *hn = hitAt(st, p.x, p.y))
    if (hn->id == H_TRACK_NAME || hn->id == H_TRACK_STEREO) {
      int ti = hn->idx;
      ClientToScreen(hwnd, &p);
      trackMenu(st, p, ti);
      st->menuTick = GetTickCount();
      return;
    }
  const ClipHit *c = clipAt(st, p.x, p.y);
  if (!c) return;
  int id = c->id;
  if (!st->sel.count(id)) { // right-click selects it, like in REAPER
    st->sel.clear();
    st->sel.insert(id);
    InvalidateRect(hwnd, NULL, FALSE);
    UpdateWindow(hwnd);
  }
  ClientToScreen(hwnd, &p);
  clipMenu(st, p, id);
  st->menuTick = GetTickCount();
}

} // namespace olaaf
