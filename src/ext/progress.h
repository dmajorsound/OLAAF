// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Runs the import in a background thread and, when it takes longer than a moment,
// shows the OLAAF progress window: bouncing meter bars, a progress bar and a Cancel button.

#pragma once
#include "../core/importer.h"

#include <functional>

#ifdef _WIN32
#include <windows.h>
#else
#include "../../third_party/reaper-sdk/WDL/swell/swell.h"
#endif
#undef min
#undef max

namespace olaaf {

// Runs `work` on a worker thread with the progress window. `work` must only touch OLAAF code, never the
// REAPER API (which may only be called from REAPER's own thread). Returns what `work` returned; *cancelled
// is set when the user pressed Cancel.
bool runWithProgress(HWND parent, const std::function<bool(const Progress &)> &work, bool *cancelled);

// Stores the extension's module handle, needed to create the window. Called once at load.
void progressSetInstance(void *hInstance);

} // namespace olaaf
