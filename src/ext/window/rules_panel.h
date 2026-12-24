// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The panel for the folder sorting words and the track template.

#pragma once
#include <vector>

#include "../../core/sort_rules.h"
#include "gfx.h"
#include "state.h"

namespace olaaf {

// Uses new folder sorting rules and keeps them; the default rules are kept as an empty setting.
void saveRules(State *st, const std::vector<SortRule> &rules);

// Opens the text field at `r` for a rule's name (EditKind::RuleName) or its words (EditKind::RuleWords).
void editRule(State *st, EditKind kind, RECT r, int index);

// Draws the panel with the folder sorting rules (name, color and words of each folder) and the track template.
void paintRules(State *st, const Gfx &g);

} // namespace olaaf
