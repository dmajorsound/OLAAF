// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Finding the clickable area or event under the mouse, and the modifier keys.

#pragma once
#include <vector>

#include "state.h"

namespace olaaf {

// Returns the clickable area under device x, y, or nullptr.
const Hit *hitAt(State *st, int x, int y);

// Returns the event under device x, y inside the lanes, or nullptr.
const ClipHit *clipAt(State *st, int x, int y);

// Returns the selected clip ids.
std::vector<int> selection(State *st);

// Whether Shift, Option (Alt) or Command (Ctrl) is held down.
inline bool shiftDown() { return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0; }
inline bool altDown() { return (GetAsyncKeyState(VK_MENU) & 0x8000) != 0; }     // Option on macOS
inline bool ctrlDown() { return (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0; } // Cmd on macOS

} // namespace olaaf
