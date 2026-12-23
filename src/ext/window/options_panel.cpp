// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The Options panel.

#include "options_panel.h"

#include <algorithm>
#include <string>
#include <utility>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "../update.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "session_info.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// The width of the Options panel.
const double kOpW = 380;

// Draws one checkbox row of the Options panel and moves `y` down. A disabled row shows an empty box and does nothing
// on a click.
static void optRow(State *st, const Gfx &g, double px, double &y, const std::string &label, bool on, bool enabled,
                   int id, std::string tip) {
  if (!enabled) g.rbox(px + 16, y + 6, px + 32, y + 22, 4, kLine, kPanel);
  else if (on) {
    g.rfill(px + 16, y + 6, px + 32, y + 22, 4, kBlue);
    g.check(px + 16, y + 6, kWhite);
  } else g.rbox(px + 16, y + 6, px + 32, y + 22, 4, theme().empty, kPanel);
  g.text(st->fBody, enabled ? kInk : kMute, label, px + 42, y, px + kOpW - 16, y + 28, DT_LEFT);
  addHit(st, px + 10, y + 1, px + kOpW - 10, y + 27, enabled ? id : H_OPTS_BG, 0, std::move(tip));
  y += 28;
}

// Draws a group heading in the Options panel and moves `y` down.
static void optHead(State *st, const Gfx &g, double px, double &y, const char *t) {
  y += 8;
  g.text(st->fSmall, kMute, t, px + 16, y, px + kOpW - 16, y + 20, DT_LEFT);
  y += 20;
}

