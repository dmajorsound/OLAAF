// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The import window: painting it from its parts, its window procedure, and opening and closing it.

#pragma once
#include "../theme.h"
#include "state.h"

namespace olaaf {

// Paints the whole import dialog, from the bottom layer up: the bars and the arrange window, then the questions,
// popovers and panels, the footer, help, the look menu and the stereo meter on top.
void paintImportWindow(State *st, HDC dc);

// Returns the state of the import window that is open, or nullptr.
State *openImportState();

// Closes the window: modal -> EndDialog, modeless -> destroy it, then hand the result on.
void closeDialog(State *st, bool accepted);

} // namespace olaaf
