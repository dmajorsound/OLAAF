// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Makes the audio of an import ready for REAPER.

#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "importer.h"

namespace olaaf {

// Makes every media file the imported events use ready for REAPER: embedded audio is extracted, MXF and AIFF are
// converted to Broadcast WAV, WAV is copied or used where it is, and missing files keep their original path so REAPER
// shows them offline. Then every event gets its file (mono files of one multichannel event are interleaved), files
// nobody uses are deleted again, and a log is written next to the audio.
class MediaPreparer {
public:
  MediaPreparer(Session &session, AafFile *aaf, const ImportOptions &opt, const Progress &progress);

  // Does it all. Returns false when cancelled through the progress.
  bool run();

  // What was done.
  const MediaReport &report() const { return report_; }

private:
  // Makes the audio folder on the first call. Returns false when that is not possible.
  bool ensureFolder();

  // The same, with a warning for the user.
  bool ensureFolderOrWarn();

  // Tells the user that step `step_` starts. Returns false when they cancelled.
  bool announce(const std::string &what);

  // Make one media file ready, by its kind.
  void prepareFile(Media &m);
  void extract(Media &m);
  void convert(Media &m);
  void copy(Media &m);

  // Give an event its file. They return false when the user cancelled.
  bool assignFile(Clip &c);
  bool interleave(Clip &c);

  void removeUnusedFiles();
  void writeLog();

  Session &s_;
  AafFile *aaf_;
  const ImportOptions &opt_;
  const Progress &progress_;
  std::string folder_; // where the audio goes
  bool folderMade_ = false;
  std::set<int> used_;                                  // the media of the imported events
  size_t step_ = 0;                                     // one step per media file, plus one for the rest
  std::map<std::vector<int>, std::string> interleaved_; // the files made from several mono media
  MediaReport report_;
};

} // namespace olaaf
