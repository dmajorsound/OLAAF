// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The keyboard: what every key does in the import window, and the hook that takes the keys before REAPER does.

#pragma once
#include "state.h"

namespace olaaf {

// Keys for the open dialog: + and - zoom; arrows, M and Delete act on the selected events, and more (see the help
// window).
bool handleKey(State *st, int vk);

} // namespace olaaf
