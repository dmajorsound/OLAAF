// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What a track's name says: which side of a stereo pair it is, and which numbered group it belongs to.

#include "track_names.h"

#include <cctype>
#include <cstring>

#include "util.h"

namespace olaaf {

// Returns whether a byte belongs to a word: a letter, a digit or a part of a UTF-8 letter.
static bool isWordChar(unsigned char c) { return std::isalnum(c) || c >= 0x80; }

// Returns whether a byte is a digit.
static bool isDigit(unsigned char c) { return c >= '0' && c <= '9'; }

// Lower-cases a name for matching, including the German capitals Ä, Ö and Ü ("GERÄUSCHE" = "geräusche"), which
// std::tolower leaves alone in UTF-8.
// Why (2026-11-25, commit 8803e14): sorting words are never case sensitive, umlauts included.
std::string foldCase(const std::string &in) {
  std::string s = lower(in);
  for (size_t i = 0; i + 1 < s.size(); i++)
    if ((unsigned char)s[i] == 0xC3) {
      unsigned char &b = (unsigned char &)s[i + 1];
      if (b == 0x84 || b == 0x96 || b == 0x9C) b = (unsigned char)(b + 0x20); // Ä Ö Ü -> ä ö ü
    }
  return s;
}

// Splits a name into lower-case words at every character that is not a letter or digit (UTF-8 letters count as
// letters).
std::vector<std::string> nameWords(const std::string &name) {
  std::vector<std::string> out;
  std::string cur;
  for (unsigned char c : foldCase(name)) {
    if (isWordChar(c)) cur += (char)c;
    else if (!cur.empty()) {
      out.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

// Reduces a name to lower-case letters and digits, so different spellings compare equal: "FX_A", "fx-a", "FX A" ->
// "fxa".
std::string squash(const std::string &in) {
  std::string out;
  for (unsigned char c : foldCase(in))
    if (isWordChar(c)) out += (char)c;
  return out;
}

// Splits a track name with a side suffix into its base and 'L' or 'R'. Returns false when the name has no side
// suffix.
bool splitSide(const std::string &name, std::string *base, char *side) {
  // "SFX 1.L", "SFX 1.R", "SFX 1_L", "SFX 1 L", "SFX 1.Left".
  static const char *suf[][2] = {{".L", "L"}, {".R", "R"},    {"_L", "L"},     {"_R", "R"}, {" L", "L"},
                                 {" R", "R"}, {".Left", "L"}, {".Right", "R"}, {".l", "L"}, {".r", "R"}};
  for (auto &s : suf) {
    size_t n = strlen(s[0]);
    if (name.size() > n && name.compare(name.size() - n, n, s[0]) == 0) {
      *base = name.substr(0, name.size() - n);
      *side = s[1][0];
      return true;
    }
  }
  return false;
}

// Returns the name two combined tracks share, without side words at its end; when they share too little, "left +
// right".
std::string stereoName(const std::string &left, const std::string &right) {
  size_t n = 0;
  while (n < left.size() && n < right.size() && foldCase(left.substr(n, 1)) == foldCase(right.substr(n, 1))) n++;
  std::string stem = left.substr(0, n);
  // "Boom 1" / "Boom 2", "OH Left" / "OH Right", "Atmo_L_01": cut what only one side has.
  while (!stem.empty() && strchr(" ._-()[]", stem.back())) stem.pop_back();
  for (const char *cut : {" L", " R", " Left", " Right", " Lt", " Rt"})
    if (stem.size() > strlen(cut) && foldCase(stem.substr(stem.size() - strlen(cut))) == foldCase(cut)) {
      stem.resize(stem.size() - strlen(cut));
      break;
    }
  while (!stem.empty() && strchr(" ._-()[]", stem.back())) stem.pop_back();
  return stem.size() >= 2 ? stem : left + " + " + right;
}

// Removes notes in brackets at the end: "Boom 1 (D)", "FX A 2 [M]", "Atmo 3 (Stereo)" -> "Boom 1". A number alone in
// brackets, "FX A (6)", is the number itself and stays.
static void cutNotes(std::string &name) {
  for (int notes = 0; notes < 2; notes++) {
    const size_t close = name.find_last_not_of(" \t");
    if (close == std::string::npos || (name[close] != ')' && name[close] != ']')) return;
    const size_t open = name.find_last_of(name[close] == ')' ? '(' : '[', close);
    if (open == std::string::npos || open == 0) return;
    if (name.substr(open + 1, close - open - 1).find_first_not_of("0123456789 ") == std::string::npos) return;
    name.erase(open);
  }
}

// Returns where the group's name ends: before the number at the end, with whatever stands around it ("FX_A_01",
// "FX-A (2)", "FXA3", "FX A #4").
static size_t endOfGroup(const std::string &name) {
  auto skip = [&](size_t end, bool (*drop)(unsigned char)) {
    while (end > 0 && drop((unsigned char)name[end - 1])) end--;
    return end;
  };
  auto isSeparator = [](unsigned char c) { return !isWordChar(c); };
  const size_t end = skip(name.size(), isSeparator), number = skip(end, isDigit);
  return number < end && number > 0 ? skip(number, isSeparator) : end;
}

// Returns where the group's name starts: behind a number in front ("01 FX A", "(2)_FX_A"), but only when a word follows,
// so "5.1 Mix" stays.
static size_t startOfGroup(const std::string &name, size_t end) {
  auto skip = [&](size_t at, bool (*drop)(unsigned char)) {
    while (at < end && drop((unsigned char)name[at])) at++;
    return at;
  };
  auto isSeparator = [](unsigned char c) { return !isWordChar(c); };
  const size_t start = skip(0, isSeparator), number = skip(start, isDigit), word = skip(number, isSeparator);
  const bool numberInFront = number > start && word > number && word < end && !isDigit((unsigned char)name[word]);
  return numberInFront ? word : start;
}

// Puts single spaces between the words of name[start, end). A point between two digits stays: "5.1 Mix".
static std::string spaced(const std::string &name, size_t start, size_t end) {
  std::string out;
  bool gap = false;
  for (size_t i = start; i < end; i++) {
    const char c = name[i];
    const bool point = c == '.' && i > start && i + 1 < end && isDigit((unsigned char)name[i - 1]) &&
                       isDigit((unsigned char)name[i + 1]);
    if (!point && !isWordChar((unsigned char)c)) {
      gap = true;
      continue;
    }
    if (gap && !out.empty()) out += ' ';
    gap = false;
    out += c;
  }
  return out;
}

// Removes the side suffix (.L / .R), a note in brackets, the number at the end and a number in front.
bool numberedGroup(const std::string &trackName, std::string *key, std::string *shown) {
  std::string name = trackName, base;
  char side;
  if (splitSide(name, &base, &side)) name = base; // "FX A 1.L" -> "FX A 1"
  cutNotes(name);
  const size_t end = endOfGroup(name);
  const std::string group = spaced(name, startOfGroup(name, end), end), squashed = squash(group);
  if (squashed.empty()) return false;
  if (key) *key = squashed;
  if (shown) *shown = group;
  return true;
}

} // namespace olaaf
