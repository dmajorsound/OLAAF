// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The choices made for each AAF, kept in REAPER's extension settings so that they are there when the AAF is opened
// again.

#pragma once
#include <string>

namespace olaaf {

// Returns the choices stored for an AAF, or an empty string. `name` is the file name from choicesFileName.
std::string loadChoicesSetting(const std::string &name);

// Stores the choices for an AAF and forgets the AAFs that were not opened for the longest time.
void saveChoicesSetting(const std::string &name, const std::string &text);

// OLAAF up to 1.0.2 kept peaks, unpacked audio and choices in <REAPER resource folder>/OLAAF. The choices move into
// the settings, then the folder is deleted, so nothing of OLAAF stays in REAPER's own folders.
void moveOldOlaafFolder();

} // namespace olaaf
