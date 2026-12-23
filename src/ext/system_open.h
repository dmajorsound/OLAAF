// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Handing something to the system: open an address or a file with the program meant for it, or show a file in the file
// browser. No shell is involved anywhere, so a path or an address stays one argument whatever it holds.

#pragma once
#include <string>

namespace olaaf {

// Opens an address or a file with the program the system uses for it. The caller checks addresses first (see
// openWebPage).
void openWithSystem(const std::string &target);

// Shows the file in the Finder (macOS) or Explorer (Windows), selected. On Linux the folder that holds it is opened.
void revealInFileBrowser(const std::string &path);

} // namespace olaaf
