// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The steps of an import (see aaf_set.h).

#include "aaf_set.h"

#include <utility>

#include "../../core/reels.h"
#include "../../core/sort_rules.h"
#include "../../core/util.h"
#include "../errorlog.h"
#include "../progress.h"
#include "../window/file_dialogs.h"
#include "api.h"
#include "problems.h"
#include "settings.h"

namespace olaaf {

void ImportResult::add(const ImportResult &other) {
  const MediaReport &m = other.media;
  media.found += m.found;
  media.missing += m.missing;
  media.copied += m.copied;
  media.converted += m.converted;
  media.extracted += m.extracted;
  media.interleaved += m.interleaved;
  media.missingNames.insert(media.missingNames.end(), m.missingNames.begin(), m.missingNames.end());
  if (media.logPath.empty()) media.logPath = m.logPath;
  mergedPairs += other.mergedPairs;
}

AafSet::AafSet(const std::string &destDir) {
  aafs_.emplace_back(new Aaf);
  options().destDir = destDir;
  options().toNative = toNativeColor; // colors in the project file in this system's order
}

// Reads an AAF and finds its media with the progress window. Returns false when it cannot be read or the user
// cancelled, with the reason in `error` (empty for an unexpected problem).
static bool readAaf(HWND parent, const std::string &path, Importer &importer, const ImportOptions &opt,
                    std::string *error, bool *cancelled) {
  const bool read = runWithProgress(
      parent,
      [&](const Progress &progress) {
        progress(0.0, "Reading " + baseName(path));
        if (!importer.load(path, opt, error)) return false;
        progress(0.6, "Looking for linked media");
        importer.locateMedia(opt);
        importer.setMergeStereo(opt.mergeStereo);
        return true;
      },
      cancelled);
  return read && !*cancelled;
}

bool AafSet::readFirst(const std::string &aaf, std::string *error) {
  applyLook();
  const std::string rules = readSetting("rules"); // the folder sort rules (edited in the dialog)
  setSortRules(rules.empty() ? std::vector<SortRule>() : sortRulesFromText(rules));

  ImportOptions &opt = options();
  opt.trackTemplate = readSetting("template"); // the track template added on import (chosen in the dialog)
  opt.searchFolders = loadMediaFolders();      // newest first: the first folder that has a file wins
  bool cancelled = false;
  if (!readAaf(GetMainHwnd(), aaf, importer(), opt, error, &cancelled)) {
    if (cancelled) *error = "Import cancelled.";
    else if (error->empty()) *error = kUnexpected; // the worker caught an exception and logged it
    return false;
  }
  defaultDest_ = opt.destDir;
  loadSettings(opt);
  importer().setMergeStereo(opt.mergeStereo);
  return true;
}

// Upper and lower case count as the same, as on macOS and Windows.
bool AafSet::contains(const std::string &path) const {
  for (const auto &aaf : aafs_)
    if (lower(aaf->importer.session().aafPath) == lower(path)) return true;
  return false;
}

int AafSet::readMore(HWND parent, const std::vector<std::string> &files, std::string *message) {
  int added = 0;
  std::vector<std::string> skipped, failed;
  for (const std::string &file : files) {
    if (contains(file)) {
      skipped.push_back(baseName(file));
      continue;
    }
    std::unique_ptr<Aaf> aaf(new Aaf);
    aaf->options = options(); // the same options, the same offset
    std::string error;
    bool cancelled = false;
    if (readAaf(parent, file, aaf->importer, aaf->options, &error, &cancelled)) {
      aafs_.push_back(std::move(aaf));
      added++;
      continue;
    }
    if (cancelled) break;
    failed.push_back(baseName(file) + (error.empty() ? std::string() : ": " + error));
    logError("Adding " + baseName(file) + ": " + (error.empty() ? std::string("unexpected error") : error),
             false); // minor: the other AAFs of the import still work
  }

  message->clear();
  if (!skipped.empty())
    *message += "Already in this import: " + skipped[0] + (skipped.size() > 1 ? " and more." : ".") + " ";
  if (!failed.empty()) *message += "Not added: " + failed[0] + (failed.size() > 1 ? " (and more)." : ".");
  return added;
}

// Takes an AAF out of the import; the ones after it move up.
void AafSet::remove(int index) {
  if (index == 0) firstOff_ = true; // the first AAF holds the window's own data: it is only left out
  else if (index > 0 && index < count()) aafs_.erase(aafs_.begin() + index);
}

void AafSet::attachTo(DialogHost &host) {
  host.reelCount = [this]() { return count(); };
  host.reelAt = [this](int i, Importer **importer, ImportOptions **opt) {
    if (i < 0 || i >= count()) return false;
    *importer = &aafs_[(size_t)i]->importer;
    *opt = &aafs_[(size_t)i]->options;
    return true;
  };
  host.reelHidden = [this](int i) { return i == 0 && firstOff_; };
  host.removeReel = [this](int i) { remove(i); };
  host.addReels = [this](HWND parent, std::string *message) {
    return readMore(parent, pickAafs(parent, "OLAAF: add reels (choose one or more AAFs)"), message);
  };
}

void AafSet::remember() const {
  const ImportOptions &opt = aafs_[0]->options;
  saveSettings(opt, defaultDest_);
  saveMediaFolders(opt.searchFolders); // Locate puts its folder first
}

// Writes one AAF's media with the progress window and counts its merged stereo pairs.
static bool writeMedia(Importer &importer, ImportOptions &opt, ImportResult *result, std::string *error) {
  for (const Track &track : importer.session().tracks) result->mergedPairs += !track.mergedFrom.empty();
  bool cancelled = false;
  const bool written = runWithProgress(
      GetMainHwnd(),
      [&](const Progress &progress) {
        if (!importer.prepareMedia(opt, &result->media, progress)) return false;
        progress(1.0, "Building your Reaper session");
        return true;
      },
      &cancelled);
  if (cancelled) *error = "Import cancelled. Files that were already written stay in the audio folder.";
  return written && !cancelled;
}

bool AafSet::finish(ImportResult *result, std::string *error) {
  const bool combine = count() > 1 || firstOff_;
  std::vector<Session> sessions;
  std::vector<double> shift; // relative to the first AAF's start: the project is built with its offset
  for (const auto &aaf : aafs_) {
    if (firstOff_ && aaf == aafs_[0]) continue; // its tab was closed
    ImportResult one;
    if (!writeMedia(aaf->importer, aaf->options, &one, error)) return false;
    result->add(one);
    if (!combine) continue;
    sessions.push_back(aaf->importer.session());
    shift.push_back(aaf->options.tcOffset - options().tcOffset);
  }

  // combineReels shifts its first reel too, so the offsets stay right without the first AAF.
  if (!sessions.empty()) importer().adoptSession(combineReels(sessions, shift, options().reelsShareTracks));
  return true;
}

} // namespace olaaf
