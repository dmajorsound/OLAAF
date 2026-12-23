// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Clicks on folders, in the arrange window and in a track's folder popover, and sorting the tracks into folders.

#include <algorithm>
#include <string>

#include "../../core/util.h"
#include "click_handlers.h"
#include "hit_test.h"
#include "layout.h"
#include "popovers.h"
#include "rows.h"
#include "sorting.h"
#include "state.h"
#include "text_edit.h"
#include "widgets.h"

namespace olaaf {

// The name of a folder nobody has named yet.
static const char *const kNewFolder = "New folder";

// Adds a folder with the selected tracks in it, scrolls to it and opens the text field for its name.
static void addFolderWithSelection(State *st) {
  const std::string key = st->imp->addFolder(kNewFolder);
  for (int t : st->selTracks) st->imp->session().tracks[(size_t)t].group = key;
  st->opt->folders = true;
  st->selTracks.clear();
  buildRows(st);
  int row = 0;
  for (size_t i = 0; i < st->rows.size(); i++)
    if (st->rows[i].kind == RowKind::Folder && st->rows[i].folder == key) row = (int)i;
  if (row < st->scrollRow || row >= st->scrollRow + kRows) st->scrollRow = std::max(0, row - 2);
  const double y = kLT + (row - st->scrollRow) * kRowH;
  startEdit(st, EditKind::FolderName, devRect(st, kL + 26, y + 4, kL + kHdr - 32, y + kRowH - 4), kNewFolder, key);
}

// Opens a track's folder popover, or closes it again.
static void toggleFolderPopover(State *st, const Hit &hit) {
  st->folderTrack = st->folderTrack == hit.idx ? -1 : hit.idx;
  st->closePalette();
  st->fpX = std::min(st->layoutX(hit.r.left), (double)kL + 20);
  st->fpY = st->layoutY(hit.r.bottom) + 2;
  st->fpY0 = st->layoutY(hit.r.top) - 2;
}

// Puts the track of the folder popover into a folder, or out of any with an empty key.
static void assignFolder(State *st, const std::string &key) {
  st->imp->session().tracks[(size_t)st->folderTrack].group = key;
  st->folderTrack = -1;
}

// Opens or closes a folder in the arrange window; with Alt / Option every folder goes the same way.
static void toggleFolderClosed(State *st, int index) {
  Session &s = st->imp->session();
  if (index < 0 || index >= (int)s.folders.size()) return;
  const std::string &key = s.folders[(size_t)index].key;
  const bool close = !st->closedFolders.count(key);
  if (altDown()) {
    st->closedFolders.clear();
    if (close)
      for (auto &f : s.folders) st->closedFolders.insert(f.key);
  } else if (close) st->closedFolders.insert(key);
  else st->closedFolders.erase(key);
  buildRows(st);
  st->scrollRow = std::max(0, std::min(st->scrollRow, (int)st->rows.size() - kRows));
}

// Folders and sorting (see click_handlers.h).
bool clickFolder(State *st, const Hit &hit) {
  Session &s = st->imp->session();
  switch (hit.id) {
  case H_NEW_FOLDER: addFolderWithSelection(st); break;
  case H_FOLD_TOGGLE: toggleFolderClosed(st, hit.idx); break;
  case H_FROW_RENAME: {
    const Folder &f = s.folders[(size_t)hit.idx];
    const RECT nameArea = devRect(st, kL + 26, st->layoutY(hit.r.top), kL + kHdr - 32, st->layoutY(hit.r.bottom));
    startEdit(st, EditKind::FolderName, nameArea, f.name, f.key);
    break;
  }

  // The folder popover of a track
  case H_TRACK_FOLDERMENU: toggleFolderPopover(st, hit); break;
  case H_FOLD_ASSIGN: assignFolder(st, s.folders[(size_t)hit.idx].key); break;
  case H_FOLD_NONE: assignFolder(st, std::string()); break;
  case H_FOLD_DELETE: st->imp->removeFolder(s.folders[(size_t)hit.idx].key); break;
  case H_FOLD_RENAME: {
    const Folder &f = s.folders[(size_t)hit.idx];
    startEdit(st, EditKind::FolderName, folderNameRect(st, hit.idx), f.name, f.key);
    break;
  }
  case H_FOLD_NEW: {
    const std::string key = st->imp->addFolder(kNewFolder);
    s.tracks[(size_t)st->folderTrack].group = key;
    startEdit(st, EditKind::FolderName, folderNameRect(st, (int)s.folders.size() - 1), kNewFolder, key);
    break;
  }

  // Sorting
  case H_SORT_NOW: sortNow(st); break;
  case H_SORT_SUBS: toggleSubFolders(st); break;
  case H_SORT_RESET: unsort(st); break;
  default: return false;
  }
  return true;
}

} // namespace olaaf
