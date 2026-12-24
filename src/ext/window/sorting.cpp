// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Sorting the tracks into folders by their names, and taking them out again.

#include "sorting.h"

#include <string>

#include "../../core/util.h"
#include "rows.h"

namespace olaaf {

// Sorts the tracks into folders by the sorting rules and shows them that way.
static void sortTracks(State *st) {
  st->imp->assignDefaultFolders(st->opt->subFolders);
  st->opt->folders = true;
  st->edited = true;
  buildRows(st);
}

// Says what sorting did: `sorted`, unless all names point to the same folder.
static void saySorted(State *st, const char *sorted) {
  st->tip =
      st->imp->session().folders.empty() ? "The names point to one folder only: the tracks stay as they are." : sorted;
}

// "Sort" (see sorting.h).
void sortNow(State *st) {
  st->closedFolders.clear();
  sortTracks(st);
  saySorted(st, "The tracks are sorted into DX, FX, MX and BG by their names (Cmd/Ctrl+Z undoes it).");
}

// "Sort the tracks now" (see sorting.h).
void sortByRules(State *st) {
  sortTracks(st);
  saySorted(st, "The tracks are sorted into the folders again.");
}

// "Unsort" (see sorting.h).
void unsort(State *st) {
  st->imp->clearFolders();
  st->closedFolders.clear();
  st->selTracks.clear();
  st->closePopovers();
  st->edited = true;
  buildRows(st);
  st->tip = "Unsorted: no folders, the tracks in the AAF's order (Cmd/Ctrl+Z brings the folders back).";
}

// "Sub groups" (see sorting.h).
void toggleSubFolders(State *st) {
  const bool on = st->opt->subFolders = !st->opt->subFolders;
  const std::vector<Folder> &folders = st->imp->session().folders;
  if (!st->opt->folders || folders.empty()) {
    st->tip = on ? "Sub groups on: Sort also makes folders for numbered groups like FX A 1, FX A 2."
                 : "Sub groups off: Sort makes DX, FX, MX and BG only.";
    return;
  }
  st->closedFolders.clear();
  sortTracks(st);
  int subs = 0;
  for (auto &f : folders) subs += !f.parent.empty();
  if (!on) st->tip = "Sub groups off: sorted into DX, FX, MX and BG only (Cmd/Ctrl+Z undoes it).";
  else if (subs)
    st->tip = strprintf("Sorted again: %d group%s got a folder of their own (Cmd/Ctrl+Z undoes it).", subs,
                        subs == 1 ? "" : "s");
  else st->tip = "No numbered groups found (like FX A 1, FX A 2): the folders stay as they are.";
}

} // namespace olaaf
