// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Locating missing media by hand, and reading the waveforms of what was found.

#include "media_search.h"

#include <string>

#include "../../core/util.h"
#include "../dialog.h"
#include "file_dialogs.h"
#include "layout.h"

namespace olaaf {

// Starts reading the waveforms in the background (see media_search.h).
void startWaveforms(State *st) {
  st->peaks.start(st->imp->session());
  if (st->hwnd) SetTimer(st->hwnd, kPeakTimer, 150, NULL);
}

// Looks for the media in one more folder. It is searched first and remembered for the next import.
static void searchIn(State *st, const std::string &dir) {
  std::vector<std::string> &folders = st->opt->searchFolders;
  folders.insert(folders.begin(), dir);
  st->imp->locateMedia(*st->opt);
  st->mediaRev++;
}

// "Locate…" for one missing file (see media_search.h).
void locateOne(State *st, int media) {
  Session &s = st->imp->session();
  if (media < 0 || media >= (int)s.media.size() || !st->host || !st->host->pickFile) return;
  std::string path;
  const std::string title = "OLAAF: locate " + s.media[(size_t)media].name;
  if (!st->host->pickFile(title.c_str(), &path) || path.empty()) return;
  searchIn(st, dirName(path));             // the others may be next to it
  s.media[(size_t)media].foundPath = path; // the file chosen by hand wins
  startWaveforms(st);
}

// "Search for files…" (see media_search.h).
void locateFolder(State *st) {
  std::string dir;
  if (!pickFolder(st->hwnd, "OLAAF: choose the folder that holds the media", dirName(st->imp->session().aafPath), &dir))
    return;
  searchIn(st, dir);
  startWaveforms(st);
}

} // namespace olaaf
