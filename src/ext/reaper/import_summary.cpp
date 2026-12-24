// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The texts declared in import_summary.h.

#include "import_summary.h"

#include <algorithm>

#include "../../core/report.h"
#include "../../core/util.h"
#include "../update.h"
#include "api.h"
#include "host.h"

namespace olaaf {

// How many missing files and how many notes the message box lists before it says that there are more.
static const size_t kListed = 8;

// Lists the files that are missing.
static std::string missingFiles(const MediaReport &media) {
  if (!media.missing) return "";
  std::string text = strprintf("\n%d files are missing and show as offline items:\n", media.missing);
  const size_t names = media.missingNames.size();
  for (size_t i = 0; i < std::min(names, kListed); i++) text += "  " + media.missingNames[i] + "\n";
  if (names > kListed) text += strprintf("  ... and %d more\n", (int)(names - kListed));
  return text;
}

// Lists the notes from the reading, without the messages of the AAF parser.
static std::string notes(const Session &session) {
  std::string text;
  size_t shown = 0;
  for (const std::string &warning : session.warnings) {
    if (warning.rfind("AAF: ", 0) == 0) continue; // parser noise
    if (shown == kListed) return text + "  ...\n";
    if (!shown++) text = "\nNotes:\n";
    text += "  " + warning + "\n";
  }
  return text;
}

std::string importSummary(const Session &session, const ImportResult &result) {
  int clips = 0, tracks = 0;
  for (const Track &track : session.tracks)
    if (track.import) {
      tracks++;
      clips += (int)track.clips.size();
    }
  std::string text = strprintf("%s\n%s %s\n\n%d tracks, %d clips", session.name.c_str(), session.product.c_str(),
                               session.version.c_str(), tracks, clips);
  if (result.mergedPairs) text += strprintf(", %d .L/.R pairs merged to stereo", result.mergedPairs);
  text += "\n";
  const MediaReport &media = result.media;
  if (media.extracted) text += strprintf("%d embedded files extracted\n", media.extracted);
  if (media.converted) text += strprintf("%d files converted to Broadcast WAV\n", media.converted);
  if (media.copied) text += strprintf("%d WAV files copied\n", media.copied);
  if (media.interleaved) text += strprintf("%d multichannel files combined\n", media.interleaved);
  text += missingFiles(media);
  if (!media.logPath.empty()) text += "\nImport report: " + media.logPath + "\n";
  return text + notes(session);
}

std::string writeReport(AafSet &aafs, const ImportResult &result) {
  char project[4096] = "";
  EnumProjects(-1, project, sizeof(project));
  bool dropFrame = false;
  const double fps = TimeMap_curFrameRate(nullptr, &dropFrame);
  return writeImportReport(aafs.importer().session(), aafs.options(), result.media, result.mergedPairs, fps,
                           projectSampleRate(), project, OLAAF_VERSION_STRING);
}

} // namespace olaaf
