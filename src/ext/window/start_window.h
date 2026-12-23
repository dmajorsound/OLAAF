// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The start window. Shown when OLAAF opens: what it does in three steps, which file type, the AAFs opened before and
// one button to choose the file. It uses the same State and drawing helpers as the import window, at its own layout
// size.

#pragma once
#include "../theme.h"
#include "state.h"

namespace olaaf {

// Works out the start window's zoom and centered origin for its size, and makes new fonts when the scale changed.
void relayoutStart(State *st);

// Paints the start window: the brand, the three steps, the recent AAFs, the button and the footer.
void paintStart(State *st, HDC dc);

// Returns the start window, or nullptr when it is not open.
HWND startWindowHwnd();

} // namespace olaaf
