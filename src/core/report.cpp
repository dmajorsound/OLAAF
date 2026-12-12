// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Writes the import report (see report.h): a plain text file in sections (checks, placement, options, tracks, missing
// media, notes), with the technical log of the media stage appended at the end.

#include "report.h"

#include <cmath>
#include <cstdio>
#include <ctime>

#include "audiofile.h"
#include "util.h"

namespace olaaf {

// Formats a frame rate for people: "25 fps" for whole rates, "23.976 fps" for the others.
static std::string fpsName(double f) {
  if (std::fabs(f - std::lround(f)) < 0.001) return strprintf("%d fps", (int)std::lround(f));
  return strprintf("%.3f fps", f);
}

// Writes a readable report of the import next to the REAPER project (or in the audio folder while the project is not
// saved yet). pf and ps are the project's frame rate and sample rate (0 = unknown), `merged` the number of combined
// .L / .R pairs. The technical log is appended and then deleted. Returns the report's path, or "" if it could not be
// written.
std::string writeImportReport(Session &s, const ImportOptions &opt, const MediaReport &rep, int merged, double pf,
                              double ps, const std::string &rppPath, const char *version) {
  const char *rpp = rppPath.c_str();
  std::string dir = rpp[0] ? dirName(rpp) : (!rep.logPath.empty() ? dirName(rep.logPath) : opt.destDir);
  if (dir.empty()) return std::string();
  std::string path = joinPath(dir, "OLAAF import report - " + safeFileName(baseName(s.aafPath)) + ".txt");
  std::string r;
  time_t now = time(nullptr);
  char when[64] = "";
  strftime(when, sizeof(when), "%Y-%m-%d %H:%M", localtime(&now));
  r += "OLAAF import report\n===================\n\n";
  r += strprintf("Date:            %s   (OLAAF %s)\n", when, version);
  r += "AAF:             " + baseName(s.aafPath) + "\n                 " + s.aafPath + "\n";
  r += strprintf("Made with:       %s %s %s\n", s.company.c_str(), s.product.c_str(), s.version.c_str());
  r += std::string("REAPER project:  ") + (rpp[0] ? rpp : "(not saved yet)") + "\n\n";

  // The checks: frame rate and sample rate against the project, and whether all media was found.
  bool fpsOk = pf <= 0 || std::fabs(pf - s.fps) < 0.01, srOk = ps <= 0 || std::fabs(ps - s.sampleRate) < 1;
  int missing = rep.missing;
  r += "Checks\n------\n";
  r += strprintf("Frame rate:      AAF %s, project %s   %s\n", fpsName(s.fps).c_str(),
                 pf > 0 ? fpsName(pf).c_str() : "unknown",
                 pf <= 0 ? ""
                 : fpsOk ? "OK"
                         : "MISMATCH");
  r += strprintf("Sample rate:     AAF %d Hz, project %s   %s\n", s.sampleRate,
                 ps > 0 ? strprintf("%g Hz", ps).c_str() : "unknown",
                 ps <= 0 ? ""
                 : srOk  ? "OK"
                         : "MISMATCH");
  r += strprintf("Media:           %d found, %d missing   %s\n\n", rep.found, missing, missing ? "CHECK" : "OK");

  // Placement: where the AAF starts, where it lands in REAPER, and the offset between them.
  r += "Placement\n---------\n";
  r += "AAF starts at:   " + formatTC(s.firstClip(), s.fps) + "\n";
  r += "In REAPER at:    " + formatTC(s.firstClip() + opt.tcOffset, s.fps) + "\n";
  r += std::string("Offset:          ") + (opt.tcOffset < 0 ? "-" : "+") + formatTC(std::fabs(opt.tcOffset), s.fps) +
       "\n\n";

  // The options that shaped this import.
  r += "Options\n-------\n";
  r += std::string("Fades:           ") + (opt.fades ? "on" : "off") + "\n";
  r += strprintf("Stereo:          %s%s\n", opt.mergeStereo ? "combine .L / .R" : "as in the AAF",
                 merged ? strprintf(" (%d pairs combined)", merged).c_str() : "");
  r += std::string("Clip gain:       ") +
       (!opt.clipGain         ? "off"
        : opt.clipGainToTrack ? "on the track"
                              : "on the items") +
       "\n";
  r += std::string("Markers:         ") +
       (!opt.markers        ? std::string("off")
        : s.markers.empty() ? std::string("none in the AAF")
                            : strprintf("%zu", s.markers.size())) +
       "\n";
  r += std::string("Folders:         ") + (opt.folders ? "on" : "off") + "\n";
  r += std::string("Video:           ") +
       (s.video.empty()                ? "none in the AAF"
        : !opt.video                   ? std::string("off")
        : s.video[0].foundPath.empty() ? "not found: " + s.video[0].name
                                       : baseName(s.video[0].foundPath)) +
       "\n";
  r += std::string("Audio:           ") + (opt.copyToSubdir ? "copied into " : "left in place; converted files in ") +
       (rep.logPath.empty() ? opt.destDir : dirName(rep.logPath)) + "\n";
  r += strprintf("Files written:   %d converted to Broadcast WAV, %d copied, %d extracted, %d combined\n\n",
                 rep.converted, rep.copied, rep.extracted, rep.interleaved);

  // Every imported track with its channel format, folder, target track and event counts, then the tracks left out.
  int nt = 0;
  for (auto &t : s.tracks) nt += t.import;
  r += strprintf("Tracks (%d imported)\n--------------------\n", nt);
  for (auto &t : s.tracks) {
    if (!t.import) continue;
    int ev = 0, mu = 0, rm = 0, sw = 0;
    for (auto &c : t.clips) {
      if (c.excluded) rm++;
      else ev++;
      mu += c.mute && !c.excluded;
      sw += c.swapLR && !c.excluded;
    }
    std::string line = "  " + t.name +
                       strprintf("  (%s)", t.channels == 1   ? "mono"
                                           : t.channels == 2 ? "stereo"
                                                             : "multichannel");
    if (opt.folders && !t.group.empty())
      if (Folder *f = s.folder(t.group)) line += "  folder: " + f->name;
    if (!t.targetName.empty()) line += "  onto REAPER track: " + t.targetName;
    line += strprintf("  - %d event%s", ev, ev == 1 ? "" : "s");
    if (mu) line += strprintf(", %d muted", mu);
    if (rm) line += strprintf(", %d removed", rm);
    if (sw) line += strprintf(", %d with left / right exchanged", sw);
    r += line + "\n";
  }
  bool anyOff = false;
  for (auto &t : s.tracks)
    if (!t.import) {
      if (!anyOff) r += "\nNot imported (unticked):\n";
      anyOff = true;
      r += "  " + t.name + "\n";
    }

  // Missing media and the notes collected while reading and preparing (libAAF's own messages stay in the technical
  // log).
  if (!rep.missingNames.empty()) {
    r += "\nMissing media (offline items in REAPER)\n---------------------------------------\n";
    for (auto &n : rep.missingNames) r += "  " + n + "\n";
  }
  int shown = 0;
  for (auto &w : s.warnings) {
    if (w.rfind("AAF: ", 0) == 0) continue;
    if (!shown++) r += "\nNotes\n-----\n";
    r += "  " + w + "\n";
  }
  // The technical log of the media stage, appended and then removed so only one file is left.
  if (!rep.logPath.empty())
    if (FILE *lf = openUtf8(rep.logPath, "rb")) {
      r += "\n\nTechnical details\n=================\n\n";
      char buf[65536];
      size_t n;
      while ((n = fread(buf, 1, sizeof(buf), lf)) > 0) r.append(buf, n);
      fclose(lf);
      std::remove(rep.logPath.c_str());
    }

  // Write the report in one go.
  FILE *f = openUtf8(path, "wb");
  if (!f) return std::string();
  fwrite(r.data(), 1, r.size(), f);
  fclose(f);
  return path;
}

} // namespace olaaf
