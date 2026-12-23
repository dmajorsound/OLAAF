// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reels: naming them for the tabs and deciding whether several AAFs belong to one film (see reels.h). Combining them
// into one session is in reel_combiner.cpp.

#include "reels.h"
#include "util.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

namespace olaaf {

// Returns the AAF's file name without extension, or "Reel <n>" when the session has no file name.
std::string reelLabel(const Session &s, int index) {
  std::string n = stemName(s.aafPath);
  return n.empty() ? strprintf("Reel %d", index + 1) : n;
}

// True for the characters that separate the words of a file name.
static bool isSep(char c) { return c == '_' || c == ' ' || c == '-' || c == '.'; }

// Finds a reel word with a number in a name: "Show_Reel1_mix" -> "Reel 1", "Rolle_02" -> "Rolle 2". English and German
// words for reel, act and part count. Returns "" when the name has no reel number.
static std::string reelWord(const std::string &name) {
  static const char *words[] = {"reel", "rolle", "akt", "act", "part", "teil"};
  std::string l = lower(name);
  for (const char *w : words) {
    size_t n = strlen(w);
    for (size_t at = l.find(w); at != std::string::npos; at = l.find(w, at + 1)) {
      if (at > 0 && isalpha((unsigned char)l[at - 1])) continue; // inside another word
      size_t p = at + n;
      while (p < l.size() && (l[p] == ' ' || l[p] == '_' || l[p] == '-' || l[p] == '.')) p++;
      size_t d = p;
      while (d < l.size() && isdigit((unsigned char)l[d])) d++;
      if (d == p || (d < l.size() && isalpha((unsigned char)l[d]))) continue;
      std::string word = name.substr(at, n);
      word[0] = (char)toupper((unsigned char)word[0]);
      return word + " " + std::to_string(atoi(l.substr(p, d - p).c_str()));
    }
  }
  return "";
}

// Returns the reel word of every name, but only when every name has one and no two are the same; otherwise an empty
// list.
// Why (2026-11-25, commit 98d5e9d): tabs read Reel 1, Reel 2 only when the AAF names number their reels; otherwise the
// AAF names (or the part that tells them apart) are used.
std::vector<std::string> reelNumberLabels(const std::vector<std::string> &names) {
  std::vector<std::string> r;
  std::set<std::string> seen;
  for (auto &n : names) r.push_back(reelWord(n));
  for (auto &x : r)
    if (x.empty() || !seen.insert(x).second) return {};
  return r;
}

// Returns short tab labels: the reel numbers when the names have them, otherwise the part of the names between their
// common beginning and common end (cut at word separators). When that part is very short, the word before it is kept
// for context.
std::vector<std::string> reelShortLabels(const std::vector<std::string> &names) {
  if (names.size() < 2) return names;
  // The names number their reels ("..._Reel1_...", "Rolle 2"): use "Reel 1", "Rolle 2", if that tells them apart.
  std::vector<std::string> r = reelNumberLabels(names);
  if (!r.empty()) return r;
  // Otherwise the part that differs ("show_ep1_final", "show_ep2_final" -> "ep1", "ep2"). Names from different
  // projects have nothing in common and stay whole.
  size_t pre = names[0].size(), suf = names[0].size();
  for (auto &n : names) {
    size_t k = 0;
    while (k < pre && k < n.size() && n[k] == names[0][k]) k++;
    pre = k;
    k = 0;
    while (k < suf && k < n.size() && n[n.size() - 1 - k] == names[0][names[0].size() - 1 - k]) k++;
    suf = k;
  }
  size_t cut = 0, prev = 0;
  for (size_t i = 0; i < pre; i++)
    if (isSep(names[0][i])) {
      prev = cut;
      cut = i + 1;
    }
  size_t sufCut = 0;
  for (size_t i = 0; i < suf; i++)
    if (isSep(names[0][names[0].size() - 1 - i])) sufCut = i + 1;
  std::vector<std::string> out;
  bool tooShort = false;
  for (auto &n : names) {
    size_t b = std::min(cut, n.size()), e = n.size() >= sufCut ? n.size() - sufCut : n.size();
    std::string v = e > b ? n.substr(b, e - b) : n;
    tooShort = tooShort || v.size() <= 2;
    out.push_back(v.empty() ? n : v);
  }
  // Labels like "1", "2" say too little: the word before them stays ("Take_1").
  if (tooShort) {
    out.clear();
    for (auto &n : names) {
      size_t b = std::min(prev, n.size()), e = n.size() >= sufCut ? n.size() - sufCut : n.size();
      out.push_back(e > b ? n.substr(b, e - b) : n);
    }
  }
  return out;
}

// True when the ranges [a0, a1] and [b0, b1] overlap by more than a rounding error.
bool reelsOverlap(double a0, double a1, double b0, double b1) { return a0 < b1 - 1e-6 && b0 < a1 - 1e-6; }

// Lower case, without blanks at either end.
std::string trackNameKey(const std::string &name) {
  const std::string k = lower(name);
  const size_t first = k.find_first_not_of(" \t"), last = k.find_last_not_of(" \t");
  return first == std::string::npos ? std::string() : k.substr(first, last - first + 1);
}

// Returns the comparison keys of all named tracks of a session.
static std::set<std::string> trackKeys(const Session &s) {
  std::set<std::string> k;
  for (auto &t : s.tracks)
    if (!trackNameKey(t.name).empty()) k.insert(trackNameKey(t.name));
  return k;
}

// Decides whether several AAFs are reels of one film: yes when their names number the reels, or when every reel
// shares at least 60 % of its track names with the first one. `why` gets the reason in words.
// Why (2026-11-25, commit e6ba989): after adding AAFs OLAAF asks whether they share tracks or keep their own, and
// suggests an answer by recognizing numbered reels or the same track layout.
bool reelsBelongTogether(const std::vector<Session> &reels, std::string *why) {
  if (reels.size() < 2) return false;
  std::vector<std::string> names;
  for (size_t i = 0; i < reels.size(); i++) names.push_back(reelLabel(reels[i], (int)i));
  if (!reelNumberLabels(names).empty()) {
    if (why) *why = "their names number the reels";
    return true;
  }
  std::set<std::string> a = trackKeys(reels[0]);
  for (size_t r = 1; r < reels.size(); r++) {
    std::set<std::string> b = trackKeys(reels[r]);
    size_t common = 0;
    for (auto &k : b) common += a.count(k);
    size_t smaller = std::min(a.size(), b.size());
    if (smaller == 0 || common * 10 < smaller * 6) return false; // less than 60 % of the names in common
  }
  if (why) *why = "they have the same track layout";
  return true;
}

} // namespace olaaf
