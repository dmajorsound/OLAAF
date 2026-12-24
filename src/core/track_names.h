// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What a track's name says: which side of a stereo pair it is, and which numbered group it belongs to.

#pragma once
#include <string>
#include <vector>

namespace olaaf {

// Lower-cases a name for matching, including the German capitals Ä, Ö and Ü.
std::string foldCase(const std::string &in);

// Splits a name into lower-case words at everything that is neither a letter nor a digit.
std::vector<std::string> nameWords(const std::string &name);

// Reduces a name to lower-case letters and digits, so different spellings compare equal: "FX_A", "fx-a" -> "fxa".
std::string squash(const std::string &in);

// Splits a name with a side suffix ("SFX 1.L") into its base and 'L' or 'R'. Returns false without one.
bool splitSide(const std::string &name, std::string *base, char *side);

// Returns the name a combined pair gets: what the two names share ("Boom 1" + "Boom 2" -> "Boom").
std::string stereoName(const std::string &left, const std::string &right);

// Finds the name of a numbered group: "FX_A_01", "fx-a 2", "FXA3.L", "(01) FX A" -> key "fxa", shown as "FX A"
// (a name without a number is its own group). Returns false when nothing is left.
bool numberedGroup(const std::string &trackName, std::string *key, std::string *shown);

} // namespace olaaf
