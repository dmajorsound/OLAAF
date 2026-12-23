// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The test renderer: draws the windows in a chosen state without REAPER (tests/render_dialog.cpp). Only built with
// OLAAF_DIALOG_TEST; the extension itself does not contain it.

#ifdef OLAAF_DIALOG_TEST

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../core/choices.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "edits.h"
#include "hit_test.h"
#include "import_window.h"
#include "moves.h"
#include "questions.h"
#include "rows.h"
#include "session_info.h"
#include "start_view.h"
#include "state.h"
#include "stereo_meter.h"
#include "view.h"
#include "widgets.h"

namespace olaaf {

// Everything a test picture can show is switched on with an environment variable.

// Returns the value of a test variable, or nullptr when it is not set.
static const char *env(const char *name) { return getenv(name); }

// Returns a test variable as a number, 0 when it is not set.
static int envInt(const char *name) { return env(name) ? atoi(env(name)) : 0; }

// Splits a list at `separator`. An empty text gives one empty part.
static std::vector<std::string> splitList(const std::string &text, char separator) {
  std::vector<std::string> parts;
  size_t from = 0;
  for (size_t to; (to = text.find(separator, from)) != std::string::npos; from = to + 1)
    parts.push_back(text.substr(from, to - from));
  parts.push_back(text.substr(from));
  return parts;
}

// The AAFs shown as tabs. The window's host asks for them through plain functions, so they are kept here.
struct TestReels {
  Importer *first = nullptr;
  ImportOptions *firstOptions = nullptr;
  bool hideFirst = false;
  std::vector<std::unique_ptr<Importer>> more;
  std::vector<std::unique_ptr<ImportOptions>> moreOptions;

