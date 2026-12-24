// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The rules that sort tracks into folders: folder name, color and the words that send a track there (the first rule that
// matches wins). The user can edit them in the dialog; they are remembered in REAPER's settings.

#include "sort_rules.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "track_names.h"
#include "util.h"

namespace olaaf {

// The color of folders without a rule: OTHER and folders the user added.
static const uint32_t kPlainFolder = 0x6B7480;

namespace {

// The rules in use, with their words prepared for matching.
class RuleSet {
public:
  explicit RuleSet(std::vector<SortRule> rules) : rules_(std::move(rules)) {
    for (const SortRule &r : rules_) {
      Words w;
      for (const std::string &word : r.words)
        (word.find_first_of(" -_.") != std::string::npos ? w.phrases : w.words).push_back(foldCase(word));
      words_.push_back(std::move(w));
    }
  }

  const std::vector<SortRule> &rules() const { return rules_; }

  // Returns the first rule a track name matches, or nullptr.
  const SortRule *match(const std::string &trackName) const;

private:
  struct Words {
    std::vector<std::string> phrases; // with a separator ("o-ton"): they match anywhere in the name
    std::vector<std::string> words;   // the others match a word of the name
  };

  // Returns the first rule with a word that `fits` a word of the name.
  template <typename Fits> const SortRule *matchWord(const std::vector<std::string> &name, Fits fits) const {
    for (size_t i = 0; i < rules_.size(); i++)
      for (const std::string &part : name)
        for (const std::string &word : words_[i].words)
          if (fits(part, word)) return &rules_[i];
    return nullptr;
  }

