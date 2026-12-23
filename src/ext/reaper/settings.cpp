// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The settings declared in settings.h.

#include "settings.h"

#include <algorithm>

#include "../../core/util.h"
#include "../theme.h"
#include "../update.h"
#include "api.h"

namespace olaaf {

// The section of REAPER's extension settings, and how many entries the lists keep.
static const char *const kSection = "olAAF";
static const size_t kListKeeps = 6;

std::string readSetting(const char *key) {
  const char *value = GetExtState(kSection, key);
  return value ? value : "";
}

void writeSetting(const char *key, const std::string &value) { SetExtState(kSection, key, value.c_str(), true); }

// Reads an on / off setting; `def` applies until it is written.
static bool readFlag(const char *key, bool def) {
  const std::string value = readSetting(key);
  return value.empty() ? def : value[0] == '1';
}

// Writes an on/off setting.
static void writeFlag(const char *key, bool on) { writeSetting(key, on ? "1" : "0"); }

// Reads and writes a list of paths, one per line.
static std::vector<std::string> readList(const char *key) {
  std::vector<std::string> list = splitText(readSetting(key), '\n');
  list.erase(std::remove(list.begin(), list.end(), std::string()), list.end());
  return list;
}

// Writes a list as one setting.
static void writeList(const char *key, std::vector<std::string> list) {
  if (list.size() > kListKeeps) list.resize(kListKeeps);
  writeSetting(key, joinText(list, "\n"));
}

std::vector<std::string> loadMediaFolders() { return readList("mediaFolders"); }

void saveMediaFolders(const std::vector<std::string> &folders) {
  std::vector<std::string> list;
  for (const std::string &folder : folders)
    if (std::find(list.begin(), list.end(), folder) == list.end()) list.push_back(folder);
  writeList("mediaFolders", list);
}

std::vector<std::string> loadRecent() { return readList("recent"); }

void addRecent(const std::string &aaf) {
  std::vector<std::string> list{aaf};
  for (const std::string &path : loadRecent())
    if (lower(path) != lower(aaf)) list.push_back(path);
  writeList("recent", list);
}

void loadSettings(ImportOptions &opt) {
  // Why (2026-11-23, 0.6.0, commit 508bb39): copying audio into a subfolder became a single checkbox, off by default;
  // it is not remembered, so files are only copied when asked for in this import.
  opt.copyToSubdir = false; // always starts off: WAVs stay where they are unless asked for this import
  opt.mergeStereo = readFlag("merge", true);
  opt.fades = readFlag("fades", true);
  opt.clipGain = readFlag("gain", true);
  opt.clipGainToTrack = readFlag("gainToTrack", false);
  // Why (2026-11-25, 0.7.3, commit 3a0b8d7): the automation lanes start hidden on every import and the choice is no
  // longer remembered.
  opt.showAutomation = false; // the automation lanes start hidden on every import (the button shows them)
  opt.video = readFlag("video", true);
  opt.markers = readFlag("markers", true);
  opt.folders = readFlag("folders", true);
  opt.subFolders = readFlag("subFolders", false);
  const std::string dest = readSetting("dest");
  if (!dest.empty() && readFlag("destCustom", false)) opt.destDir = dest;
}

void saveSettings(const ImportOptions &opt, const std::string &defaultDest) {
  writeFlag("merge", opt.mergeStereo);
  writeFlag("fades", opt.fades);
  writeFlag("gain", opt.clipGain);
  writeFlag("gainToTrack", opt.clipGainToTrack);
  writeFlag("video", opt.video);
  writeFlag("markers", opt.markers);
  writeFlag("folders", opt.folders);
  writeFlag("subFolders", opt.subFolders);

  const bool custom = opt.destDir != defaultDest;
  writeFlag("destCustom", custom);
  if (custom) writeSetting("dest", opt.destDir);
}

void applyLook() {
  // Where a newer OLAAF is downloaded to: the folder chosen once, the Downloads folder until then.
  setUpdateFolder(readSetting("updateDir"));
  setUpdateFolderSaver([](const std::string &dir) { writeSetting("updateDir", dir); });
  updateCheckStart(); // is there a newer OLAAF? (once per session, in the background)

  const std::string look = readSetting("theme");
  setThemeMode(look == "light" ? 2 : look == "dark" ? 1 : 0);
  setThemeFromReaper([](const char *key) { return GetThemeColor(key, 0); });
}

} // namespace olaaf
