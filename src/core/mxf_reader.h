// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The start timecode of an MXF video. The sound of an MXF is read with readMxfInfo (see audiofile.h).

#pragma once
#include <string>

namespace olaaf {

// Finds the start timecode of the file in seconds. Returns false if it has none.
bool mxfStartTimecode(const std::string &path, double *seconds);

} // namespace olaaf
