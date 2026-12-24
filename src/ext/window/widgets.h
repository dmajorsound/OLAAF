// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The window's fonts and zoom, and the controls that register themselves as clickable areas: check boxes and buttons.

#pragma once
#include <string>

#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"

namespace olaaf {

// Creates all the window's fonts for the current scale.
void makeFonts(State *st);

// Deletes the window's fonts.
void freeFonts(State *st);

// Works out the zoom and the centered origin for the window's current size, and makes new fonts when the scale changed.
// `width` and `height` are the size the window is laid out at.
void relayout(State *st, double width = W, double height = H);

// Starts painting the window: forgets the clickable areas of the last time and fills the background.
Gfx beginPaint(State *st, HDC dc);

// Converts a rectangle from layout to device pixels.
RECT devRect(State *st, double l, double t, double r, double b);

// Registers a clickable area (in layout pixels) with its id, index and hint.
void addHit(State *st, double l, double t, double r, double b, int id, int idx, std::string tip = {});

// Returns the color of the soft shadow under popovers.
COLORREF shadowColor();

// Draws the empty panel of a popover with its shadow and registers it as `id`, so clicks on it do not reach what is
// under it.
void popover(State *st, const Gfx &g, double l, double t, double r, double b, double radius, int id,
             COLORREF line = kLine, std::string tip = {});

// Draws a 16 x 16 checkbox and registers it, with a little extra room around it for the mouse.
void checkbox(State *st, const Gfx &g, double x, double y, bool on, int id, int idx, std::string tip);

// Draws a button and registers it when enabled.
void button(State *st, const Gfx &g, double l, double t, double r, double b, const std::string &label, int id, int idx,
            std::string tip, bool primary = false, bool enabled = true, bool active = false);

} // namespace olaaf
