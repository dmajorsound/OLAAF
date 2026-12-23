// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The rules that sort tracks into folders by the words in their names.

#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace olaaf {

// Sorting tracks into folders by their names: each rule is a folder with the words that send a
// track there ("Boom 1" -> DX, "ATMO Stereo 2" -> BG). Editable in the dialog, remembered.
struct SortRule {
  std::string name;
  uint32_t color;
  std::vector<std::string> words;
};

// Returns the built-in rules: DX, FX, MX, BG.
std::vector<SortRule> defaultSortRules();

// Sets the rules in use (an empty list means the defaults).
void setSortRules(const std::vector<SortRule> &rules);

// Turns DIA / MUS / ATMO folders of older versions into DX / MX / BG. True when something changed.
bool migrateFolder(std::string &name, uint32_t &color);

// Returns the rules in use.
const std::vector<SortRule> &sortRules();

// Writes the rules as one line of text for REAPER's settings, and reads them back.
std::string sortRulesToText(const std::vector<SortRule> &rules);
std::vector<SortRule> sortRulesFromText(const std::string &text);

// Splits typed words at commas: "boom, lav" -> {"boom", "lav"}.
std::vector<std::string> splitWords(const std::string &text);

// Returns the folder a track belongs in, from its name; "OTHER" when no rule matches.
std::string trackGroup(const std::string &trackName);

// Returns the color of a folder rule (gray for folders without one).
uint32_t groupColor(const std::string &group);

} // namespace olaaf
