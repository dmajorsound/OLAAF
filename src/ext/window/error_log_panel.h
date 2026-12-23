// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The error log in the windows: the note on top, the popover with the entries and its buttons.
//
// While the error log has entries, a note sits on top of both windows: a dot and "Error log" with the number of
// entries. Only serious problems make it red, and its dot blinks only while a serious one has not been looked at yet;
// minor entries leave it gray and still, so they do not distract from the work. A click opens a popover with the
// newest entries, from where the log is saved as a file or sent to support (see errorlog.h).

#pragma once
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Draws the error log note with its right edge at `right`, centered on `mid`.
double paintLogNote(State *st, const Gfx &g, double right, double mid);

// Draws the error log popover under the note: the newest entries, Clear log, Save as and Send to support.
void paintLogPopover(State *st, const Gfx &g, double maxR);

// Handles a click on the error log note or in its popover.
bool logClick(State *st, int id);

// Called on the log timer, in both windows: blinks the dot while there are unseen entries, and repaints when entries
// arrive or are cleared.
void logTick(State *st);

} // namespace olaaf
