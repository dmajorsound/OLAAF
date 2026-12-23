// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The choices per AAF in REAPER's extension settings (see choices_store.h).

#include "choices_store.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "../../core/util.h"
#include "api.h"

namespace olaaf {

// The choices made for each AAF are kept in REAPER's extension settings, section "olAAF.choices". "index" lists the
// AAFs, newest first (the last 40 are kept); each AAF's text is stored escaped (an ini value cannot hold line breaks,
// tabs or spaces at its edges) in parts of 3000 characters.
// Why (2026-12-09, 1.0.3, commit 302f448): nothing of OLAAF is to stay in REAPER's own folders, so the choices moved
// from files in <resource>/OLAAF into REAPER's extension settings. The section keeps the internal name olAAF: since
// 0.5.2 (2026-11-23) only the visible name is OLAAF, the internal ids stayed.
static const char *const kChoicesSec = "olAAF.choices";
static const size_t kChoicesKeep = 40, kChoicesPart = 3000;

// Escapes the backslash, line breaks, tabs and spaces so the text fits in an ini value.
static std::string choicesEscape(const std::string &t) {
  std::string o;
  for (char c : t) {
    if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c == ' ') o += "\\s";
    else o += c;
  }
  return o;
}

// Undoes choicesEscape.
static std::string choicesUnescape(const std::string &t) {
  std::string o;
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i] != '\\' || i + 1 >= t.size()) {
      o += t[i];
      continue;
    }
    char n = t[++i];
    o += n == 'n' ? '\n' : n == 'r' ? '\r' : n == 't' ? '\t' : n == 's' ? ' ' : n;
  }
  return o;
}

// Reads, writes and deletes one value of the section.
static std::string readValue(const std::string &key) {
  const char *value = GetExtState(kChoicesSec, key.c_str());
  return value ? value : "";
}
static void writeValue(const std::string &key, const std::string &value) {
  SetExtState(kChoicesSec, key.c_str(), value.c_str(), true);
}
static void deleteValue(const std::string &key) { DeleteExtState(kChoicesSec, key.c_str(), true); }

// The keys of an AAF's values: how many parts its text has, and one part. The key of the AAF itself is the part of the
// choices file name before the dot.
static std::string aafKey(const std::string &name) { return name.substr(0, name.find('.')); }
static std::string countKey(const std::string &key) { return key + ".n"; }
static std::string partKey(const std::string &key, int part) { return key + "." + std::to_string(part); }

// Deletes the stored parts of one AAF's choices.
static void choicesForget(const std::string &key) {
  const int parts = atoi(readValue(countKey(key)).c_str());
  for (int i = 0; i < parts; i++) deleteValue(partKey(key, i));
  deleteValue(countKey(key));
}

std::string loadChoicesSetting(const std::string &name) {
  const std::string key = aafKey(name);
  const int parts = atoi(readValue(countKey(key)).c_str());
  std::string escaped;
  for (int i = 0; i < parts; i++) {
    const std::string part = readValue(partKey(key, i));
    if (part.empty()) return ""; // a part is missing: better no choices than half of them
    escaped += part;
  }
  return choicesUnescape(escaped);
}

// Moves an AAF to the front of the index and forgets the oldest ones beyond kChoicesKeep.
static void moveToFront(const std::string &key) {
  std::vector<std::string> keep{key};
  for (const std::string &other : splitText(readValue("index"), ',')) {
    if (other.empty() || other == key) continue;
    if (keep.size() < kChoicesKeep) keep.push_back(other);
    else choicesForget(other);
  }
  writeValue("index", joinText(keep, ","));
}

void saveChoicesSetting(const std::string &name, const std::string &text) {
  const std::string key = aafKey(name);
  choicesForget(key);
  const std::string escaped = choicesEscape(text);
  int parts = 0;
  for (size_t from = 0, length; from < escaped.size(); from += length, parts++) {
    length = std::min(kChoicesPart, escaped.size() - from);
    if (length > 1 && escaped[from + length - 1] == '\\') length--; // never split an escape
    writeValue(partKey(key, parts), escaped.substr(from, length));
  }
  writeValue(countKey(key), std::to_string(parts));
  moveToFront(key);
}

// Why (2026-12-09, 1.0.3, commit 302f448): choices made with older versions are not lost when the old folder goes.
void moveOldOlaafFolder() {
  const std::string old = joinPath(GetResourcePath(), "OLAAF");
  // Why (2026-12-23, code cleanup): until 1.0.5 this asked for a file of that name, so the folder was never taken over.
  if (!folderExists(old)) return;
  const std::string folder = joinPath(old, "choices");
  for (const std::string &file : listFiles(folder)) {
    std::string text;
    if (lower(fileExt(file)) != "txt" || !readWholeFile(joinPath(folder, file), &text)) continue;
    if (!text.empty() && loadChoicesSetting(file).empty()) saveChoicesSetting(file, text);
  }
  removeTree(old);
}

} // namespace olaaf
