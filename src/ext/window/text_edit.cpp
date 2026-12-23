// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The in-place text field for the timecode, names and sorting words.

#include "text_edit.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../theme.h"
#include "edits.h"
#include "rules_panel.h"
#include "state.h"

namespace olaaf {

// Opens the text field over `r` with `text`, for one kind of value (see State::editKind); `key` says which folder or
// rule.
void startEdit(State *st, int kind, RECT r, const std::string &text, const std::string &key) {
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
  InvalidateRect(st->hwnd, NULL, FALSE);
}

// Closes the text field and, with `apply`, uses what was typed for its kind of value. Values that make no sense are
// refused with a hint.
void endEdit(State *st, bool apply) {
  if (!st->editKind || !st->tcEdit) return;
  int kind = st->editKind;
  st->editKind = 0; // first, so the focus change below does not come back here
  std::string v = olGetText(st->tcEdit);
  while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
  while (!v.empty() && (v[0] == ' ' || v[0] == '\t')) v.erase(0, 1);
  if (apply && kind == 1) {
    double sec;
    if (parseTC(v, st->imp->session().fps, &sec) && sec >= 0) { // where the AAF starts in REAPER
      double d = sec - st->imp->session().firstClip();
      st->tcAbs = std::fabs(d);
      st->tcMinus = d < 0;
      st->tip.clear();
    } else st->tip = "That is not a timecode. Use HH:MM:SS:FF or just the digits.";
  }
  if (apply && (kind == 2 || kind == 4) && !v.empty()) pushUndo(st);
  if (apply && kind == 2)
    if (Folder *f = st->imp->session().folder(st->editKey))
      if (!v.empty()) f->name = v;
  if (apply && kind == 3 && !v.empty()) st->opt->subdir = safeFileName(v);
  if (apply && (kind == 5 || kind == 6)) { // a sorting rule's words / name, typed in the panel
    std::vector<SortRule> rules = sortRules();
    size_t i = (size_t)atoi(st->editKey.c_str());
    if (i < rules.size()) {
      if (kind == 5) {
        for (auto &ch : v)
          if (ch == '|') ch = ',';
        rules[i].words = splitWords(v);
        saveRules(st, rules);
      } else if (!v.empty()) {
        bool taken = v.find_first_of("|;") != std::string::npos;
        for (size_t k = 0; k < rules.size(); k++)
          if (k != i && lower(rules[k].name) == lower(v)) taken = true;
        if (taken) st->tip = "That folder name is taken (or has | or ;).";
        else {
          rules[i].name = v;
          saveRules(st, rules);
        }
      }
    }
  }
  if (apply && kind == 4 && !v.empty() && st->editTrack >= 0 && st->editTrack < (int)st->imp->session().tracks.size())
    st->imp->session().tracks[(size_t)st->editTrack].name = v;
  ShowWindow(st->tcEdit, SW_HIDE);
  SetFocus(st->hwnd);
  InvalidateRect(st->hwnd, NULL, FALSE);
}

} // namespace olaaf
