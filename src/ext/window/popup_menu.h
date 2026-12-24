// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Building a popup menu entry by entry, with UTF-8 text on every system.

#pragma once
#include <string>

#include "../theme.h"

namespace olaaf {

// The name of the system's file browser, for "Show in ..." menu entries.
#ifdef _WIN32
const char *const kShowIn = "Show in Explorer";
#elif defined(__APPLE__)
const char *const kShowIn = "Show in Finder";
#else
const char *const kShowIn = "Show in the file manager";
#endif

// Adds an entry (UTF-8 text) to the end of a popup menu, grayed out when not enabled.
void menuAdd(HMENU m, int id, const std::string &text, bool enabled);

// Adds a separator to the end of a popup menu.
inline void menuSep(HMENU m) { InsertMenu(m, GetMenuItemCount(m), MF_BYPOSITION | MF_SEPARATOR, 0, NULL); }

} // namespace olaaf
