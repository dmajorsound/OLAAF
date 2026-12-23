// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Makes the audio of an import ready for REAPER.

#include "media_preparer.h"

#include <algorithm>
#include <cstdio>
#include <utility>

#include "audiofile.h"
#include "util.h"

namespace olaaf {

// Returns whether a kind of file has to be rewritten as Broadcast WAV.
static bool needsConversion(MediaKind kind) { return kind == MediaKind::Mxf || kind == MediaKind::Aiff; }

MediaPreparer::MediaPreparer(Session &session, AafFile *aaf, const ImportOptions &opt, const Progress &progress)
    : s_(session), aaf_(aaf), opt_(opt), progress_(progress), used_(session.usedMedia()) {
  folder_ = opt.destDir.empty() ? dirName(s_.aafPath) : opt.destDir;
  if (opt.copyToSubdir) folder_ = joinPath(folder_, opt.subdir.empty() ? defaultSubdir(s_) : safeFileName(opt.subdir));
}

bool MediaPreparer::ensureFolder() {
  if (!folderMade_) folderMade_ = makeDirs(folder_);
  return folderMade_;
}

bool MediaPreparer::ensureFolderOrWarn() {
  if (ensureFolder()) return true;
  s_.warnings.push_back("Cannot create folder " + folder_);
  return false;
}

bool MediaPreparer::announce(const std::string &what) {
  return !progress_ || progress_((double)step_ / (double)(used_.size() + 1), what);
}

bool MediaPreparer::run() {
  for (int index : used_) {
    Media &m = s_.media[(size_t)index];
    const char *verb = m.kind == MediaKind::Embedded ? "Extracting"
                       : needsConversion(m.kind)     ? "Converting"
                       : opt_.copyToSubdir           ? "Copying"
                                                     : "Linking";
    const std::string name = m.kind == MediaKind::Embedded || m.foundPath.empty() ? m.name : baseName(m.foundPath);
    if (!announce(strprintf("%s %s  \xc2\xb7  %d / %d", verb, name.c_str(), (int)step_ + 1, (int)used_.size())))
      return false;
    step_++;
    prepareFile(m);
  }
  for (Track &t : s_.tracks) {
    if (!t.import) continue;
    for (Clip &c : t.clips)
      if (!c.excluded && !assignFile(c)) return false;
  }
  removeUnusedFiles();
  if (ensureFolder()) writeLog();
  if (progress_) progress_(1.0, "Done");
  return true;
}

// ---- One media file ----

void MediaPreparer::prepareFile(Media &m) {
  if (m.kind == MediaKind::Embedded) return extract(m);
  if (!fileExists(m.foundPath)) {
    report_.missing++;
    report_.missingNames.push_back(m.name);
    // Keep the original location so REAPER shows the item offline and it can be relinked.
    m.outPath = uriToPath(m.originalUri);
    return;
  }
  report_.found++;
  if (needsConversion(m.kind)) convert(m);
  else if (opt_.copyToSubdir) copy(m);
  else m.outPath = m.foundPath;
}

// Writes embedded audio out of the AAF.
void MediaPreparer::extract(Media &m) {
  if (!ensureFolderOrWarn()) return;

  // Already unpacked for the dialog's waveforms: that file is copied.
  if (fileExists(m.foundPath)) {
    const std::string out = joinPath(folder_, baseName(m.foundPath));
    if (fileExists(out) || copyFile(m.foundPath, out)) {
      m.outPath = out;
      report_.extracted++;
      return;
    }
  }
  m.outPath = aaf_->extractEmbedded(m, folder_);
  if (m.outPath.empty()) s_.warnings.push_back("Could not extract embedded audio \"" + m.name + "\".");
  else report_.extracted++;
}

// Rewrites MXF or AIFF as Broadcast WAV with its timecode. When that fails, the event gets the file as it is.
void MediaPreparer::convert(Media &m) {
  PcmInfo info;
  const bool readable = m.kind == MediaKind::Mxf ? readMxfInfo(m.foundPath, &info) : readAiffInfo(m.foundPath, &info);
  if (!readable) {
    s_.warnings.push_back("\"" + baseName(m.foundPath) + "\": " + info.error + ".");
    m.outPath = m.foundPath;
    return;
  }
  if (!ensureFolderOrWarn()) return;
  const std::string out = uniquePath(joinPath(folder_, safeFileName(stemName(m.foundPath)) + ".wav"));
  const int64_t start = info.timeReference >= 0 ? info.timeReference : m.timeReference;
  std::string err;
  if (convertToBwf(m.foundPath, info, out, start, m.name, &err)) {
    m.outPath = out;
    report_.converted++;
  } else {
    s_.warnings.push_back(err);
    m.outPath = m.foundPath;
  }
}

// Copies a WAV into the audio folder. The same source may be listed twice; it is copied once.
void MediaPreparer::copy(Media &m) {
  if (!ensureFolderOrWarn()) return;
  const std::string out = joinPath(folder_, baseName(m.foundPath));
  if (fileExists(out) || copyFile(m.foundPath, out)) {
    m.outPath = out;
    report_.copied++;
  } else {
    s_.warnings.push_back("Could not copy " + m.foundPath);
    m.outPath = m.foundPath;
  }
}

// ---- The files of the events ----

// Returns REAPER's channel mode for an event that plays one file: 3 = left only, 4 = right only, and so on up for files
// with more channels, 1 = left and right exchanged, 0 = as it is.
static int channelMode(const Clip &c, const Media &m) {
  const int channel = c.sources[0].channel;
  if (channel > 0) return m.channels >= 2 ? 2 + channel : 0;
  return m.channels == 2 && c.swapLR ? 1 : 0;
}

bool MediaPreparer::assignFile(Clip &c) {
  c.chanMode = 0;
  if (c.sources.empty() || c.sources[0].media < 0) return true;

  // Left and right exchanged: an L / R pair is interleaved the other way round (this is the last step before the
  // session is written, so the clip can be changed here).
  if (c.swapLR && c.sources.size() == 2) {
    std::swap(c.sources[0], c.sources[1]);
    c.swapLR = false;
  }

  // One source, or all channels of one multichannel file: the file itself.
  const int first = c.sources[0].media;
  const Media &m = s_.media[(size_t)first];
  c.outPath = m.outPath;
  if (c.sources.size() == 1) c.chanMode = channelMode(c, m);
  if (std::all_of(c.sources.begin(), c.sources.end(), [&](const Source &src) { return src.media == first; }))
    return true;
  return interleave(c);
}

// Makes one file from the mono files of an event, once per combination of files. Where that is not possible the event
// keeps the file of its first channel, which is also visible and can be relinked in REAPER when it is offline.
bool MediaPreparer::interleave(Clip &c) {
  std::vector<int> key;
  for (const Source &src : c.sources) key.push_back(src.media);
  const auto done = interleaved_.find(key);
  if (done != interleaved_.end()) {
    c.outPath = done->second;
    return true;
  }

  bool allMono = true;
  std::vector<std::string> files;
  for (int index : key) {
    if (index < 0 || !fileExists(s_.media[(size_t)index].outPath)) return true;
    allMono = allMono && s_.media[(size_t)index].channels == 1;
    files.push_back(s_.media[(size_t)index].outPath);
  }
  if (!allMono) {
    s_.warnings.push_back("\"" + c.name +
                          "\": channels from multichannel files are not combined yet, only the first is used.");
    return true;
  }
  std::vector<PcmInfo> infos(files.size());
  for (size_t i = 0; i < files.size(); i++)
    if (!readWavInfo(files[i], &infos[i])) return true;
  if (!ensureFolder()) return true;

  const Media &first = s_.media[(size_t)key[0]];
  const std::string base = safeFileName(stemName(first.outPath)), channels = std::to_string(key.size());
  const std::string out = uniquePath(joinPath(folder_, base + "_" + channels + "ch.wav"));
  const int64_t start = infos[0].timeReference >= 0 ? infos[0].timeReference : first.timeReference;
  if (!announce("Combining " + base + " to " + channels + " channels")) return false;
  std::string err;
  if (interleaveToBwf(files, infos, out, start, first.name, &err)) {
    interleaved_[key] = out;
    c.outPath = out;
    report_.interleaved++;
  } else s_.warnings.push_back(err);
  return true;
}

// ---- Afterwards ----

// Returns the files of all events on the tracks that are on.
static std::set<std::string> filesOfEvents(const Session &s) {
  std::set<std::string> files;
  for (const Track &t : s.tracks)
    if (t.import)
      for (const Clip &c : t.clips) files.insert(c.outPath);
  return files;
}

// Deletes the files OLAAF wrote that no event uses any more, for example the mono halves of a combined stereo file.
void MediaPreparer::removeUnusedFiles() {
  const std::set<std::string> files = filesOfEvents(s_);
  for (int index : used_) {
    const Media &m = s_.media[(size_t)index];
    const bool written = m.kind == MediaKind::Embedded || needsConversion(m.kind) || opt_.copyToSubdir;
    if (written && !m.outPath.empty() && m.outPath != m.foundPath && !files.count(m.outPath) && fileExists(m.outPath))
      removePath(m.outPath);
  }
}

// Returns the name of a kind of media in the log.
static const char *kindName(MediaKind kind) {
  switch (kind) {
  case MediaKind::Embedded: return "embedded";
  case MediaKind::Mxf: return "mxf";
  case MediaKind::Aiff: return "aiff";
  case MediaKind::Wav: return "wav";
  case MediaKind::Unknown: break;
  }
  return "?";
}

// Writes a plain text log next to the audio, so problems can be traced on any machine. It is appended to the import
// report later.
void MediaPreparer::writeLog() {
  report_.logPath = joinPath(folder_, "OLAAF import log.txt");
  FILE *f = openUtf8(report_.logPath, "wb");
  if (!f) return;
  fprintf(f, "OLAAF import log\nAAF: %s\n%s %s %s\n%d Hz, %.3g fps, start %s\ndestination: %s\n\n", s_.aafPath.c_str(),
          s_.company.c_str(), s_.product.c_str(), s_.version.c_str(), s_.sampleRate, s_.fps,
          formatTC(s_.start, s_.fps).c_str(), folder_.c_str());

  const std::set<std::string> files = filesOfEvents(s_);
  for (int index : used_) {
    const Media &m = s_.media[(size_t)index];
    const char *note = fileExists(m.outPath)    ? ""
                       : files.count(m.outPath) ? "   (MISSING)"
                                                : "   (combined into a multichannel file)";
    fprintf(f, "[%s] %s\n  aaf:  %s\n  found: %s\n  used: %s%s\n", kindName(m.kind), m.name.c_str(),
            m.originalUri.c_str(), m.foundPath.empty() ? "-" : m.foundPath.c_str(), m.outPath.c_str(), note);
  }

  fprintf(f, "\ntracks:\n");
  for (const Track &t : s_.tracks) {
    if (!t.import) continue;
    fprintf(f, "  %s (%d ch, %zu clips)\n", t.name.c_str(), t.channels, t.clips.size());
    for (const Clip &c : t.clips)
      fprintf(f, "    %s  %.3f s  %s%s\n", formatTC(c.pos, s_.fps).c_str(), c.len, c.outPath.c_str(),
              fileExists(c.outPath) ? "" : "   (MISSING)");
  }

  if (!s_.warnings.empty()) fprintf(f, "\nnotes:\n");
  for (const std::string &warning : s_.warnings) fprintf(f, "  %s\n", warning.c_str());
  fclose(f);
}

} // namespace olaaf