  // Returns the AAF with the index i and its options, false when there is none.
  bool at(int i, Importer **imp, ImportOptions **opt) const {
    if (i < 0 || i > (int)more.size()) return false;
    *imp = i ? more[(size_t)i - 1].get() : first;
    *opt = i ? moreOptions[(size_t)i - 1].get() : firstOptions;
    return true;
  }
};
static TestReels g_reels;

// What both windows can show: the update note and the error log.
static void applyNotes(State &st) {
  if (env("OLAAF_UPD")) st.updTag = "v0.8.1";
  if (env("OLAAF_LOGOPEN")) st.logOpen = true;
  if (env("OLAAF_LOGBLINK")) st.logBlinkOn = false;
  if (const char *note = env("OLAAF_LOGNOTE")) st.logNote = note;
  if (env("OLAAF_THEMEMENU")) st.themeMenu = true;
}

// Draws the start window; OLAAF_START=2 with AAFs opened before.
static void paintStartTest(Importer &imp, HDC dc, const char *tip) {
  StartData data;
  if (envInt("OLAAF_START") == 2)
    data.recent = {imp.session().aafPath, "/data/projectx/aaf/show_reel2.aaf", "/data/projectx/aaf/show_edit_v1.aaf"};
  State st;
  st.start = &data;
  st.hwnd = (HWND)1;
  st.tip = tip ? tip : "";
  if (env("OLAAF_STARTHOVER")) st.startHover = 0;
  applyNotes(st);
  relayout(&st, kStartW, kStartH);
  paintStart(&st, dc);
  freeFonts(&st);
}

// Shows the whole edit with one selected, one removed and one muted event.
static void applyFirstView(State &st) {
  double a, b;
  sessionRange(st.imp->session(), &a, &b);
  st.viewStart = a - (b - a) * 0.02;
  st.viewLen = (b - a) * 1.04;
  st.tcAbs = 0;
  std::vector<Track> &tracks = st.imp->session().tracks;
  if (tracks.empty() || tracks[0].clips.size() <= 2) return;
  st.sel.insert(tracks[0].clips[2].id);
  st.imp->setExcluded({tracks[0].clips[1].id}, true);
  if (tracks[0].clips.size() > 3) tracks[0].clips[3].mute = true;
  st.edited = true;
}

// The panels and questions over the window.
static void applyPanels(State &st) {
  if (env("OLAAF_OPTS")) st.optsOpen = true;
  if (env("OLAAF_HELP")) st.helpOpen = true;
  if (env("OLAAF_RULES")) st.rulesOpen = true;
  if (env("OLAAF_EMBEDASK")) st.embedAsk = true;
  if (env("OLAAF_CHOICES")) st.choicesBack = true;
  if (env("OLAAF_MISSING")) {
    st.missingOpen = true;
    st.missScroll = envInt("OLAAF_MISSING");
  }
}

// The settings that change what is shown or imported.
static void applyOptions(State &st) {
  if (env("OLAAF_SHOWAUTO")) st.opt->showAutomation = true;
  if (const char *path = env("OLAAF_TPL")) st.opt->trackTemplate = path;
  if (const char *offset = env("OLAAF_TCOFF")) st.tcAbs = atof(offset);
  if (env("OLAAF_PEAKBUSY")) st.peaks.fakeProgress(envInt("OLAAF_PEAKBUSY"), 76);
}

// Other track names (OLAAF_NAMES, with "|" between them) and sorting into folders.
static void applySorting(State &st) {
  std::vector<Track> &tracks = st.imp->session().tracks;
  if (const char *rules = env("OLAAF_RULESTEXT")) setSortRules(sortRulesFromText(rules));
  if (const char *names = env("OLAAF_NAMES")) {
    const std::vector<std::string> list = splitList(names, '|');
    for (size_t i = 0; i < tracks.size() && i < list.size(); i++) tracks[i].name = list[i];
  }
  if (env("OLAAF_SORTED")) {
    st.opt->subFolders = envInt("OLAAF_SORTED") == 2;
    st.imp->assignDefaultFolders(st.opt->subFolders);
  }
  if (env("OLAAF_CLOSEFX")) st.closedFolders.insert("FX");
}

// Changed tracks: split, combined, renamed or deleted, and their automation.
static void applyTracks(State &st) {
  Importer &imp = *st.imp;
  std::vector<Track> &tracks = imp.session().tracks;
  if (env("OLAAF_SPLIT")) // the first combined track split again
    for (size_t i = 0; i < tracks.size(); i++)
      if (!tracks[i].mergedFrom.empty()) {
        imp.splitStereo((int)i, nullptr);
        break;
      }
  if (env("OLAAF_VOLONLY")) st.laneShow[laneKey(&st, tracks[0].uid)] = 1;
  if (env("OLAAF_PAIR")) { // two mono tracks not named .L / .R, selected (OLAAF_PAIR=2: combined with C)
    imp.setMergeStereo(false);
    if (tracks.size() > 4) {
      tracks[3].name = tracks[3].aafName = "Boom 1";
      tracks[4].name = tracks[4].aafName = "Boom 2";
    }
    buildRows(&st);
    st.selTracks = {3, 4};
    if (envInt("OLAAF_PAIR") == 2) combineSelected(&st);
  }
  if (env("OLAAF_PANSEL")) {
    st.laneShow[laneKey(&st, tracks[0].uid)] = 2;
    st.selTracks = {0};
  }
  if (env("OLAAF_RENAME")) {
    tracks[0].name = "Dialog";
    if (tracks.size() > 2) tracks[2].name = "Atmo Wind";
  }
  if (env("OLAAF_RMEMPTY")) {
    std::vector<std::string> names;
    const int n = imp.removeEmptyTracks(&names);
    st.tip = strprintf("%d empty track%s deleted: %s. Cmd/Ctrl+Z brings %s back.", n, n == 1 ? "" : "s",
                       names.empty() ? "" : names[0].c_str(), n == 1 ? "it" : "them");
  }
}

// Loads the same AAF once more as another reel with its own name and timecode.
static void addReel(State &st, const std::string &from, const std::string &as) {
  std::unique_ptr<Importer> imp(new Importer);
  std::unique_ptr<ImportOptions> opt(new ImportOptions(*st.opt));
  std::string err;
  imp->load(from, *opt, &err);
  imp->locateMedia(*opt);
  imp->setMergeStereo(true);
  imp->session().aafPath = as;
  g_reels.more.push_back(std::move(imp));
  opt->tcOffset = env("OLAAF_REELOVER") ? 0 : 3600.0 * (double)g_reels.more.size();
  g_reels.moreOptions.push_back(std::move(opt));
}

// Several AAFs as tabs: OLAAF_REELS holds their names with commas between them.
static void applyReels(State &st, DialogHost &host) {
  const char *list = env("OLAAF_REELS");
  if (!list) return;
  const std::string path = st.imp->session().aafPath, dir = dirName(path);
  const std::vector<std::string> names = splitList(list, ',');
  st.imp->session().aafPath = joinPath(dir, names[0] + ".aaf");
  for (size_t i = 1; i < names.size(); i++) addReel(st, path, joinPath(dir, names[i] + ".aaf"));

  g_reels.hideFirst = env("OLAAF_HIDE0") != nullptr;
  host.reelCount = [] { return 1 + (int)g_reels.more.size(); };
  host.reelHidden = [](int i) { return i == 0 && g_reels.hideFirst; };
  host.reelAt = [](int i, Importer **imp, ImportOptions **opt) { return g_reels.at(i, imp, opt); };
  st.reelViews.resize(names.size());
  if (env("OLAAF_REELASK")) askAboutReels(&st);
  if (env("OLAAF_OWN")) st.opt->reelsShareTracks = false;
  st.reel = envInt("OLAAF_SHOWREEL"); // this tab marked as the shown one
}

// The selected events dragged by OLAAF_DRAG tracks.
static void applyEventDrag(State &st) {
  if (!env("OLAAF_DRAG")) return;
  buildRows(&st);
  int track = -1;
  if (st.sel.empty() || !st.imp->findClip(*st.sel.begin(), &track)) return;
  st.drag = Drag::Events;
  st.dragMoved = true;
  st.dragFromPos = posOfTrack(&st, track);
  st.dragRows = envInt("OLAAF_DRAG");
  std::string why;
  st.dragEff = freeDelta(&st, st.dragRows, &why);
  st.dragBlocked = st.dragEff == 0;
  st.tip = !why.empty() ? why : "Release to move the selected events to this track.";
}

// The stereo meter over the first event with a file for each side, OLAAF_GPOS seconds in (20 without it).
static void applyStereoMeter(State &st) {
  if (!env("OLAAF_GONIO")) return;
  for (Track &t : st.imp->session().tracks)
    for (Clip &c : t.clips) {
      if (c.sources.size() != 2) continue;
      if (env("OLAAF_SWAP")) c.swapLR = true;
      gonioStart(&st, c);
      st.gonioOpen = true;
      st.playClip = c.id;
      st.sel = {c.id};
      const double from = env("OLAAF_GPOS") ? atof(env("OLAAF_GPOS")) : 20;
      for (int k = 0; k < 8; k++) {
        st.playPos = from + k * 0.03;
        gonioUpdate(&st);
      }
      return;
    }
}

// What the mouse and the timeline show: solo, hover, a long hint, the zoom.
static void applyMouseAndZoom(State &st) {
  std::vector<Track> &tracks = st.imp->session().tracks;
  if (env("OLAAF_LONGNAME") && tracks.size() > 1) {
    tracks[0].name = "Dialog_Boom_Szene_12_Take_3_Close_Mic_Rechts";
    tracks[1].name = "Lavalier_Anna_Szene_12_alle_Takes_mit_Wind";
  }
  if (const char *solo = env("OLAAF_SOLO"))
    for (const Track &t : tracks)
      if (t.name == solo) st.solo.insert(t.uid);
  if (env("OLAAF_HOVER")) st.hoverRow = envInt("OLAAF_HOVER");
  if (env("OLAAF_TIP")) {
    st.tip =
        "Where the AAF lands in REAPER. In the AAF it starts at 00:00:00:00. Click and type HH:MM:SS:FF or just the digits; Return applies, Esc cancels.";
    st.mouseLX = 640;
    st.mouseLY = 40;
  }
  if (const char *view = env("OLAAF_VIEW")) sscanf(view, "%lf,%lf", &st.viewStart, &st.viewLen);
  if (env("OLAAF_ZOOMSEL")) zoomToSelection(&st);
}

// The host: what REAPER would answer, with another frame rate or sample rate when a test asks for it.
static void applyHost(DialogHost &host) {
  host.addReels = [](HWND, std::string *) { return 0; };
  host.playTimeline = [](const std::vector<MixEvent> &, double, double) { return false; };
  host.playPreview = [](const std::vector<PreviewPart> &) { return false; };
  if (env("OLAAF_FPS"))
    host.projectFps = [](bool *drop) {
      *drop = false;
      return 24.0;
    };
  if (env("OLAAF_SR")) host.projectSrate = [] { return 44100.0; };
}

// The small popovers of a track. `palTrack` >= 0 opens the colors of that track, -9 drags two track names onto the first
// folder, and any other value up to -2 opens the folders of track (-2 - palTrack).
static void applyPopover(State &st, DialogHost &host, int palTrack) {
  if (env("OLAAF_DEST")) { // the "put on" popover with a made-up project
    host.projectTracks = [] {
      return std::vector<std::pair<std::string, std::string>>{
          {"{1}", "DX Boom"}, {"{2}", "DX Lav"}, {"{3}", "MIX"}, {"{4}", "Music"}, {"{5}", "Atmo"}};
    };
    st.projTracks = host.projectTracks();
    Track &t = st.imp->session().tracks[2];
    t.target = "{3}";
    t.targetName = "MIX";
    st.destTrack = 3;
    st.dpX = 60;
    st.dpY = 300;
    st.dpY0 = 270;
  }
  if (palTrack >= 0) {
    st.palTrack = palTrack;
    st.palX = 32;
    st.palY = 300;
    st.palY0 = 270;
  } else if (palTrack == -9) {
    st.selTracks = {2, 3};
    st.drag = Drag::Tracks;
    st.dragMoved = true;
    buildRows(&st);
    st.dropRow = 1;
    st.dragMouseY = 175;
  } else if (palTrack <= -2) {
    st.folderTrack = -2 - palTrack;
    st.fpX = 60;
    st.fpY = 240;
    st.fpY0 = 210;
  }
}

// Prints how long one repaint takes, on average over `count` of them.
static void benchPaint(State &st, HDC dc, int count) {
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < count; i++) paintImportWindow(&st, dc);
  const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
  fprintf(stderr, "paint: %.2f ms each\n", took.count() / count);
}

