// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The system's own dialogs for choosing a folder and for saving a text file.

#pragma once
#include <string>

#include "../theme.h"

namespace olaaf {

// Shows the system's folder chooser (SWELL's on macOS and Linux, the shell's on Windows).
bool pickFolder(HWND parent, const char *title, const std::string &start, std::string *out);

// Shows the system's save dialog for a text file, opening in `dir` with `name` filled in.
bool pickSaveFile(HWND parent, const char *title, const std::string &dir, const std::string &name, std::string *out);

} // namespace olaaf
