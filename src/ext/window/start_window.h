// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The start window. Shown when OLAAF opens: what it does in three steps, which file type, the AAFs opened before and
// one button to choose the file. It uses the same State and drawing helpers as the import window, at its own layout
// size.

#pragma once
#include "../theme.h"

namespace olaaf {

// Returns the start window, or nullptr when it is not open.
HWND startWindowHwnd();

} // namespace olaaf