// Draws the Options panel under its button: what is imported, the video, and where the audio files go.
void paintOptions(State *st, const Gfx &g) {
  Session &s = st->imp->session();
  ImportOptions &opt = *st->opt;
  double px = std::min(st->optsBtn.r - 60, kR - kOpW), py = kTopH - 6;
  double ph = 426;

  // Shadow, then the panel.
  g.rfill(px - 1, py + 1, px + kOpW + 3, py + ph + 5, 12, mixColor(kFace, RGB(0, 0, 0), darkTheme() ? 0.35 : 0.10));
  g.rbox(px, py, px + kOpW, py + ph, 12, kLine, kPop);
  addHit(st, px, py, px + kOpW, py + ph, H_OPTS_BG, 0);
  double y = py + 4;
  optHead(st, g, px, y, "Import");
  optRow(st, g, px, y, "Fades and crossfades", opt.fades, true, H_FADES,
         "Fade ins, fade outs and crossfades from the AAF.");
  optRow(st, g, px, y, "Combine .L / .R tracks into stereo", st->merge, true, H_MERGE,
         "Combines two mono tracks named .L and .R whose clips line up into one stereo track.");
  std::string mLabel = s.markers.empty() ? "Markers (none in this AAF)" : strprintf("Markers (%zu)", s.markers.size());
  optRow(st, g, px, y, mLabel, opt.markers && !s.markers.empty(), !s.markers.empty(), H_MARKERS,
         "Markers from the edit become REAPER markers.");
  {
    double save = y;
    optRow(st, g, px, y, "Folder tracks", opt.folders, true, H_FOLDERS,
           "Folder tracks. Click a track name to choose its folder; the pencil renames a folder.");
    std::string rl = opt.trackTemplate.empty() ? "Sorting\xe2\x80\xa6" : "Sorting + template\xe2\x80\xa6";
    double bw = g.width(st->fBody, rl) + 24;
    button(st, g, px + kOpW - 16 - bw, save + 1, px + kOpW - 16, save + 27, rl, H_RULES, 0,
           "Which words send a track to DX, FX, MX or BG, and a REAPER track template with your stems and routing.");
  }
  optRow(st, g, px, y, "Show positions in samples too", st->showSamples, true, H_SAMPLES,
         "The selected event's position and length also in samples (at the AAF's sample rate), for checking sync.");

  // Clip gain: three ways.
  {
    double sy = y + 4, sl = px + 96, sr = px + kOpW - 16;
    g.text(st->fBody, kInk, "Clip gain", px + 16, y, sl, y + 32, DT_LEFT);
    const char *lab[3] = {"On the items", "On the track", "Off"};
    int cur = !opt.clipGain ? 2 : (opt.clipGainToTrack ? 1 : 0);
    int ids[3] = {H_GAIN_ITEMS, H_GAIN_TRACK, H_GAIN_OFF};
    const char *tips[3] = {"Clip gain on the items, clip automation as take envelopes.",
                           "Clip gain folded into the track's volume envelope.", "No clip gain."};
    g.rbox(sl, sy, sr, sy + 26, 8, kLine, kPanel);
    double sw = (sr - sl) / 3;
    for (int i = 0; i < 3; i++) {
      double a = sl + i * sw, b2 = a + sw;
      if (i == cur) g.rfill(a + 1, sy + 1, b2 - 1, sy + 25, 7, kBlue);
      else if (i > 0 && i - 1 != cur) g.fill(a, sy + 5, a + 1, sy + 21, kLine);
      g.text(st->fSmall, i == cur ? kWhite : kInk, lab[i], a, sy, b2, sy + 26, DT_CENTER);
      addHit(st, a, sy, b2, sy + 26, ids[i], 0, tips[i]);
    }
    y += 34;
  }

  // Video
  optHead(st, g, px, y, "Video");
  bool videoOk = !s.video.empty();
  bool videoFound = videoOk && fileExists(s.video[0].foundPath);
  if (videoFound) {
    bool manual = s.video[0].manual;
    std::string vl = "Video: " + baseName(s.video[0].foundPath);
    double save = y;
    optRow(st, g, px, y, vl, opt.video, true, H_VIDEO,
           manual ? "The picture you chose, on a VIDEO track at the top, at its own timecode (or where the AAF starts)."
                  : "The picture the AAF points to, on a VIDEO track at the top.");
    button(st, g, px + kOpW - 96, save + 1, px + kOpW - 16, save + 27, "Change\xe2\x80\xa6", H_VIDEO_CHOOSE, 0,
           "Choose another video file.");
  } else {
    std::string vTip =
        videoOk
            ? "The AAF points to \"" + s.video[0].name +
                  "\", which isn't found. Choose the file: it goes on a VIDEO track at the top, where the AAF puts it."
            : "Choose the picture: it goes on a VIDEO track at the top, at its own timecode (or where the AAF starts).";
    g.text(st->fBody, kMute, videoOk ? "The AAF's video isn't found." : "This AAF has no video.", px + 16, y, px + 220,
           y + 28, DT_LEFT);
    button(st, g, px + kOpW - 150, y + 1, px + kOpW - 16, y + 27, "Search for video\xe2\x80\xa6", H_VIDEO_CHOOSE, 0,
           std::move(vTip));
    y += 28;
  }

  // Audio
  optHead(st, g, px, y, "Audio files");
  optRow(
      st, g, px, y, "Copy audio into a subfolder", opt.copyToSubdir, true, opt.copyToSubdir ? H_COPY_NO : H_COPY_YES,
      "On: WAV files are copied into the audio subfolder. Off: they stay where they are. MXF, AIFF and embedded audio "
      "always become Broadcast WAV in the subfolder.");
  {
    double bl = px + 16, br = px + kOpW - 104, bt = y + 4, bb = y + 44;
    std::string sub = opt.subdir.empty() ? defaultSubdir(s) : opt.subdir;
    std::string dest = opt.destDir;
    if (!dest.empty() && dest.back() != '/' && dest.back() != '\\') dest += "/";
    g.rbox(bl, bt, br, bb, 8, kLine, kPanel);
    g.text(st->fSmall, kMute, opt.copyToSubdir ? "Audio goes to" : "Converted audio goes to", bl + 8, bt + 3, br - 8,
           bt + 19, DT_LEFT);
    size_t maxc = (size_t)std::max(24.0, (br - bl - 16) / 6.2);
    std::string subShown = sub.size() > maxc / 2 ? utf8Head(sub, maxc / 2 - 1) + "\xe2\x80\xa6" : sub;
    std::string shown = shortPath(dest, std::max<size_t>(12, maxc - subShown.size())) + subShown;
    if (st->editKind != EditKind::AudioSubfolder)
      g.text(st->fSmall, kInk, shown, bl + 8, bt + 19, br - 8, bb - 3, DT_LEFT);
    st->subRc = devRect(st, bl + 6, bt + 19, br - 6, bb - 3);
    addHit(st, bl, bt, br, bb, H_SUBDIR, 0, "Click to rename the audio subfolder.");
    button(st, g, br + 8, bt + 5, px + kOpW - 16, bb - 5, "Choose\xe2\x80\xa6", H_DEST_CHOOSE, 0,
           "Choose the folder the audio subfolder goes into.");
    y += 52;
  }
  int ok = 0, total = 0;
  mediaCount(st, &ok, &total);
  g.text(st->fSmall, ok == total ? theme().green : kRed,
         ok == total ? strprintf("All %d media files found", total)
                     : strprintf("%d of %d media files missing", total - ok, total),
         px + 16, y, px + 220, y + 24, DT_LEFT);
  const char *ll = "Search for files\xe2\x80\xa6";
  double lw = g.width(st->fSmall, ll);
  g.text(st->fSmall, kBlue, ll, px + kOpW - 22 - lw, y, px + kOpW - 16, y + 24, DT_RIGHT);
  addHit(
      st, px + kOpW - 20 - lw, y, px + kOpW - 12, y + 24, H_LOCATE, 0,
      "Choose a folder that holds media. All its subfolders are searched, and OLAAF remembers it for the next import.");
  y += 28;
  g.fill(px + 16, y, px + kOpW - 16, y + 1, kLine);
  g.text(st->fTag, kMute, "V " OLAAF_VERSION_STRING " developed with AI assistance \xc2\xb7 dmajorsound.com", px + 16,
         y + 4, px + kOpW - 16, y + 24, DT_LEFT);
}

} // namespace olaaf
