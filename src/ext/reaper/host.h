// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The REAPER services the OLAAF windows need (DialogHost in dialog.h).

#pragma once
#include "../dialog.h"

namespace olaaf {

// Returns the services with everything but the reels, which belong to one import (see AafSet::attachTo).
DialogHost makeHost();

// Returns the sample rate the REAPER project runs at: its own, or the audio device's; 0 when unknown.
double projectSampleRate();

} // namespace olaaf
