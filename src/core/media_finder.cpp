// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Finds the audio and video files an AAF points to.

#include "media_finder.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "util.h"

namespace olaaf {

// Returns whether a folder is too wide to look through: a disk, /Users, a home folder or one of its standard folders.
// Why (2026-11-23, 0.6.0, commit 508bb39): the broad media search was limited to typical user folders to make it
// faster.
static bool isTooWide(const std::string &dir) {
  if (dir.empty() || dir == "/" || dir == "/Volumes" || dir == "/Users" || dir == "/home") return true;
  if (dir.size() <= 3 && dir.size() >= 2 && dir[1] == ':') return true; // C:\ ...
  const char *home = getenv("HOME");
  if (!home) home = getenv("USERPROFILE");
  if (home)
    for (const char *sub : {"", "/Desktop", "/Documents", "/Downloads", "/Music", "/Movies", "/Pictures", "/Videos"}) {
      const std::string wide = std::string(home) + sub;
      if (dir == wide || dir == wide + "/") return true;
    }
  return std::count_if(dir.begin(), dir.end(), [](char c) { return c == '/' || c == '\\'; }) < 2;
}

// Returns a name in which spaces, "_" and "-" are equal: files copied through some tools or uploads lose their spaces.
static std::string looseName(std::string name) {
  std::replace(name.begin(), name.end(), ' ', '_');
  std::replace(name.begin(), name.end(), '-', '_');
  return name;
}

// Returns the paths a file can have on this machine. macOS editors write the volume name first:
// "/Macintosh HD/Users/..." -> "/Users/...". Other disks live under /Volumes: "/Media SSD/Project/..." ->
// "/Volumes/Media SSD/Project/...".
static std::vector<std::string> possiblePaths(const std::string &path) {
  std::vector<std::string> paths = {path};
  if (path.size() < 2 || path[0] != '/') return paths;
  const size_t second = path.find('/', 1);
  if (second == std::string::npos) return paths;
  paths.push_back(path.substr(second));
  paths.push_back("/Volumes" + path);
  return paths;
}

// Only remembers where to search: the folders are read when the first file isn't where the AAF says.
MediaFinder::MediaFinder(const std::vector<std::string> &searchFolders, const std::string &aafPath)
    : searchFolders_(searchFolders), aafFolder_(dirName(aafPath)) {}

// The order matters, because the first match of a name wins: the folders the user pointed to, the AAF's folder, then the
// folder around it (an AAF often sits in its own subfolder next to "Audio Files" or "Media"), each with their subfolders.
void MediaFinder::buildIndex() {
  indexed_ = true;
  std::vector<std::pair<std::string, std::string>> files;
  for (const std::string &folder : searchFolders_) indexFolder(folder, 12, &files);
  indexFolder(aafFolder_, 8, &files);
  const std::string parent = dirName(aafFolder_);
  if (!isTooWide(parent) && parent != aafFolder_) indexFolder(parent, 6, &files, 150000);
  for (const auto &file : files) {
    byName_.emplace(file.first, file.second);
    byLooseName_.emplace(looseName(file.first), file.second);
  }
}

std::string MediaFinder::find(const std::string &uri) {
  const std::string path = uriToPath(uri);
  for (const std::string &p : possiblePaths(path))
    if (fileExists(p)) return p;

  if (!indexed_) buildIndex();
  const std::string name = lower(baseName(path));
  const auto exact = byName_.find(name);
  if (exact != byName_.end()) return exact->second;
  const auto loose = byLooseName_.find(looseName(name));
  return loose != byLooseName_.end() ? loose->second : std::string();
}

} // namespace olaaf
