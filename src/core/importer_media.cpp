// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The audio and video files of an import: unpacking embedded audio for the dialog, finding linked files, and making all
// of them ready for REAPER.

#include "importer.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "audiofile.h"
#include "media_finder.h"
#include "media_preparer.h"
#include "util.h"

namespace olaaf {

// ---- Embedded audio ----

// Returns a folder name for an AAF's unpacked embedded audio: a hash of its path, size and date, so a changed AAF
// gets a new folder.
std::string embeddedCacheName(const std::string &aafPath) {
  uint64_t size = 0;
  int64_t changed = 0;
  fileStamp(aafPath, &size, &changed);
  const std::string stamp = strprintf("|%llu|%lld", (unsigned long long)size, (long long)changed);
  return strprintf("%016llx", (unsigned long long)textHash(lower(aafPath) + stamp));
}

// Counts the embedded files that have no preview file yet, and their size in bytes (for the question whether to
// unpack them).
int Importer::embeddedCount(uint64_t *bytes) const {
  int n = 0;
  uint64_t b = 0;
  for (auto &m : s_.media)
    if (m.kind == MediaKind::Embedded && m.foundPath.empty()) {
      n++;
      b += (uint64_t)std::max<int64_t>(0, m.length) * (uint64_t)std::max(1, m.channels) *
           (uint64_t)(std::max(8, m.bits) / 8);
    }
  if (bytes) *bytes = b;
  return n;
}

// Unpacks one embedded file into `dir` for the dialog's waveforms and listening. Returns its path, or "".
std::string Importer::extractEmbeddedPreview(int media, const std::string &dir) {
  if (!aaf_ || media < 0 || media >= (int)s_.media.size() || !makeDirs(dir)) return "";
  return aaf_->extractEmbedded(s_.media[(size_t)media], dir);
}

// Uses an earlier, complete unpacking: index.txt has one line per embedded file, "media index <tab> file name". Only
// when every embedded file is listed and still there are the paths taken over.
bool Importer::loadEmbeddedCache(const std::string &dir) {
  std::string index;
  if (!readWholeFile(joinPath(dir, "index.txt"), &index)) return false;
  std::map<int, std::string> got;
  for (const std::string &line : splitText(index, '\n')) {
    const size_t tab = line.find('\t');
    if (tab != std::string::npos) got[atoi(line.c_str())] = joinPath(dir, line.substr(tab + 1));
  }
  for (size_t i = 0; i < s_.media.size(); i++)
    if (s_.media[i].kind == MediaKind::Embedded && (!got.count((int)i) || !fileExists(got[(int)i]))) return false;
  for (size_t i = 0; i < s_.media.size(); i++)
    if (s_.media[i].kind == MediaKind::Embedded) s_.media[i].foundPath = got[(int)i];
  return true;
}

// Writes index.txt for a complete unpacking (nothing when any embedded file is still missing).
void Importer::saveEmbeddedCache(const std::string &dir) const {
  std::string text;
  for (size_t i = 0; i < s_.media.size(); i++) {
    if (s_.media[i].kind != MediaKind::Embedded) continue;
    if (s_.media[i].foundPath.empty()) return; // not complete: no index
    text += strprintf("%d\t", (int)i) + baseName(s_.media[i].foundPath) + "\n";
  }
  if (!text.empty()) writeWholeFile(joinPath(dir, "index.txt"), text);
}

// ---- Linked files ----

// Guesses what a file is from its extension.
static MediaKind kindOfFile(const std::string &path) {
  const std::string ext = lower(fileExt(path));
  if (ext == "mxf") return MediaKind::Mxf;
  if (ext == "aif" || ext == "aiff" || ext == "aifc") return MediaKind::Aiff;
  return MediaKind::Wav;
}

// Finds every linked media file and the video on disk. Embedded audio is skipped; nothing is written.
void Importer::locateMedia(const ImportOptions &opt) {
  MediaFinder finder(opt.searchFolders, s_.aafPath);
  for (VideoClip &v : s_.video)
    if (!fileExists(v.foundPath)) v.foundPath = finder.find(v.originalUri);
  for (Media &m : s_.media) {
    if (m.kind == MediaKind::Embedded || fileExists(m.foundPath)) continue;
    m.foundPath = finder.find(m.originalUri);
    if (!m.foundPath.empty() && m.kind == MediaKind::Unknown) m.kind = kindOfFile(m.foundPath);
  }
}

bool Importer::prepareMedia(const ImportOptions &opt, MediaReport *rep, const Progress &progress) {
  MediaPreparer preparer(s_, aaf_.get(), opt, progress);
  if (!preparer.run()) return false;
  if (rep) *rep = preparer.report();
  return true;
}

} // namespace olaaf
