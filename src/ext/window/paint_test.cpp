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
#include "../../core/reels.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "edits.h"
#include "hit_test.h"
#include "import_window.h"
#include "moves.h"
#include "rows.h"
#include "session_info.h"
#include "start_view.h"
#include "state.h"
#include "stereo_meter.h"
#include "view.h"
#include "widgets.h"

namespace olaaf {

// Test builds only (tests/render_dialog.cpp): renders the dialog into any HDC, for checking the layout without
// REAPER. palTrack >= 0 opens the color popover of that track, and palTrack <= -2 the folder popover of track (-2 -
// palTrack). Environment variables pick other states to render, such as the start window.
void dialogPaintTest(Importer &imp, ImportOptions &opt, HDC dc, int palTrack, const char *tip) {
  static DialogHost host;
  static Importer *firstImp;
  static ImportOptions *firstOpt;
  firstImp = &imp;
  firstOpt = &opt;
  if (getenv("OLAAF_START")) { // the start window
    static StartData sd;
    sd.recent.clear();
    if (atoi(getenv("OLAAF_START")) == 2)
      sd.recent = {imp.session().aafPath, "/data/projectx/aaf/show_reel2.aaf", "/data/projectx/aaf/show_edit_v1.aaf"};
    State ss;
    ss.start = &sd;
    ss.hwnd = (HWND)1;
    ss.tip = tip ? tip : "";
    if (getenv("OLAAF_STARTHOVER")) ss.startHover = 0;
    if (getenv("OLAAF_THEMEMENU")) ss.themeMenu = true;
    if (getenv("OLAAF_UPD")) ss.updTag = "v0.8.1";
    if (getenv("OLAAF_LOGOPEN")) ss.logOpen = true;
    if (getenv("OLAAF_LOGBLINK")) ss.logBlinkOn = false;
    if (getenv("OLAAF_LOGNOTE")) ss.logNote = getenv("OLAAF_LOGNOTE");
    relayout(&ss, kStartW, kStartH);
    paintStart(&ss, dc);
    freeFonts(&ss);
    return;
  }
  State st;
  st.imp = &imp;
  st.opt = &opt;
  st.host = &host;
  st.hwnd = (HWND)1;
  st.merge = opt.mergeStereo;
  st.tip = tip ? tip : "";
  st.peaks.runNow(imp.session());
  relayout(&st); // zoomed to the (test) window
  double a, b;
  sessionRange(imp.session(), &a, &b);
  st.viewStart = a - (b - a) * 0.02;
  st.viewLen = (b - a) * 1.04;
  st.tcAbs = 0;
  auto &tr = imp.session().tracks;
  if (!tr.empty() && tr[0].clips.size() > 2) {
    st.sel.insert(tr[0].clips[2].id);
    imp.setExcluded({tr[0].clips[1].id}, true);
    if (tr[0].clips.size() > 3) tr[0].clips[3].mute = true;
    st.edited = true;
  }
  if (getenv("OLAAF_SHOWAUTO")) opt.showAutomation = true;
  if (getenv("OLAAF_OPTS")) st.optsOpen = true;
  if (getenv("OLAAF_HELP")) st.helpOpen = true;
  if (getenv("OLAAF_LOGOPEN")) st.logOpen = true;
  if (getenv("OLAAF_LOGBLINK")) st.logBlinkOn = false;
  if (getenv("OLAAF_LOGNOTE")) st.logNote = getenv("OLAAF_LOGNOTE");
  if (getenv("OLAAF_MISSING")) {
    st.missingOpen = true;
    st.missScroll = atoi(getenv("OLAAF_MISSING"));
  }
  if (getenv("OLAAF_RULESTEXT")) setSortRules(sortRulesFromText(getenv("OLAAF_RULESTEXT")));
  if (const char *gn = getenv("OLAAF_NAMES")) { // test: other track names, "|" between them
    std::string all = gn;
    size_t i = 0, a = 0;
    while (i < st.imp->session().tracks.size() && a <= all.size()) {
      size_t e = all.find('|', a);
      if (e == std::string::npos) e = all.size();
      st.imp->session().tracks[i++].name = all.substr(a, e - a);
      a = e + 1;
    }
  }
  if (const char *so = getenv("OLAAF_SORTED")) {
    opt.subFolders = atoi(so) == 2;
    st.imp->assignDefaultFolders(opt.subFolders);
  }
  if (getenv("OLAAF_EMBEDASK")) st.embedAsk = true;
  if (getenv("OLAAF_RULES")) st.rulesOpen = true;
  if (getenv("OLAAF_CLOSEFX")) {
    st.closedFolders.insert("FX");
    buildRows(&st);
  }
  if (getenv("OLAAF_TCOFF")) st.tcAbs = atof(getenv("OLAAF_TCOFF"));
  if (getenv("OLAAF_SPLIT")) { // the first combined track split again
    for (size_t i = 0; i < imp.session().tracks.size(); i++)
      if (!imp.session().tracks[i].mergedFrom.empty()) {
        imp.splitStereo((int)i, nullptr);
        break;
      }
    buildRows(&st);
  }
  if (getenv("OLAAF_VOLONLY")) st.laneShow[laneKey(&st, st.imp->session().tracks[0].uid)] = 1;
  if (getenv("OLAAF_PAIR")) { // two mono tracks not named .L / .R, selected (OLAAF_PAIR=2: combined with C)
    st.imp->setMergeStereo(false);
    Session &ps = st.imp->session();
    if (ps.tracks.size() > 4) {
      ps.tracks[3].name = ps.tracks[3].aafName = "Boom 1";
      ps.tracks[4].name = ps.tracks[4].aafName = "Boom 2";
    }
    buildRows(&st);
    st.selTracks = {3, 4};
    if (atoi(getenv("OLAAF_PAIR")) == 2) combineSelected(&st);
  }
  if (getenv("OLAAF_PANSEL")) {
    st.laneShow[laneKey(&st, st.imp->session().tracks[0].uid)] = 2;
    st.selTracks = {0};
  }
  if (getenv("OLAAF_RENAME")) { // the first two tracks renamed
    imp.session().tracks[0].name = "Dialog";
    if (imp.session().tracks.size() > 2) imp.session().tracks[2].name = "Atmo Wind";
  }
  if (getenv("OLAAF_RMEMPTY")) {
    std::string done;
    std::vector<std::string> names;
    int n = imp.removeEmptyTracks(&names);
    done = strprintf("%d empty track%s deleted: %s. Cmd/Ctrl+Z brings %s back.", n, n == 1 ? "" : "s",
                     names.empty() ? "" : names[0].c_str(), n == 1 ? "it" : "them");
    st.tip = done;
  }
  if (getenv("OLAAF_PEAKBUSY")) st.peaks.fakeProgress(atoi(getenv("OLAAF_PEAKBUSY")), 76);
  if (getenv("OLAAF_CHOICES")) st.choicesBack = true;
  if (getenv("OLAAF_TPL")) st.opt->trackTemplate = getenv("OLAAF_TPL");
  if (getenv("OLAAF_THEMEMENU")) st.themeMenu = true;
  host.addReels = [](HWND, std::string *) { return 0; };
  static std::vector<std::unique_ptr<Importer>> moreImp;
  static std::vector<std::unique_ptr<ImportOptions>> moreOpt;
  if (const char *rl = getenv("OLAAF_REELS")) { // "Name 1,Name 2,...": the same AAF as several reels
    std::vector<std::string> names;
    for (const char *p = rl; *p;) {
      const char *e = strchr(p, ',');
      names.push_back(e ? std::string(p, e) : std::string(p));
      if (!e) break;
      p = e + 1;
    }
    std::string dir = dirName(imp.session().aafPath), src = imp.session().aafPath;
    for (size_t i = 0; i < names.size(); i++) {
      if (i == 0) {
        imp.session().aafPath = joinPath(dir, names[0] + ".aaf");
        continue;
      }
      std::unique_ptr<Importer> ri(new Importer);
      std::unique_ptr<ImportOptions> ro(new ImportOptions(opt));
      std::string e;
      ri->load(src, *ro, &e);
      ri->locateMedia(*ro);
      ri->setMergeStereo(true);
      ri->session().aafPath = joinPath(dir, names[i] + ".aaf");
      ro->tcOffset = getenv("OLAAF_REELOVER") ? 0 : 3600.0 * (double)i;
      moreImp.push_back(std::move(ri));
      moreOpt.push_back(std::move(ro));
    }
    host.reelCount = []() { return 1 + (int)moreImp.size(); };
    static bool hide0 = getenv("OLAAF_HIDE0") != nullptr;
    host.reelHidden = [](int i) { return i == 0 && hide0; };
    if (hide0) st.reel = 0;
    host.reelAt = [](int i, Importer **ri, ImportOptions **ro) {
      if (i == 0) {
        *ri = firstImp;
        *ro = firstOpt;
        return true;
      }
      if (i < 1 || i - 1 >= (int)moreImp.size()) return false;
      *ri = moreImp[(size_t)i - 1].get();
      *ro = moreOpt[(size_t)i - 1].get();
      return true;
    };
    st.reelViews.resize(1 + moreImp.size());
    if (getenv("OLAAF_REELASK")) { // the question after adding AAFs
      std::vector<Session> ss;
      std::vector<std::string> names2;
      for (int i = 0; i < 1 + (int)moreImp.size(); i++) {
        Importer *ri;
        ImportOptions *ro;
        host.reelAt(i, &ri, &ro);
        ss.push_back(ri->session());
        names2.push_back(reelLabel(ri->session(), i));
      }
      std::vector<std::string> nl = reelNumberLabels(names2);
      if (nl.empty()) nl = reelShortLabels(names2);
      for (size_t k = 0; k < nl.size(); k++)
        st.reelAskNames += (k == 0 ? "" : k + 1 == nl.size() ? " and " : ", ") + nl[k];
      st.reelAskRelated = reelsBelongTogether(ss, &st.reelAskWhy);
      st.reelAsk = true;
    }
    if (getenv("OLAAF_OWN")) opt.reelsShareTracks = false;
    if (const char *sr = getenv("OLAAF_SHOWREEL")) st.reel = atoi(sr); // header test: this tab marked as the shown one
  }
  if (getenv("OLAAF_LONGNAME") && imp.session().tracks.size() > 1) {
    imp.session().tracks[0].name = "Dialog_Boom_Szene_12_Take_3_Close_Mic_Rechts";
    imp.session().tracks[1].name = "Lavalier_Anna_Szene_12_alle_Takes_mit_Wind";
  }
  if (getenv("OLAAF_SOLO"))
    for (auto &tr : imp.session().tracks)
      if (tr.name == getenv("OLAAF_SOLO")) st.solo.insert(tr.uid);
  if (getenv("OLAAF_VIEW")) sscanf(getenv("OLAAF_VIEW"), "%lf,%lf", &st.viewStart, &st.viewLen);
  if (const char *dr = getenv("OLAAF_DRAG")) { // the selection dragged by n tracks
    buildRows(&st);
    int t = -1;
    if (!st.sel.empty() && imp.findClip(*st.sel.begin(), &t)) {
      st.drag = Drag::Events;
      st.dragMoved = true;
      st.dragFromPos = posOfTrack(&st, t);
      st.dragRows = atoi(dr);
      std::string why;
      st.dragEff = freeDelta(&st, st.dragRows, &why);
      st.dragBlocked = st.dragEff == 0;
      st.tip = !why.empty() ? why : "Release to move the selected events to this track.";
    }
  }
  if (getenv("OLAAF_GONIO")) // the MUSIC pair, 20 s in
    for (auto &tr : imp.session().tracks)
      for (auto &c : tr.clips)
        if (!st.gonioOpen && c.sources.size() == 2) {
          if (getenv("OLAAF_SWAP")) c.swapLR = true;
          gonioStart(&st, c);
          st.gonioOpen = true;
          st.playClip = c.id;
          st.sel.clear();
          st.sel.insert(c.id);
          double p0 = getenv("OLAAF_GPOS") ? atof(getenv("OLAAF_GPOS")) : 20;
          for (int k = 0; k < 8; k++) {
            st.playPos = p0 + k * 0.03;
            gonioUpdate(&st);
          }
        }
  if (getenv("OLAAF_UPD")) st.updTag = "v0.8.1";
  if (getenv("OLAAF_TIP")) {
    st.tip =
        "Where the AAF lands in REAPER. In the AAF it starts at 00:00:00:00. Click and type HH:MM:SS:FF or just the digits; Return applies, Esc cancels.";
    st.mouseLX = 640;
    st.mouseLY = 40;
  }
  host.playTimeline = [](const std::vector<MixEvent> &, double, double) { return false; };
  host.playPreview = [](const std::vector<PreviewPart> &) { return false; };
  st.playhead = imp.session().firstClip() + 9.5;
  if (getenv("OLAAF_ZOOMSEL")) {
    relayout(&st);
    zoomToSelection(&st);
  }
  if (getenv("OLAAF_FPS"))
    host.projectFps = [](bool *d) {
      *d = false;
      return 24.0;
    };
  if (getenv("OLAAF_SR")) host.projectSrate = []() { return 44100.0; };
  if (getenv("OLAAF_HOVER")) st.hoverRow = atoi(getenv("OLAAF_HOVER"));
  if (getenv("OLAAF_DEST")) { // the "put on" popover with a made-up project
    host.projectTracks = []() {
      return std::vector<std::pair<std::string, std::string>>{
          {"{1}", "DX Boom"}, {"{2}", "DX Lav"}, {"{3}", "MIX"}, {"{4}", "Music"}, {"{5}", "Atmo"}};
    };
    st.projTracks = host.projectTracks();
    imp.session().tracks[2].target = "{3}";
    imp.session().tracks[2].targetName = "MIX";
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
  } else if (palTrack == -9) { // dragging two track names onto the first folder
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
  if (const char *bn = getenv("OLAAF_BENCH")) { // how long one repaint takes
    auto t0 = std::chrono::steady_clock::now();
    int n = std::max(1, atoi(bn));
    for (int i = 0; i < n; i++) paintImportWindow(&st, dc);
    fprintf(stderr, "paint: %.2f ms each\n",
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / n);
  }
  paintImportWindow(&st, dc);
  if (const char *hp = getenv("OLAAF_HITAT")) { // which hit answers a click at x,y (logical px)
    int x = 0, y = 0;
    sscanf(hp, "%d,%d", &x, &y);
    const Hit *h = hitAt(&st, (int)(st.ox + x * st.scale), (int)(st.oy + y * st.scale));
    fprintf(stderr, "hit at %d,%d: id %d idx %d\n", x, y, h ? (int)h->id : -1, h ? h->idx : -1);
  }
}

} // namespace olaaf

#endif
