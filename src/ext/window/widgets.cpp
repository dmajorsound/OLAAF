// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The window's fonts and zoom, and the controls that register themselves as clickable areas: check boxes and buttons.

#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"

namespace olaaf {

// Creates all the window's fonts for the current scale.
void makeFonts(State *st) {
  double s = st->scale;
  st->fClip = makeFont(10, false, s);
  st->fTag = makeFont(10.5, false, s);
  st->fBody = makeFont(12.5, false, s);
  st->fBold = makeFont(13, true, s);
  st->fSmall = makeFont(11, false, s);
  st->fSec = makeFont(11, false, s); // section labels: plain, not spaced capitals
  st->fMono = makeFont(14, true, s, true);
  st->fMonoBig = makeFont(21, false, s, true);
  st->fMonoSmall = makeFont(10.5, false, s, true);
  st->fHead = makeFont(15, true, s);
  st->fWord = makeFont(20, true, s);
  st->fHero = makeFont(28, true, s);
  st->fKey = makeFont(11.5, true, s); // key caps: the text face, quieter than mono
  st->fName = makeFont(11.5, false, s);
  st->fTiny = makeFont(9.5, false, s);
  st->fMicro = makeFont(8.5, false, s);
}

// Deletes the window's fonts.
void freeFonts(State *st) {
  HFONT *fs[] = {&st->fClip, &st->fTag,     &st->fBody,      &st->fBold, &st->fSmall, &st->fSec,
                 &st->fMono, &st->fMonoBig, &st->fMonoSmall, &st->fHead, &st->fWord,  &st->fKey,
                 &st->fName, &st->fTiny,    &st->fMicro,     &st->fHero};
  for (HFONT *f : fs) {
    if (*f) DeleteObject(*f);
    *f = nullptr;
  }
}

// The layout is drawn at a fixed size and zoomed to the window: everything, type included, grows with the
// window. The zoomed layout is centered in the window.
// Works out the zoom and the centered origin for the window's current size, and makes new fonts when the scale
// changed.
void relayout(State *st, double width, double height) {
  RECT cr;
  GetClientRect(st->hwnd, &cr);
  double zx = cr.right / (width * st->base), zy = cr.bottom / (height * st->base);
  double zoom = std::max(0.5, std::min(zx, zy));
  double scale = st->base * zoom;
  st->ox = std::max(0.0, std::floor((cr.right - width * scale) / 2));
  st->oy = std::max(0.0, std::floor((cr.bottom - height * scale) / 2));
  if (std::fabs(scale - st->scale) > 1e-6 || !st->fBody) {
    st->scale = scale;
    freeFonts(st);
    makeFonts(st);
    if (st->tcEdit) SendMessage(st->tcEdit, WM_SETFONT, (WPARAM)st->fBody, 0);
  }
}

Gfx beginPaint(State *st, HDC dc) {
  st->hits.clear();
  RECT all;
  GetClientRect(st->hwnd, &all);
  HBRUSH brush = CreateSolidBrush(kFace);
  FillRect(dc, &all, brush);
  DeleteObject(brush);
  return {dc, st->scale, st->ox, st->oy};
}

// Converts a rectangle from layout to device pixels.
RECT devRect(State *st, double l, double t, double r, double b) {
  return {(LONG)std::lround(l * st->scale + st->ox), (LONG)std::lround(t * st->scale + st->oy),
          (LONG)std::lround(r * st->scale + st->ox), (LONG)std::lround(b * st->scale + st->oy)};
}

// Registers a clickable area (in layout pixels) with its id, index and hint.
void addHit(State *st, double l, double t, double r, double b, int id, int idx, std::string tip) {
  Hit h;
  h.r = devRect(st, l, t, r, b);
  h.id = id;
  h.idx = idx;
  h.tip = std::move(tip);
  st->hits.push_back(std::move(h));
}

COLORREF shadowColor() { return mixColor(kFace, RGB(0, 0, 0), darkTheme() ? 0.35 : 0.10); }

void popover(State *st, const Gfx &g, double l, double t, double r, double b, double radius, int id, COLORREF line,
             std::string tip) {
  g.rfill(l - 1, t + 2, r + 3, b + 6, radius, shadowColor());
  g.rbox(l, t, r, b, radius, line, kPop);
  addHit(st, l, t, r, b, id, 0, std::move(tip));
}

// Draws a 16 x 16 checkbox and registers it, with a little extra room around it for the mouse.
void checkbox(State *st, const Gfx &g, double x, double y, bool on, int id, int idx, std::string tip) {
  if (on) {
    g.rfill(x, y, x + 16, y + 16, 4, kBlue);
    g.check(x, y, kWhite);
  } else g.rbox(x, y, x + 16, y + 16, 4, theme().empty, kPanel);
  addHit(st, x - 4, y - 4, x + 20, y + 20, id, idx, std::move(tip));
}

// Draws a button and registers it when enabled. `primary` is the blue one; `active` shows a button that is switched
// on. Labels that are one of Gfx::icon's symbols are drawn as that symbol.
void button(State *st, const Gfx &g, double l, double t, double r, double b, const std::string &label, int id, int idx,
            std::string tip, bool primary, bool enabled, bool active) {
  double rad = std::min(8.0, (b - t) / 2);
  if (primary) {
    g.rfill(l, t, r, b, rad, enabled ? kBlue : kLine);
    g.text(st->fBold, enabled ? kWhite : kMute, label, l, t, r, b, DT_CENTER);
  } else {
    g.rbox(l, t, r, b, rad, active ? kBlue : kLine, active ? kBlueSoft : kPanel);
    if (!g.icon(label, (l + r) / 2, (t + b) / 2, enabled ? kInk : kMute, kPanel))
      g.text(st->fBody, enabled ? kInk : kMute, label, l, t, r, b, DT_CENTER);
  }
  if (enabled) addHit(st, l, t, r, b, id, idx, std::move(tip));
}

} // namespace olaaf
