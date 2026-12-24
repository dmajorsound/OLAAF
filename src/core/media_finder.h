// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Finds the audio and video files an AAF points to.

#pragma once
#include <map>
#include <string>
#include <vector>

namespace olaaf {

// Finds files for the addresses in an AAF: at the path given there, or else by name in the folders the user pointed to,
// the AAF's folder and the folder around it. The folders are only looked through once a file is not at its path.
class MediaFinder {
public:
  MediaFinder(const std::vector<std::string> &searchFolders, const std::string &aafPath);

  // Returns the path of the file for a URI, or "" when it is nowhere.
  std::string find(const std::string &uri);

private:
  // Lists the files in all folders by name.
  void buildIndex();

  std::vector<std::string> searchFolders_;
  std::string aafFolder_;
  bool indexed_ = false;
  std::map<std::string, std::string> byName_;      // lower-case name -> path
  std::map<std::string, std::string> byLooseName_; // the same with spaces, "_" and "-" as one
};

} // namespace olaaf
