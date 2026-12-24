// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What is drawn inside an event or a lane: the waveform, the fades and the volume and pan automation.

#pragma once
#include "../theme.h"
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws a track's automation over its lane.
void paintAutomation(State *st, const Gfx &g, const Track &tr, double y, double spp, int mask, bool always);

// Draws a fade as REAPER does: the curve, and the part it takes away shaded. a to b is where the fade runs (layout x,
// may lie outside the view); `in` is a fade in.
void paintFade(const Gfx &g, double a, double b, double y0, double y1, int shape, bool in, bool shade, COLORREF shadeC,
               COLORREF lineC, bool shadeBelow = false);

// The waveform of one event: one lane per channel for mono and stereo (two small waveforms for L+R), multichannel
// events as one combined lane.
void paintWave(State *st, const Gfx &g, const Clip &c, double l, double t, double r, double b, double clipX, double spp,
               COLORREF col);

} // namespace olaaf
