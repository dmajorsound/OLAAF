// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The note about a newer OLAAF: drawing it, its click and its right-click menu, and following the download.

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the note about a newer OLAAF in the footer, as in every dmajorsound tool: a light red dot that blinks and
// "1.0.4 is out", right-aligned to `right`.
double paintUpdateNote(State *st, const Gfx &g, double right, double t, double b);

// A click on the update note: download and install (or install what is there, or try again).
void updateClick(State *st);

// A right-click on the update note: a menu with download and install, download only, the download folder and the
// release page.
void updateMenu(State *st, POINT screen);

// Called on the update check timer: shows the note once the check in the background has found a newer OLAAF.
void updateCheckTick(State *st);

// Called on the blink timer: the dot of the update note goes on or off.
void updateBlinkTick(State *st);

// Called on the download timer: repaints the percentage, and stops the timers once the download is there or failed.
void updatePoll(State *st);

} // namespace olaaf
