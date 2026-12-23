// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What the user gets to read after an import: the message box and the report file.

#pragma once
#include <string>

#include "aaf_set.h"

namespace olaaf {

// Returns the summary shown after an import: the AAF's name and origin, how many tracks and clips came in, what
// happened to the media, which files are missing, where the report is, and up to eight notes from the reading.
std::string importSummary(const Session &session, const ImportResult &result);

// Writes a readable report of the import next to the REAPER project, or into the audio folder while the project is
// not saved yet. Returns its path.
std::string writeReport(AafSet &aafs, const ImportResult &result);

} // namespace olaaf
