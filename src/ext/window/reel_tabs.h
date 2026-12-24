// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Switching between the AAF tabs, and putting back the choices of the last import.

#pragma once
#include "../dialog.h"
#include "state.h"

namespace olaaf {

// The options every reel shares (not where it lands, its .L / .R setting or its picture).
void copyShared(const ImportOptions &from, ImportOptions &to);

// Sets up the view of an AAF that is shown for the first time: its last choices back and its whole edit in view.
void showFirstTime(State *st);

// Shows another AAF's tab: keeps the shown one's view, undo steps and options, then shows the other one as it was left
// (or fresh the first time).
void switchReel(State *st, int to);

} // namespace olaaf