  std::vector<SortRule> rules_;
  std::vector<Words> words_; // of each rule, lower case
};

} // namespace

// Returns whether `text` starts with `start`.
static bool startsWith(const std::string &text, const std::string &start) {
  return text.compare(0, start.size(), start) == 0;
}

const SortRule *RuleSet::match(const std::string &trackName) const {
  const std::string folded = foldCase(trackName);
  for (size_t i = 0; i < rules_.size(); i++)
    for (const std::string &phrase : words_[i].phrases)
      if (folded.find(phrase) != std::string::npos) return &rules_[i];

  // Whole words first (so "FX Boom" is not caught by a longer word elsewhere). A number right after the word still
  // counts: "dx1", "FX12", "BG_2".
  const std::vector<std::string> name = nameWords(trackName);
  if (const SortRule *r = matchWord(name, [](const std::string &part, const std::string &word) {
        return startsWith(part, word) && part.find_first_not_of("0123456789", word.size()) == std::string::npos;
      }))
    return r;

  // Then words of four letters or more may start a longer word.
  return matchWord(name, [](const std::string &part, const std::string &word) {
    return word.size() >= 4 && startsWith(part, word);
  });
}

// Returns the built-in rules for DX, FX, MX and BG with common English and German track words.
// Why (2026-11-25, commits f08e1ee, b81a420, 8803e14, 0aed3c1): the folders were renamed DIA, MUS, ATMO -> DX, MX, BG
// and got new colors; NT moved from BG to FX (FX is checked first, so it went there anyway); DX also takes off,
// narration, narr and voice over; MX also takes source, temp and layout.
std::vector<SortRule> defaultSortRules() {
  return {
      {"DX", 0xE8923A, {"dia",       "dx",      "dlg", "dial", "dialog",    "dialogue", "boom",      "lav",
                        "anstecker", "fr",      "vo",  "adr",  "voice",     "ot",       "o-ton",     "oton",
                        "guide",     "sprache", "mic", "off",  "narration", "narr",     "voice over"}},
      {"FX",
       0xF2A6C8,
       {"sfx",
        "fx",
        "effect",
        "effects",
        "hardfx",
        "design",
        "sd",
        "foley",
        "fol",
        "ger\xc3\xa4usche",
        "ger\xc3\xa4usch",
        "gerausche",
        "steps",
        "fs",
        "spot",
        "moves",
        "zs",
        "prop",
        "nt",
        "wildtrack"}},
      {"MX", 0x7DB4F0, {"mus", "music", "musik", "mx", "score", "song", "source", "temp", "layout"}},
      {"BG", 0x8FD48A, {"atmo", "atmos", "amb", "ambi", "ambience", "bg", "bgs", "roomtone", "rt", "at", "raum"}},
  };
}

static RuleSet g_rules(defaultSortRules());

// Turns folders saved by older OLAAF versions (DIA, MUS, ATMO and their old colors) into today's DX, FX, MX, BG. A
// color the user picked stays; only the old default colors are replaced. Returns true when something changed.
// Why (2026-11-25, commit ee611a6): choices and rules saved before the renaming should come back as today's DX, FX, MX,
// BG instead of as unknown folders.
bool migrateFolder(std::string &name, uint32_t &color) {
  static const std::pair<const char *, const char *> oldNames[] = {{"DIA", "DX"}, {"MUS", "MX"}, {"ATMO", "BG"}};
  static const uint32_t oldColors[] = {0x5580d4, 0xd9822b, 0xc8423b, 0x1f9a8a, 0x4a86e8};
  bool changed = false;
  for (auto &o : oldNames)
    if (foldCase(name) == foldCase(o.first)) {
      name = o.second;
      changed = true;
    }
  bool oldColor = std::find(std::begin(oldColors), std::end(oldColors), color & 0xffffff) != std::end(oldColors);
  if (oldColor)
    for (auto &d : defaultSortRules())
      if (d.name == name) {
        color = d.color;
        changed = true;
      }
  return changed;
}

void setSortRules(const std::vector<SortRule> &rules) { g_rules = RuleSet(rules.empty() ? defaultSortRules() : rules); }

const std::vector<SortRule> &sortRules() { return g_rules.rules(); }

// The text looks like "DX|e8923a|boom,lav,...;FX|d9822b|...".
std::string sortRulesToText(const std::vector<SortRule> &rules) {
  std::vector<std::string> rows;
  for (const SortRule &r : rules)
    rows.push_back(r.name + strprintf("|%06x|", r.color & 0xffffff) + joinText(r.words, ","));
  return joinText(rows, ";");
}

// Adds the words today's rule of the same name has to an older one that lacks them.
static void addTodaysWords(SortRule &rule) {
  for (const SortRule &today : defaultSortRules()) {
    if (today.name != rule.name) continue;
    for (const std::string &word : today.words)
      if (std::find(rule.words.begin(), rule.words.end(), word) == rule.words.end()) rule.words.push_back(word);
  }
}

// Folders of older versions are renamed and get today's words added to their own.
std::vector<SortRule> sortRulesFromText(const std::string &text) {
  std::vector<SortRule> out;
  for (const std::string &row : splitText(text, ';')) {
    const size_t color = row.find('|'), words = color == std::string::npos ? color : row.find('|', color + 1);
    if (words == std::string::npos) continue;
    SortRule r;
    r.name = row.substr(0, color);
    r.color = (uint32_t)strtoul(row.substr(color + 1, words - color - 1).c_str(), nullptr, 16);
    r.words = splitWords(row.substr(words + 1));
    if (migrateFolder(r.name, r.color)) addTodaysWords(r);
    if (!r.name.empty()) out.push_back(std::move(r));
  }
  return out;
}

// Splits typed words at commas or semicolons: "boom, lav,  dia" -> {"boom", "lav", "dia"} (lower case, no empty
// ones).
std::vector<std::string> splitWords(const std::string &text) {
  std::vector<std::string> out;
  std::string cur;
  for (size_t i = 0; i <= text.size(); i++) {
    char c = i < text.size() ? text[i] : ',';
    if (c == ',' || c == ';') {
      size_t b = cur.find_first_not_of(" \t"), e = cur.find_last_not_of(" \t");
      if (b != std::string::npos) out.push_back(lower(cur.substr(b, e - b + 1)));
      cur.clear();
    } else cur += c;
  }
  return out;
}

// Why (2026-11-25, commit 314f103): a number right after a word still matches (dx1, FX12, BG_2).
std::string trackGroup(const std::string &trackName) {
  const SortRule *r = g_rules.match(trackName);
  return r ? r->name : "OTHER";
}

uint32_t groupColor(const std::string &group) {
  for (const SortRule &r : g_rules.rules())
    if (r.name == group) return r.color;
  return kPlainFolder;
}

} // namespace olaaf