// Prints which area answers a click at "x,y" (layout pixels).
static void printHit(State &st, const char *at) {
  int x = 0, y = 0;
  sscanf(at, "%d,%d", &x, &y);
  const Hit *h = hitAt(&st, (int)(st.ox + x * st.scale), (int)(st.oy + y * st.scale));
  fprintf(stderr, "hit at %d,%d: id %d idx %d\n", x, y, h ? h->id : -1, h ? h->idx : -1);
}

// Test builds only (tests/render_dialog.cpp): renders a window into any HDC, for checking the layout without REAPER.
// `palTrack` opens one of the small popovers (see applyPopover); environment variables pick the other states.
void dialogPaintTest(Importer &imp, ImportOptions &opt, HDC dc, int palTrack, const char *tip) {
  if (env("OLAAF_START")) return paintStartTest(imp, dc, tip);

  g_reels.first = &imp;
  g_reels.firstOptions = &opt;
  static DialogHost host;
  State st;
  st.imp = &imp;
  st.opt = &opt;
  st.host = &host;
  st.hwnd = (HWND)1;
  st.merge = opt.mergeStereo;
  st.tip = tip ? tip : "";
  st.peaks.runNow(imp.session());
  relayout(&st); // zoomed to the (test) window

  applyFirstView(st);
  applyNotes(st);
  applyPanels(st);
  applyOptions(st);
  applySorting(st);
  applyTracks(st);
  applyHost(host);
  applyReels(st, host);
  applyEventDrag(st);
  applyStereoMeter(st);
  st.playhead = imp.session().firstClip() + 9.5;
  applyMouseAndZoom(st);
  applyPopover(st, host, palTrack);

  if (env("OLAAF_BENCH")) benchPaint(st, dc, std::max(1, envInt("OLAAF_BENCH")));
  paintImportWindow(&st, dc);
  if (const char *at = env("OLAAF_HITAT")) printHit(st, at);
}

} // namespace olaaf

#endif
