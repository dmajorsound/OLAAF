// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The list of missing media, with buttons to locate them.

#include "missing_panel.h"

#include <algorithm>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "session_info.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// Draws the list of missing files with a Locate button for each; it closes by itself once nothing is missing.
void paintMissing(State *st, const Gfx &g) {
  Session &s = st->imp->session();
  std::vector<int> miss = missingMedia(st);
  if (miss.empty()) {
    st->missingOpen = false;
    return;
  }
  const size_t shown = std::min<size_t>(miss.size(), kMissRows);
  const bool scrolls = miss.size() > shown;
  int maxScroll = (int)(miss.size() - shown);
  st->missScroll = std::max(0, std::min(st->missScroll, maxScroll));
  double w = 560, rowH = 40, h = 64 + shown * rowH + (scrolls ? 22 : 0) + 52;
  double l = st->missingX > 0 ? st->missingX : kL, t = kTopH - 6;
  if (l + w > kR) l = kR - w;
  g.rfill(l - 1, t + 2, l + w + 3, t + h + 6, 12, mixColor(kFace, RGB(0, 0, 0), olaaf::darkTheme() ? 0.35 : 0.10));
  g.rbox(l, t, l + w, t + h, 12, kLine, kPop);
  addHit(st, l, t, l + w, t + h, H_MISS_BG, 0);
  g.text(st->fBold, kInk, strprintf("%zu media file%s missing", miss.size(), miss.size() == 1 ? "" : "s"), l + 16,
         t + 12, l + w - 16, t + 32, DT_LEFT);
  g.text(st->fSmall, kMute, "Locate one file and OLAAF also looks for the others in its folder.", l + 16, t + 32,
         l + w - 60, t + 50, DT_LEFT);
  button(st, g, l + w - 44, t + 12, l + w - 16, t + 40, "\xc3\x97", H_MISS_CLOSE, 0, "Close (Esc).");
  double y = t + 58, listTop = y;
  const double rowR = l + w - (scrolls ? 30 : 16); // room for the scroll bar
  for (size_t k = 0; k < shown; k++) {
    size_t i = (size_t)st->missScroll + k;
    const Media &m = s.media[(size_t)miss[i]];
    std::string where = uriToPath(m.originalUri); // "Avid%20MediaFiles" -> "Avid MediaFiles"
    g.text(st->fBody, kInk, m.name.empty() ? baseName(where) : m.name, l + 16, y + 2, rowR - 94, y + 20, DT_LEFT);
    g.text(st->fSmall, kMute, shortPath(where, 68), l + 16, y + 20, rowR - 94, y + 36, DT_LEFT);
    button(st, g, rowR - 84, y + 6, rowR, y + 32, "Locate\xe2\x80\xa6", H_MISS_PICK, miss[i],
           "Choose this file. Its folder is searched for the other missing files too.");
    y += rowH;
    if (k + 1 < shown) g.fill(l + 16, y - 1, rowR, y, mixColor(kPop, kInk, 0.08));
  }
  if (scrolls) {
    // The bar: click above or below the thumb to page, the wheel scrolls.
    double bx0 = l + w - 20, bx1 = l + w - 12, by0 = listTop + 4, by1 = y - 4;
    g.rfill(bx0, by0, bx1, by1, 4, mixColor(kPop, kInk, 0.08));
    double th = std::max(24.0, (by1 - by0) * shown / miss.size());
    double ty = by0 + (by1 - by0 - th) * st->missScroll / std::max(1, maxScroll);
    g.rfill(bx0, ty, bx1, ty + th, 4, theme().thumb);
    addHit(st, bx0 - 4, by0, bx1 + 4, ty, H_MISS_PAGE, -1, "Scroll up (or use the mouse wheel).");
    addHit(st, bx0 - 4, ty + th, bx1 + 4, by1, H_MISS_PAGE, 1, "Scroll down (or use the mouse wheel).");
    g.text(st->fSmall, kMute,
           strprintf("%d\xe2\x80\x93%d of %zu \xc2\xb7 scroll for the others", st->missScroll + 1,
                     st->missScroll + (int)shown, miss.size()),
           l + 16, y, l + w - 16, y + 20, DT_LEFT);
    y += 22;
  }
  g.fill(l + 16, y + 6, l + w - 16, y + 7, kLine);
  button(
      st, g, l + 16, y + 16, l + 196, y + 42, "Search for files\xe2\x80\xa6", H_LOCATE, 0,
      "Choose a folder that holds media. All its subfolders are searched, and OLAAF remembers it for the next import.");
  g.text(st->fSmall, kMute, "Missing files come in as offline items.", l + 210, y + 16, l + w - 16, y + 42, DT_LEFT);
}

} // namespace olaaf
