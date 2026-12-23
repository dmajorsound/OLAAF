// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Finding the clickable area or event under the mouse, and the modifier keys.

#include "hit_test.h"

#include <vector>

#include "state.h"

namespace olaaf {

// Returns the clickable area under device x, y, or nullptr. The last one painted is on top, so the search runs
// backwards.
const Hit *hitAt(State *st, int x, int y) {
  for (auto it = st->hits.rbegin(); it != st->hits.rend(); ++it) {
    POINT p = {x, y};
    if (PtInRect(&it->r, p)) return &*it;
  }
  return nullptr;
}

// Returns the event under device x, y inside the lanes, or nullptr.
const ClipHit *clipAt(State *st, int x, int y) {
  POINT p = {x, y};
  if (!PtInRect(&st->lanesRc, p)) return nullptr;
  for (auto it = st->clipHits.rbegin(); it != st->clipHits.rend(); ++it)
    if (PtInRect(&it->r, p)) return &*it;
  return nullptr;
}

// Returns the selected clip ids.
std::vector<int> selection(State *st) { return std::vector<int>(st->sel.begin(), st->sel.end()); }

} // namespace olaaf
