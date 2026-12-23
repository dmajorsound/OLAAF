// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What OLAAF remembers between imports, in REAPER's extension settings (section "olAAF", kept for older installs).

#pragma once
#include <string>
#include <vector>

#include "../../core/importer.h"

namespace olaaf {

// Reads and writes one setting. A setting that was never written is "".
std::string readSetting(const char *key);
void writeSetting(const char *key, const std::string &value);

// The media folders the user located before, newest first; they are searched again on the next import. Saving keeps
// the six newest, without repeats.
std::vector<std::string> loadMediaFolders();
void saveMediaFolders(const std::vector<std::string> &folders);

// The AAFs opened before, newest first, for the start window. Adding one puts it in front (without a second entry for
// it) and keeps the six newest.
std::vector<std::string> loadRecent();
void addRecent(const std::string &aaf);

// Fills the import options with the choices remembered from the last import, and remembers them for the next one.
// `defaultDest` is the audio folder OLAAF picks by itself: a folder is only remembered when the user chose another.
void loadSettings(ImportOptions &opt);
void saveSettings(const ImportOptions &opt, const std::string &defaultDest);

// Sets up what every window needs before it opens: the download folder for updates, the update check (started once
// per session) and the look chosen with a click on the OLAAF logo (system follows REAPER's colors, or dark or light).
void applyLook();

} // namespace olaaf
