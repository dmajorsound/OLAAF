// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Sorting the tracks into folders by their names, and taking them out again.

#pragma once
#include "state.h"

namespace olaaf {

// "Sort": puts the tracks into folders by their names and opens every folder.
void sortNow(State *st);

// "Sort the tracks now" in the panel with the sorting rules: sorts by the words as they are now.
void sortByRules(State *st);

// "Unsort": no folders, and the tracks in the AAF's order.
void unsort(State *st);

// "Sub groups": numbered groups get a folder of their own, or not. Sorted tracks are sorted again right away.
void toggleSubFolders(State *st);

} // namespace olaaf
