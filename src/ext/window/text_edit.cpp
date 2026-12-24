// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The in-place text field for the timecode, names and sorting words.

#include "text_edit.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "../../core/sort_rules.h"
#include "../../core/util.h"
#include "../theme.h"
#include "edits.h"
#include "rules_panel.h"
#include "session_info.h"
#include "state.h"

namespace olaaf {

// Opens the text field over `r` with `text`, for one kind of value (see State::editKind); `key` says which folder or
// rule.
void startEdit(State *st, EditKind kind, RECT r, const std::string &text, const std::string &key) {
  if (!st->tcEdit) {
#ifdef _WIN32
    st->tcEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, st->hwnd,
                                 (HMENU)(INT_PTR)IDC_TCEDIT, NULL, NULL);
#else
    SWELL_MakeSetCurParms(1.0f, 1.0f, 0, 0, st->hwnd, false, false);
    st->tcEdit = SWELL_MakeEditField(IDC_TCEDIT, 0, 0, 10, 10, ES_AUTOHSCROLL);
    SWELL_MakeSetCurParms(1.0f, 1.0f, 0, 0, NULL, false, false);
#endif
    if (!st->tcEdit) return;
    SendMessage(st->tcEdit, WM_SETFONT, (WPARAM)st->fBody, 0);
  }
  st->editRc = r;
  st->editKind = kind;
  st->editKey = key;
  SetWindowPos(st->tcEdit, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
  olSetText(st->tcEdit, text.c_str());
  ShowWindow(st->tcEdit, SW_SHOW);
  SetFocus(st->tcEdit);
  SendMessage(st->tcEdit, EM_SETSEL, 0, -1);
  st->repaint();
}

// Opens the text field for a track's name (see text_edit.h).
void renameTrack(State *st, int track, RECT r) {
  st->editTrack = track;
  st->nameRc = r;
  startEdit(st, EditKind::TrackName, r, st->imp->session().tracks[(size_t)track].name);
}

// Returns the text without spaces and tabs at both ends.
static std::string trimmed(const std::string &text) {
  const size_t first = text.find_first_not_of(" \t");
  if (first == std::string::npos) return std::string();
  return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

// Where the AAF starts in REAPER, typed as a timecode or just its digits.
static void applyTimecode(State *st, const std::string &text) {
  const Session &s = st->imp->session();
  double seconds;
  if (parseTC(text, s.fps, &seconds) && seconds >= 0) {
    setTcOffset(st, seconds - s.firstClip());
    st->tip.clear();
  } else st->tip = "That is not a timecode. Use HH:MM:SS:FF or just the digits.";
}

// The words of a sorting rule, separated by commas; none is fine. The | separates rules in the kept setting.
static void applyRuleWords(State *st, size_t index, std::string text) {
  std::vector<SortRule> rules = sortRules();
  if (index >= rules.size()) return;
  std::replace(text.begin(), text.end(), '|', ',');
  rules[index].words = splitWords(text);
  saveRules(st, rules);
}

// The folder name of a sorting rule. Two rules can't have the same one, and | and ; separate the kept setting.
static void applyRuleName(State *st, size_t index, const std::string &text) {
  std::vector<SortRule> rules = sortRules();
  if (index >= rules.size()) return;
  bool taken = text.find_first_of("|;") != std::string::npos;
  for (size_t i = 0; i < rules.size(); i++) taken = taken || (i != index && lower(rules[i].name) == lower(text));
  if (taken) {
    st->tip = "That folder name is taken (or has | or ;).";
    return;
  }
  rules[index].name = text;
  saveRules(st, rules);
}

// Uses what was typed for the kind of value the field was opened for. An empty name leaves the old one.
static void applyEdit(State *st, EditKind kind, const std::string &text) {
  Session &s = st->imp->session();
  const size_t rule = (size_t)atoi(st->editKey.c_str());
  if (kind == EditKind::Timecode) applyTimecode(st, text);
  else if (kind == EditKind::RuleWords) applyRuleWords(st, rule, text);
  if (text.empty()) return;
  switch (kind) {
  case EditKind::FolderName:
    pushUndo(st);
    if (Folder *f = s.folder(st->editKey)) f->name = text;
    break;
  case EditKind::TrackName:
    pushUndo(st);
    if (st->editTrack >= 0 && st->editTrack < (int)s.tracks.size()) s.tracks[(size_t)st->editTrack].name = text;
    break;
  case EditKind::AudioSubfolder: st->opt->subdir = safeFileName(text); break;
  case EditKind::RuleName: applyRuleName(st, rule, text); break;
  case EditKind::None:
  case EditKind::Timecode:
  case EditKind::RuleWords: break;
  }
}

// Closes the text field and, with `apply`, uses what was typed for its kind of value. Values that make no sense are
// refused with a hint.
void endEdit(State *st, bool apply) {
  if (!st->editing() || !st->tcEdit) return;
  const EditKind kind = st->editKind;
  st->editKind = EditKind::None; // first, so the focus change below does not come back here
  if (apply) applyEdit(st, kind, trimmed(olGetText(st->tcEdit)));
  ShowWindow(st->tcEdit, SW_HIDE);
  SetFocus(st->hwnd);
  st->repaint();
}

} // namespace olaaf
