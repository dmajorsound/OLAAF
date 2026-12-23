// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The OLAAF mark, name and version at the top left, and the look menu that opens under it.

#include "brand.h"

#include <algorithm>
#include <string>
#include <utility>

#include "../theme.h"
#include "../update.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// Draws the look menu (System, Dark, Light) under the OLAAF logo, in the import and the start window; a click on the
// logo opens it.
void paintThemeMenu(State *st, const Gfx &g) {
  static const char *names[3] = {"System", "Dark", "Light"};
  static const char *tips[3] = {"Follows the colors of your REAPER theme.", "OLAAF's own dark look.",
                                "A white interface."};
  double w = 190, rh = 30, h = 3 * rh + 40;
  double l = 10, r = l + w, t = kTopH - 8, b = t + h;
  g.rfill(l - 1, t + 2, r + 3, b + 5, 10, shadowColor());
  g.rbox(l, t, r, b, 10, kLine, kPop);
  addHit(st, l, t, r, b, H_THEME_BG, 0);
  g.text(st->fSmall, kMute, "Interface", l + 14, t + 8, r - 10, t + 30, DT_LEFT);
  for (int i = 0; i < 3; i++) {
    double y = t + 32 + i * rh;
    bool cur = themeMode() == i;
    if (cur) g.rfill(l + 6, y, r - 6, y + rh, 6, kBlueSoft);
    if (cur) g.check(l + 12, y + 7, kBlue);
    g.text(st->fBody, kInk, names[i], l + 36, y, r - 10, y + rh, DT_LEFT);
    addHit(st, l + 6, y, r - 6, y + rh, H_THEME_PICK, i, tips[i]);
  }
}

// A pick from the look menu: the look changes at once and is kept for both windows.
void pickTheme(State *st, int m) {
  m = m < 0 || m > 2 ? 0 : m;
  setThemeMode(m);
  static const char *keys[3] = {"system", "dark", "light"};
  if (st->host && st->host->setSetting) st->host->setSetting("theme", keys[m]);
  else if (st->start && st->start->saveTheme) st->start->saveTheme(keys[m]);
  st->themeMenu = false;
}

// Draws the OLAAF mark, the name and the version at the top left, centered on `mid`.
static void paintBrand(State *st, const Gfx &g, double mid) {
  // Dark tile like the Ahh! and Alfred icons, in light and dark mode alike.
  const COLORREF tile = RGB(0x20, 0x21, 0x25);
  g.rbox(16, mid - 15, 46, mid + 15, 7, RGB(0x3A, 0x3B, 0x41), tile);
  { // the mark: two events of an edit and a paper plane landing (drawn on a 120 grid, 30 units here)
    auto clip = [&](double x, double y, double w, double h, double fi, double fo) {
      const double k = 0.25, ox0 = 16, oy0 = mid - 15;
      g.polyAA({{ox0 + x * k, oy0 + (y + h) * k},
                {ox0 + (x + fi) * k, oy0 + y * k},
                {ox0 + (x + w - fo) * k, oy0 + y * k},
                {ox0 + (x + w) * k, oy0 + (y + h) * k}},
               kWhiteFixed);
    };

    // A paper plane coming in to land on the tracks (the AAFUGO mark has one taking off).
    auto pt = [&](double x, double y) { return std::make_pair(16 + x * 0.25, mid - 15 + y * 0.25); };

    // The touchdown point: a blue ring under the plane's nose and a mint dot on it, as on the Ahh! icon.
    auto [tx, ty] = pt(80, 46);
    g.rfill(tx - 2.7, ty - 2.7, tx + 2.7, ty + 2.7, 2.7, RGB(0x63, 0x8F, 0xBE));
    g.rfill(tx - 1.8, ty - 1.8, tx + 1.8, ty + 1.8, 1.8, tile);
    g.polyAA({pt(80, 46), pt(32, 22), pt(54, 24)}, kWhiteFixed);
    g.polyAA({pt(80, 46), pt(54, 24), pt(53, 9)}, RGB(0xC9, 0xCC, 0xD3));
    clip(46, 52, 52, 16, 12, 12);
    clip(22, 74, 40, 16, 0, 10);
    g.rfill(tx - 1.1, ty - 1.1, tx + 1.1, ty + 1.1, 1.1, RGB(0x9D, 0xEB, 0xC0)); // touchdown: the mint dot
  }
  g.textBase(st->fWord, kInk, "OLAAF", 56, mid - 15 + 20 * 0.705);
  g.textBase(st->fTiny, kMute, "V " OLAAF_VERSION_STRING, 57, mid + 15);
}

double paintBrandButton(State *st, const Gfx &g, double mid, std::string tip) {
  const double right = 56 + std::max(60.0, std::min(90.0, g.width(st->fWord, "OLAAF")));
  if (st->themeMenu) g.rbox(10, mid - 21, right + 6, mid + 21, 8, kBlue, kBlueSoft); // the menu is open
  addHit(st, 10, mid - 21, right + 6, mid + 21, H_THEME, 0, std::move(tip));
  paintBrand(st, g, mid);
  return right;
}

} // namespace olaaf
