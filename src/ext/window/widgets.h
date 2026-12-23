// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The window's fonts and zoom, and the controls that register themselves as clickable areas: check boxes and buttons.

#pragma once
#include <string>

#include "gfx.h"
#include "state.h"

namespace olaaf {

// Creates all the window's fonts for the current scale.
void makeFonts(State *st);

// Deletes the window's fonts.
void freeFonts(State *st);

// Works out the zoom and the centered origin for the window's current size, and makes new fonts when the scale changed.
void relayout(State *st);

// Converts a rectangle from layout to device pixels.
RECT devRect(State *st, double l, double t, double r, double b);

// Registers a clickable area (in layout pixels) with its id, index and hint.
void addHit(State *st, double l, double t, double r, double b, int id, int idx, std::string tip = {});

// Draws a 16 x 16 checkbox and registers it, with a little extra room around it for the mouse.
void checkbox(State *st, const Gfx &g, double x, double y, bool on, int id, int idx, std::string tip);

// Draws a button and registers it when enabled.
void button(State *st, const Gfx &g, double l, double t, double r, double b, const std::string &label, int id, int idx,
            std::string tip, bool primary = false, bool enabled = true, bool active = false);

} // namespace olaaf
