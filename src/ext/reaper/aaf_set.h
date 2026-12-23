// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The AAFs of one import and its steps: read them, show the import window (done by the caller), then write their media
// and put them into one session. Usually it is one AAF; reels are several.

#pragma once
#include <memory>
#include <string>
#include <vector>

#include "../../core/importer.h"
#include "../dialog.h"

namespace olaaf {

// What an import did, for the report and the summary.
struct ImportResult {
  MediaReport media;
  int mergedPairs = 0; // .L / .R pairs that became stereo tracks

  // Adds the numbers of another AAF of the same import.
  void add(const ImportResult &other);
};

class AafSet {
public:
  // The set's audio goes to `destDir` unless the dialog says otherwise.
  explicit AafSet(const std::string &destDir);

  // Reads the first AAF and finds its media with the progress window, then applies the remembered settings. Returns
  // false with `error` set when the AAF cannot be read or the user cancelled.
  bool readFirst(const std::string &aaf, std::string *error);

  // Reads more AAFs into the import, each with the progress window, with the same options as the first. AAFs already
  // in the import are skipped. Returns how many were added; `message` says what was skipped or failed.
  int readMore(HWND parent, const std::vector<std::string> &files, std::string *message);

  // Connects the dialog's reel functions to this set.
  void attachTo(DialogHost &host);

  // Remembers the settings and media folders for the next import, whether the window was accepted or not.
  void remember() const;

  // After the dialog: writes every AAF's media, then puts all of them into one session on the first one, each at its
  // place relative to the first AAF's start. Returns false with `error` set when that failed or was cancelled.
  bool finish(ImportResult *result, std::string *error);

  // The first AAF: the window opens with it, and after finish it holds the session of the whole import.
  Importer &importer() { return aafs_[0]->importer; }
  ImportOptions &options() { return aafs_[0]->options; }

private:
  // One AAF of the import with its options.
  struct Aaf {
    Importer importer;
    ImportOptions options;
  };

  int count() const { return (int)aafs_.size(); }
  bool contains(const std::string &path) const;
  void remove(int index);

  std::vector<std::unique_ptr<Aaf>> aafs_; // always holds the first one
  bool firstOff_ = false; // the first AAF's tab was closed: it is not imported (it stays loaded underneath)
  std::string defaultDest_;
};

} // namespace olaaf
