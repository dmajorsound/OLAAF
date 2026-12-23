// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Drawing in layout pixels: shapes, smooth lines, symbols and text on a device context. Nothing here knows about the
// import.

#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "../fonts.h"
#include "../round.h"
#include "../theme.h"

namespace olaaf {

// Fills a rectangle.
void Gfx::fill(double l, double t, double r, double b, COLORREF c) const { fill(l, t, r, b, Brush(c)); }

void Gfx::fill(double l, double t, double r, double b, const Brush &brush) const {
  RECT rc = R(l, t, r, b);
  FillRect(dc, &rc, brush);
}

// Draws a rectangle with a 1 px border.
void Gfx::box(double l, double t, double r, double b, COLORREF line, COLORREF in) const {
  fill(l, t, r, b, line);
  RECT rc = {X(l) + 1, Y(t) + 1, X(r) - 1, Y(b) - 1};
  FillRect(dc, &rc, Brush(in));
}

// Draws one line of text, vertically centered in the rectangle and shortened with an ellipsis when it does not fit.
void Gfx::text(HFONT f, COLORREF c, const std::string &str, double l, double t, double r, double b, int align) const {
  HGDIOBJ old = SelectObject(dc, f);
  SetTextColor(dc, c);
  SetBkMode(dc, TRANSPARENT);
  RECT rc = R(l, t, r, b);
  olDrawText(dc, str.c_str(), &rc, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
  SelectObject(dc, old);
}

// Text placed by its baseline (layout y), for type that must line up with a graphic.
void Gfx::textBase(HFONT f, COLORREF c, const std::string &str, double x, double baseline) const {
  HGDIOBJ old = SelectObject(dc, f);
  TEXTMETRIC tm;
  memset(&tm, 0, sizeof(tm));
  GetTextMetrics(dc, &tm);
  int asc = tm.tmAscent > 0 ? tm.tmAscent : S(12);
  int hgt = tm.tmHeight > 0 ? tm.tmHeight : asc + asc / 4;
  SetTextColor(dc, c);
  SetBkMode(dc, TRANSPARENT);
  RECT rc = {X(x), Y(baseline) - asc, X(x) + S(600), Y(baseline) - asc + hgt};
  olDrawText(dc, str.c_str(), &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old);
}

// Returns the width of a text in layout pixels.
double Gfx::width(HFONT f, const std::string &str) const {
  HGDIOBJ old = SelectObject(dc, f);
  RECT rc = {0, 0, 4000, 100};
  olDrawText(dc, str.c_str(), &rc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old);
  return (rc.right - rc.left) / s;
}

// Draws a straight line.
void Gfx::line(double x1, double y1, double x2, double y2, COLORREF c, double width) const {
  line(x1, y1, x2, y2, Pen(c, std::max(1, S(width))));
}

void Gfx::line(double x1, double y1, double x2, double y2, const Pen &pen) const {
  HGDIOBJ old = SelectObject(dc, (HPEN)pen);
  MoveToEx(dc, X(x1), Y(y1), NULL);
  LineTo(dc, X(x2), Y(y2));
  SelectObject(dc, old);
}

// Rounded rectangles, filled and with a 1 px border, smooth on Windows and macOS (round.h).
void Gfx::rfill(double l, double t, double r, double b, double rad, COLORREF c) const {
  olRoundFill(dc, l * s + ox, t * s + oy, r * s + ox, b * s + oy, rad * s, c);
}

// The border is a filled shape in the line color with a smaller one on top.
void Gfx::rbox(double l, double t, double r, double b, double rad, COLORREF line, COLORREF in) const {
  rfill(l, t, r, b, rad, line);
  double i = 1.0 / s;
  rfill(l + i, t + i, r - i, b - i, std::max(0.0, rad - i), in);
}

// A smooth (anti-aliased, sub-pixel) filled polygon.
void Gfx::polyAA(const std::vector<std::pair<double, double>> &pts, COLORREF c) const {
  std::vector<double> xy;
  for (auto &q : pts) {
    xy.push_back(q.first * s + ox);
    xy.push_back(q.second * s + oy);
  }
  olPolyFill(dc, xy.data(), (int)pts.size(), c);
}

// A filled polygon on whole pixels, for small sharp symbols.
void Gfx::poly(const std::vector<std::pair<double, double>> &pts, COLORREF c) const {
  std::vector<POINT> p;
  for (auto &q : pts) p.push_back({(LONG)X(q.first), (LONG)Y(q.second)});
  HPEN pen = CreatePen(PS_SOLID, 1, c);
  HBRUSH br = CreateSolidBrush(c);
  HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, br);
  Polygon(dc, p.data(), (int)p.size());
  SelectObject(dc, op);
  SelectObject(dc, ob);
  DeleteObject(pen);
  DeleteObject(br);
}

// A filled circle, as a 24-sided polygon.
void Gfx::disc(double cx, double cy, double r, COLORREF c) const {
  std::vector<std::pair<double, double>> p;
  for (int i = 0; i < 24; i++) p.push_back({cx + r * std::cos(i * kPi / 12), cy + r * std::sin(i * kPi / 12)});
  poly(p, c);
}

// The few symbols the UI font has no glyph for, drawn so they look the same everywhere.
// Returns false for anything else (then it is plain text).
bool Gfx::icon(const std::string &glyph, double cx, double cy, COLORREF c, COLORREF bg) const {
  if (glyph == "\xe2\x96\xbe") { // small caret down
    poly({{cx - 4, cy - 2}, {cx + 4, cy - 2}, {cx, cy + 2.5}}, c);
  } else if (glyph == "\xe2\x96\xbc") { // down
    poly({{cx - 5, cy - 3}, {cx + 5, cy - 3}, {cx, cy + 4}}, c);
  } else if (glyph == "\xe2\x96\xb6") { // play
    poly({{cx - 4, cy - 6}, {cx + 6, cy}, {cx - 4, cy + 6}}, c);
  } else if (glyph == "\xe2\x96\xa0") { // stop
    fill(cx - 5, cy - 5, cx + 5, cy + 5, c);
  } else if (glyph == "\xe2\x96\xb2") { // up
    poly({{cx - 5, cy + 3}, {cx + 5, cy + 3}, {cx, cy - 4}}, c);
  } else if (glyph == "\xe2\x9c\x8e") { // pencil: body, then the tip
    poly({{cx - 2.6, cy + 4.6}, {cx + 3.6, cy - 1.6}, {cx + 5.6, cy + 0.4}, {cx - 0.6, cy + 6.6}}, c);
    poly({{cx + 4.4, cy - 2.8}, {cx + 5.6, cy - 4}, {cx + 7.6, cy - 2}, {cx + 6.4, cy - 0.8}}, c);
    poly({{cx - 2.6, cy + 4.6}, {cx - 0.6, cy + 6.6}, {cx - 4, cy + 8}}, c);
  } else if (glyph == "\xe2\x87\xa5") { // arrow to a bar: put on a track
    line(cx - 5, cy, cx + 2, cy, c, 1.5);
    poly({{cx + 0.5, cy - 3.5}, {cx + 4, cy}, {cx + 0.5, cy + 3.5}}, c);
    line(cx + 5.5, cy - 4.5, cx + 5.5, cy + 4.5, c, 1.5);
  } else if (glyph == "\xe2\x98\x80") { // sun
    disc(cx, cy, 3.2, c);
    for (int i = 0; i < 8; i++) {
      double a = i * kPi / 4;
      line(cx + 5 * std::cos(a), cy + 5 * std::sin(a), cx + 7 * std::cos(a), cy + 7 * std::sin(a), c, 1.2);
    }
  } else if (glyph == "\xe2\x98\xbe") { // moon: a disc with a disc of the background cut out
    disc(cx, cy, 6, c);
    disc(cx + 3.2, cy - 2.2, 5, bg);
  } else return false;
  return true;
}

// The check mark of a 16 x 16 box at x, y: two filled strokes drawn the same way as the box (smooth fill), so it
// sits in the middle on every system. Lines were rounded differently on each.
// Why (2026-11-25, commit 3775787): check marks drawn as lines sat off center on macOS; filled shapes like their
// boxes are centered everywhere.
void Gfx::check(double x, double y, COLORREF c) const {
  const double cx = x + 8, cy = y + 8, w = 1.05; // half the stroke width
  auto stroke = [&](double ax, double ay, double bx, double by) {
    double dx = bx - ax, dy = by - ay, l = std::sqrt(dx * dx + dy * dy);
    double nx = -dy / l * w, ny = dx / l * w, ex = dx / l * w * 0.5, ey = dy / l * w * 0.5;
    polyAA({{cx + ax + nx - ex, cy + ay + ny - ey},
            {cx + bx + nx + ex, cy + by + ny + ey},
            {cx + bx - nx + ex, cy + by - ny + ey},
            {cx + ax - nx - ex, cy + ay - ny - ey}},
           c);
  };
  stroke(-4.0, 0.2, -1.2, 3.0); // the short stroke
  stroke(-1.2, 3.0, 4.2, -3.4); // the long one
}

// Creates the UI font (Mulish, or Red Hat Mono with `mono`; both embedded) at a layout size, scaled for the window.
HFONT makeFont(double px, bool bold, double scale, bool mono) {
  const char *face = uiFontFace(mono); // Mulish / Red Hat Mono, embedded
  return CreateFont(-(int)std::lround(px * scale), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, face);
}

// Splits text into at most maxLines lines that fit `width` (at spaces, _ - . or anywhere if needed);
// *cut is set when the last line had to be shortened.
std::vector<std::string> fitLines(const Gfx &g, HFONT f, const std::string &text, double width, int maxLines,
                                  bool *cut) {
  std::vector<std::string> lines;
  if (cut) *cut = false;
  size_t i = 0;
  while (i < text.size() && (int)lines.size() < maxLines) {
    // Longest prefix (whole UTF-8 characters) that fits.
    size_t best = i, j = i;
    while (j < text.size()) {
      size_t k = j + 1;
      while (k < text.size() && ((unsigned char)text[k] & 0xC0) == 0x80) k++;
      if (g.width(f, text.substr(i, k - i)) > width) break;
      best = j = k;
    }
    if (best == i) best = i + 1;                                  // at least one character
    if (best < text.size() && (int)lines.size() + 1 < maxLines) { // break after a separator if there is one
      for (size_t k = best; k > i + 3; k--)
        if (strchr(" _-.", text[k - 1])) {
          best = k;
          break;
        }
    }
    if ((int)lines.size() + 1 == maxLines && best < text.size()) { // the last line: shorten with an ellipsis
      std::string l = text.substr(i, best - i);
      while (!l.empty() && g.width(f, l + "\xe2\x80\xa6") > width) {
        l.pop_back();
        while (!l.empty() && ((unsigned char)l.back() & 0xC0) == 0x80) l.pop_back();
      }
      lines.push_back(l + "\xe2\x80\xa6");
      if (cut) *cut = true;
      return lines;
    }
    lines.push_back(text.substr(i, best - i));
    i = best;
    while (i < text.size() && text[i] == ' ') i++;
  }
  return lines;
}

} // namespace olaaf
