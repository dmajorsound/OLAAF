// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The panel for the folder sorting words and the track template.

#include "rules_panel.h"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../../core/track_template.h"
#include "../../core/util.h"
#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"
#include "text_edit.h"
#include "widgets.h"

namespace olaaf {

// Reads the chosen track template's tracks, only when the choice changed.
static void loadTemplateList(State *st) {
  const std::string &p = st->opt->trackTemplate;
  if (p == st->tplLoaded) return;
  st->tplLoaded = p;
  st->tplTracks.clear();
  if (!p.empty()) readTrackTemplate(p, &st->tplTracks, nullptr);
}

// Uses new folder sorting rules and keeps them; the default rules are kept as an empty setting.
void saveRules(State *st, const std::vector<SortRule> &rules) {
  setSortRules(rules);
  bool isDefault = sortRulesToText(rules) == sortRulesToText(defaultSortRules());
  st->saveSetting("rules", isDefault ? "" : sortRulesToText(rules));
}

// Opens the text field for a rule (see rules_panel.h). State::editKey holds the rule's index.
void editRule(State *st, EditKind kind, RECT r, int index) {
  const std::vector<SortRule> &rules = sortRules();
  if (index < 0 || index >= (int)rules.size()) return;
  const SortRule &rule = rules[(size_t)index];
  startEdit(st, kind, r, kind == EditKind::RuleWords ? joinText(rule.words, ", ") : rule.name, std::to_string(index));
}

// Draws the panel with the folder sorting rules (name, color and words of each folder) and the track template.
void paintRules(State *st, const Gfx &g) {
  loadTemplateList(st);
  const std::vector<SortRule> &rules = sortRules();
  std::vector<Folder> asFolders;
  for (auto &r : rules) asFolders.push_back({r.name, r.name, r.color, ""});
  std::map<std::string, int> match = matchTemplate(st->tplTracks, asFolders);
  const double w = 520, rowH = 50;
  double h = 60 + rules.size() * rowH + 16 + 52 + 62 + 32 + 18;
  double l = std::min(st->optsBtn.r - 60, kR - w), t = kTopH - 6;
  g.rfill(l - 1, t + 2, l + w + 3, t + h + 6, 12, mixColor(kFace, RGB(0, 0, 0), darkTheme() ? 0.35 : 0.10));
  g.rbox(l, t, l + w, t + h, 12, kLine, kPop);
  addHit(st, l, t, l + w, t + h, H_RULES_BG, 0);
  g.text(st->fBold, kInk, "Sorting tracks into folders", l + 16, t + 12, l + w - 60, t + 32, DT_LEFT);
  g.text(st->fSmall, kMute, "A track goes into the folder when its name holds one of the words.", l + 16, t + 32,
         l + w - 60, t + 50, DT_LEFT);
  button(st, g, l + w - 44, t + 12, l + w - 16, t + 40, "\xc3\x97", H_RULES_CLOSE, 0, "Close (Esc).");
  double y = t + 60;
  const double nameR = l + 100, wordsL = l + 108, wordsR = l + w - (st->tplTracks.empty() ? 16 : 150);
  for (size_t i = 0; i < rules.size(); i++) {
    const SortRule &r = rules[i];
    double cy = y + rowH / 2 - 4;
    g.rfill(l + 16, cy - 8, l + 32, cy + 8, 8, rgbToRef(r.color));
    addHit(st, l + 12, cy - 12, l + 36, cy + 12, H_RULE_COLOR, (int)i,
           "The folder's color. Click to choose another one.");
    if (!(st->editKind == EditKind::RuleName && st->editKey == std::to_string(i)))
      g.text(st->fBold, kInk, r.name, l + 42, y, nameR, y + rowH - 8, DT_LEFT);
    addHit(st, l + 40, y + 4, nameR, y + rowH - 12, H_RULE_NAME, (int)i,
           "The folder's name. Click and type to rename it.");
    std::string words = joinText(r.words, ", ");
    if (words.empty()) words = "(no words: nothing goes here by itself)";
    bool cut = false;
    bool typing = (st->editKind == EditKind::RuleWords) && st->editKey == std::to_string(i);
    g.rbox(wordsL, y + 2, wordsR, y + rowH - 10, 8, typing ? kBlue : kLine, kPanel);
    std::vector<std::string> wl = fitLines(g, st->fSmall, words, wordsR - wordsL - 16, 2, &cut);
    if (!typing)
      for (size_t k = 0; k < wl.size(); k++)
        g.text(st->fSmall, r.words.empty() ? kMute : kInk, wl[k], wordsL + 8, y + 5 + k * 16, wordsR - 8,
               y + 21 + k * 16, DT_LEFT);
    std::string wTip = "Click and type the words for " + r.name +
                       ", separated by commas (Return keeps them, Tab: the next folder): " + words;
    addHit(st, wordsL, y + 2, wordsR, y + rowH - 10, H_RULE_WORDS, (int)i, std::move(wTip));
    if (!st->tplTracks.empty()) {
      auto m = match.find(r.name);
      std::string to = m == match.end() ? "own folder" : "\xe2\x86\x92 " + st->tplTracks[(size_t)m->second].name;
      std::vector<std::string> tl = fitLines(g, st->fSmall, to, 124, 1, &cut);
      g.text(st->fSmall, m == match.end() ? kMute : kInk, tl.empty() ? to : tl[0], wordsR + 10, y, l + w - 16,
             y + rowH - 8, DT_LEFT);
    }
    y += rowH;
  }
  g.text(st->fSmall, kMute, "Everything else goes to OTHER.", l + 16, y - 6, l + 300, y + 12, DT_LEFT);
  y += 16;
  button(st, g, l + 16, y, l + 186, y + 28, "Sort the tracks now", H_RULES_SORT, 0,
         "Puts this AAF's tracks into the folders by these words again (Cmd/Ctrl+Z undoes it).");
  button(st, g, l + 196, y, l + 336, y + 28, "Reset the words", H_RULES_RESET, 0,
         "Back to OLAAF's own folders, colors and words (DX, FX, MX, BG).");
  y += 42;
  g.fill(l + 16, y, l + w - 16, y + 1, kLine);
  y += 10;
  g.text(st->fBold, kInk, "Track template", l + 16, y, l + w - 16, y + 20, DT_LEFT);
  g.text(st->fSmall, kMute, "A REAPER track template (.RTrackTemplate) with your stems and routing comes in first.",
         l + 16, y + 20, l + w - 16, y + 38, DT_LEFT);
  g.text(st->fSmall, kMute, "Each folder goes into its template track: \"Dialog Stem\" takes DX.", l + 16, y + 36,
         l + w - 16, y + 54, DT_LEFT);
  y += 62;
  const std::string &tp = st->opt->trackTemplate;
  bool bad = !tp.empty() && st->tplTracks.empty();
  double fr = l + w - (tp.empty() ? 126 : 212);
  g.rbox(l + 16, y, fr, y + 32, 8, bad ? kRed : kLine, kPanel);
  std::string shown = tp.empty() ? "None: OLAAF makes the folders"
                      : bad      ? baseName(tp) + " (no tracks in it)"
                                 : strprintf("%s  \xc2\xb7  %zu tracks", stemName(tp).c_str(), st->tplTracks.size());
  bool cut = false;
  std::vector<std::string> sl = fitLines(g, st->fBody, shown, fr - l - 40, 1, &cut);
  g.text(st->fBody, tp.empty() ? kMute : (bad ? kRed : kInk), sl.empty() ? shown : sl[0], l + 26, y, fr - 8, y + 32,
         DT_LEFT);
  std::string tTip = tp.empty() ? "No track template." : tp;
  addHit(st, l + 16, y, fr, y + 32, H_RULES_BG, 0, std::move(tTip));
  button(st, g, fr + 8, y + 2, fr + 110, y + 30, "Choose\xe2\x80\xa6", H_TPL_CHOOSE, 0,
         "Choose a .RTrackTemplate file. OLAAF remembers it for the next imports.");
  if (!tp.empty())
    button(st, g, fr + 118, y + 2, l + w - 16, y + 30, "Remove", H_TPL_CLEAR, 0, "Import without a track template.");
}

} // namespace olaaf
