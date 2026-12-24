// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Putting text on the system's clipboard, such as an event's path from the right-click menu.

#pragma once
#include <string>

#include "theme.h"

namespace olaaf {

void copyTextToClipboard(HWND hwnd, const std::string &text);

} // namespace olaaf
