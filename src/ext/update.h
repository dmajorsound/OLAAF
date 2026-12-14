// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Is there a newer OLAAF? Asks once per REAPER session, in the background (dmajorsound.com first,
// then the versions file on GitHub, then GitHub's API), and gives up quietly when there is no
// connection or no answer within a few seconds. The newer installer can be downloaded and opened
// from the footer of the dialog.

#pragma once
#include <string>

namespace olaaf {

// The version of this build, shown in the footer and compared with the newest release.
#define OLAAF_VERSION_STRING "1.0.4"

// Starts the check in the background (only the first call does anything).
void updateCheckStart();

// Returns 0 while still asking, 1 for a newer release (tag and page filled in), 2 for nothing newer or no answer.
int updateCheckState(std::string *tag, std::string *url);

// Returns the newer release's installer for this system, straight from GitHub: OLAAF-x.y.z-mac.dmg on macOS,
// OLAAF-x.y.z-win64.exe on Windows. "" when there is none (Linux): then the release page is the way.
std::string updateAssetUrl();

// Returns where downloads go: the folder chosen once (kept by the host), else Downloads in the home folder.
std::string updateFolder();

// Sets the download folder; with save it is also kept for the next REAPER session (through the saver the
// extension sets once with setUpdateFolderSaver).
void setUpdateFolder(const std::string &dir, bool save = false);
void setUpdateFolderSaver(void (*save)(const std::string &dir));

// Downloads the installer into updateFolder() in the background; with install it is opened when it is there
// (macOS: the installer from the disk image, Windows: the setup).
void updateDownloadStart(bool install);

// Returns 0 not started, 1 downloading (progress 0..1, -1 = size unknown), 2 there (path), 3 failed (error).
int updateDownloadState(double *progress, std::string *path, std::string *error);

// Opens a downloaded installer (as above) or the disk image.
void openInstaller(const std::string &path);

// Opens a GitHub page in the browser (only github.com addresses).
void openWebPage(const std::string &url);

// Shows the file in the Finder (macOS), Explorer (Windows) or the file manager (Linux), selected.
void revealInFileBrowser(const std::string &path);

} // namespace olaaf
