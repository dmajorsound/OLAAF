// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Building the import in the open REAPER project.

#pragma once
#include "aaf_set.h"

namespace olaaf {

// Adds the import to the open project as one undo step: new tracks after the existing ones (inside the track
// template's stems if one is chosen), items on existing tracks where the user matched them, then the markers.
void insertIntoProject(Importer &importer, const ImportOptions &opt);

} // namespace olaaf
