// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// olaaf-cli: converts an AAF into a REAPER project (.rpp) with the same core code as the extension, without a
// dialog. It is used for testing without REAPER and for batch conversion, and prints what it found and wrote.

#include "../core/importer.h"
#include "../core/report.h"
#include "../core/util.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace olaaf;

// Prints the command line options.
static void usage() {
  printf("olaaf-cli - AAF to REAPER project\n\n"
         "usage: olaaf-cli [options] input.aaf output.rpp\n\n"
         "  --dest <dir>        where audio is written (default: folder of output.rpp)\n"
         "  --subdir <name>     subfolder name (default: <AAF name>_Audio)\n"
         "  --copy              copy WAVs into the subfolder (default: reference them where they are)\n"
         "  --media <dir>       extra folder to search for linked media (repeatable)\n"
         "  --offset <TC>       timecode offset, e.g. -10:00:00:00\n"
         "  --no-merge          keep .L/.R tracks separate\n"
         "  --no-fades          skip fades\n"
         "  --no-gain           skip clip gain\n"
         "  --gain-to-track     clip gain into the track volume envelope\n"
         "  --no-pt-fades       keep Pro Tools rendered fade clips\n"
         "  --relative          media paths relative to the .rpp (portable project folder)\n"
         "  --list              only print what would be imported\n");
}

// What was asked for on the command line.
struct Arguments {
  ImportOptions opt;
  std::string in, out, offset;
  bool list = false, help = false, relative = false;
};

// Reads the command line. The first argument that isn't an option is the AAF, the next one the project.
static Arguments parseArguments(int argc, char **argv) {
  Arguments args;
  ImportOptions &opt = args.opt;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--dest") opt.destDir = next();
    else if (a == "--subdir") opt.subdir = next();
    else if (a == "--no-copy") opt.copyToSubdir = false;
    else if (a == "--copy") opt.copyToSubdir = true;
    else if (a == "--media") opt.searchFolders.push_back(next());
    else if (a == "--offset") args.offset = next();
    else if (a == "--no-merge") opt.mergeStereo = false;
    else if (a == "--no-fades") opt.fades = false;
    else if (a == "--no-gain") opt.clipGain = false;
    else if (a == "--gain-to-track") opt.clipGainToTrack = true;
    else if (a == "--no-pt-fades") opt.read.proToolsTrueFades = false;
    else if (a == "--relative") args.relative = true;
    else if (a == "--list") args.list = true;
    else if (a == "-h" || a == "--help") args.help = true;
    else if (args.in.empty()) args.in = a;
    else args.out = a;
  }
  return args;
}

// Prints what the AAF holds: its format, one line per track, and where the media are.
static void printSession(const Session &s, int merged) {
  printf("%s  (%s %s)\n", s.name.c_str(), s.product.c_str(), s.version.c_str());
  printf("%d Hz / %d bit, %.3g fps%s, start %s, first clip %s\n", s.sampleRate, s.bits, s.fps, s.dropFrame ? " DF" : "",
         formatTC(s.start, s.fps).c_str(), formatTC(s.firstClip(), s.fps).c_str());

  size_t allClips = 0;
  int allFades = 0, allGains = 0;
  for (const Track &t : s.tracks) {
    int fades = 0, gains = 0;
    for (const Clip &c : t.clips) {
      fades += (c.fadeIn.len > 0) + (c.fadeOut.len > 0);
      gains += std::fabs(c.gain - 1.0) > 1e-6;
    }
    allClips += t.clips.size();
    allFades += fades;
    allGains += gains;
    const char *channels = t.channels == 2 ? "stereo" : t.channels == 1 ? "mono  " : "multi ";
    printf("  %-28s %s %3zu clips  %3d fades  %3d gains%s%s\n", t.name.c_str(), channels, t.clips.size(), fades, gains,
           t.mergedFrom.empty() ? "" : "   merged from ", t.mergedFrom.c_str());
  }

  int found = 0, missing = 0, embedded = 0;
  for (const Media &m : s.media) {
    if (m.kind == MediaKind::Embedded) embedded++;
    else if (fileExists(m.foundPath)) found++;
    else missing++;
  }
  printf("%zu tracks, %zu clips, %d fades, %d clip gains, %d stereo merges\n", s.tracks.size(), allClips, allFades,
         allGains, merged);
  printf("media: %zu files, %d embedded, %d found, %d missing\n", s.media.size(), embedded, found, missing);
}

// Prints the warnings collected so far.
static void printWarnings(const Session &s) {
  for (const std::string &w : s.warnings) printf("warning: %s\n", w.c_str());
}

// Reads the options and the AAF, prints a summary of its tracks and media, writes the media and the project, and
// writes the import report next to it. With --list it only prints the summary. Returns 0 on success, 1 for bad
// arguments, 2 when the AAF cannot be read and 3 when the project cannot be written.
int main(int argc, char **argv) {
  Arguments args = parseArguments(argc, argv);
  ImportOptions &opt = args.opt;
  if (args.help || args.in.empty() || (args.out.empty() && !args.list)) {
    usage();
    return args.help ? 0 : 1;
  }

  Importer imp;
  std::string err;
  if (!imp.load(args.in, opt, &err)) {
    fprintf(stderr, "error: %s\n", err.c_str());
    return 2;
  }
  Session &s = imp.session();
  if (!args.offset.empty() && !parseTC(args.offset, s.fps, &opt.tcOffset)) {
    fprintf(stderr, "error: bad timecode offset \"%s\"\n", args.offset.c_str());
    return 1;
  }
  if (opt.destDir.empty()) opt.destDir = dirName(args.out.empty() ? args.in : args.out);
  if (args.relative) opt.relativeTo = dirName(args.out);

  // Find the linked media, then combine .L / .R pairs as the extension does.
  imp.locateMedia(opt);
  const int merged = opt.mergeStereo ? imp.mergeStereoTracks() : 0;
  printSession(s, merged);
  if (args.list) {
    printWarnings(s);
    return 0;
  }

  // Write the media (extracted, converted, copied or combined), then the project and the report.
  MediaReport rep;
  imp.prepareMedia(opt, &rep, nullptr);
  printf("written: %d extracted, %d converted to BWF, %d copied, %d combined; %d missing\n", rep.extracted,
         rep.converted, rep.copied, rep.interleaved, rep.missing);
  printWarnings(s);
  if (!writeWholeFile(args.out, imp.projectRpp(opt))) {
    fprintf(stderr, "error: cannot write %s\n", args.out.c_str());
    return 3;
  }
  printf("project: %s\n", args.out.c_str());
  const std::string report = writeImportReport(s, opt, rep, merged, 0, 0, args.out, "cli");
  if (!report.empty()) printf("report: %s\n", report.c_str());
  return 0;
}
