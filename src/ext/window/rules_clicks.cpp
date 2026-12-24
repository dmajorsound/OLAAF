// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Clicks in the panel with the sorting rules and the track template.

#include <cstdint>
#include <string>
#include <vector>

#include "../../core/sort_rules.h"
#include "../../core/track_template.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "click_handlers.h"
#include "layout.h"
#include "rules_panel.h"
#include "sorting.h"
#include "state.h"

namespace olaaf {

// Chooses the color of a rule's folder with the system's color picker.
static void chooseRuleColor(State *st, int index) {
  std::vector<SortRule> rules = sortRules();
  if (index < 0 || index >= (int)rules.size() || !st->host || !st->host->pickColor) return;
  SortRule &rule = rules[(size_t)index];
  uint32_t c = rule.color;
  if (!st->host->pickColor(st->hwnd, &c)) return;
  rule.color = c ? c : 1; // 0 means no color
  saveRules(st, rules);
  if (Folder *f = st->imp->session().folder(rule.name)) f->color = rule.color; // this AAF's folder takes it right away
}

// Chooses a track template and keeps it for the next imports; a file that isn't one is refused with the reason.
static void chooseTemplate(State *st) {
  std::string path;
  if (!st->host || !st->host->pickFile ||
      !st->host->pickFile("OLAAF: choose a track template (.RTrackTemplate)", &path) || path.empty())
    return;
  std::vector<TemplateTrack> tracks;
  std::string err;
  if (!readTrackTemplate(path, &tracks, &err)) {
    st->tip = err;
    return;
  }
  st->opt->trackTemplate = path;
  st->saveSetting("template", path);
}

// The panel with the sorting rules (see click_handlers.h).
bool clickRules(State *st, const Hit &hit) {
  switch (hit.id) {
  case H_RULES:
    st->rulesOpen = true;
    st->optsOpen = false;
    break;
  case H_RULES_CLOSE: st->rulesOpen = false; break;
  case H_RULE_COLOR: chooseRuleColor(st, hit.idx); break;
  case H_RULE_NAME: editRule(st, EditKind::RuleName, hit.r, hit.idx); break;
  case H_RULE_WORDS: editRule(st, EditKind::RuleWords, hit.r, hit.idx); break;
  case H_RULES_RESET:
    saveRules(st, defaultSortRules());
    st->tip = "OLAAF's own folders and words are back.";
    break;
  case H_RULES_SORT: sortByRules(st); break;
  case H_TPL_CHOOSE: chooseTemplate(st); break;
  case H_TPL_CLEAR:
    st->opt->trackTemplate.clear();
    st->saveSetting("template", "");
    break;
  default: return false;
  }
  return true;
}

} // namespace olaaf
