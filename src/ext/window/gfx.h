// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Drawing in layout pixels: shapes, smooth lines, symbols and text on a device context. Nothing here knows about the
// import.

#pragma once
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "../theme.h"

namespace olaaf {

// A solid brush for many fills in one color, deleted with this object.
class Brush {
public:
  explicit Brush(COLORREF c) : brush_(CreateSolidBrush(c)) {}
  ~Brush() { DeleteObject(brush_); }
  Brush(const Brush &) = delete;
  Brush &operator=(const Brush &) = delete;
  operator HBRUSH() const { return brush_; }

private:
  HBRUSH brush_;
};

// A pen for many lines in one color, deleted with this object. The width is in device pixels.
class Pen {
public:
  explicit Pen(COLORREF c, int width = 1) : pen_(CreatePen(PS_SOLID, width, c)) {}
  ~Pen() { DeleteObject(pen_); }
  Pen(const Pen &) = delete;
  Pen &operator=(const Pen &) = delete;
  operator HPEN() const { return pen_; }

private:
  HPEN pen_;
};

// Drawing in layout pixels: every call scales by `s` and shifts by the origin, so the painting code never deals with
// device pixels.
struct Gfx {
  HDC dc;
  double s;
  double ox = 0, oy = 0;
  int S(double v) const { return (int)std::lround(v * s); } // a length

  // A position on x or y, and a rectangle, in device pixels.
  int X(double v) const { return (int)std::lround(v * s + ox); }
  int Y(double v) const { return (int)std::lround(v * s + oy); }
  RECT R(double l, double t, double r, double b) const { return {(LONG)X(l), (LONG)Y(t), (LONG)X(r), (LONG)Y(b)}; }

  // Fills a rectangle.
  void fill(double l, double t, double r, double b, COLORREF c) const;
  void fill(double l, double t, double r, double b, const Brush &brush) const;

  // Draws a rectangle with a 1 px border.
  void box(double l, double t, double r, double b, COLORREF line, COLORREF in) const;

  // Draws one line of text, vertically centered in the rectangle and shortened with an ellipsis when it does not fit.
  void text(HFONT f, COLORREF c, const std::string &str, double l, double t, double r, double b, int align) const;

  // Text placed by its baseline (layout y), for type that must line up with a graphic.
  void textBase(HFONT f, COLORREF c, const std::string &str, double x, double baseline) const;

  // Returns the width of a text in layout pixels.
  double width(HFONT f, const std::string &str) const;

  // Draws a straight line.
  void line(double x1, double y1, double x2, double y2, COLORREF c, double width = 1) const;
  void line(double x1, double y1, double x2, double y2, const Pen &pen) const;

  // Rounded rectangles, filled and with a 1 px border, smooth on Windows and macOS (round.h).
  void rfill(double l, double t, double r, double b, double rad, COLORREF c) const;
  void rbox(double l, double t, double r, double b, double rad, COLORREF line, COLORREF in) const;

  // A smooth (anti-aliased, sub-pixel) filled polygon.
  void polyAA(const std::vector<std::pair<double, double>> &pts, COLORREF c) const;

  // A filled polygon on whole pixels, for small sharp symbols.
  void poly(const std::vector<std::pair<double, double>> &pts, COLORREF c) const;

  // A filled circle, as a 24-sided polygon.
  void disc(double cx, double cy, double r, COLORREF c) const;

  // The few symbols the UI font has no glyph for, drawn so they look the same everywhere.
  // Returns false for anything else (then it is plain text).
  bool icon(const std::string &glyph, double cx, double cy, COLORREF c, COLORREF bg) const;

  // The check mark of a 16 x 16 box at x, y: two filled strokes drawn the same way as the box (smooth fill), so it
  // sits in the middle on every system. Lines were rounded differently on each.
  // Why (2026-11-25, commit 3775787): check marks drawn as lines sat off center on macOS; filled shapes like their
  // boxes are centered everywhere.
  void check(double x, double y, COLORREF c) const;
};

// Creates the UI font (Mulish, or Red Hat Mono with `mono`; both embedded) at a layout size, scaled for the window.
HFONT makeFont(double px, bool bold, double scale, bool mono = false);

static const double kPi = 3.14159265358979323846;

// Splits text into at most maxLines lines that fit `width` (at spaces, _ - . or anywhere if needed); *cut is set when
// the last line had to be shortened.
std::vector<std::string> fitLines(const Gfx &g, HFONT f, const std::string &text, double width, int maxLines,
                                  bool *cut);

} // namespace olaaf
