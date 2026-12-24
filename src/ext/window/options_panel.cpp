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

namespace {

const double kOpW = 380, kOpH = 426; // the size of the Options panel

// Draws the Options panel from top to bottom: each part moves `y` below itself.
class OptionsPainter {
public:
  OptionsPainter(State *st, const Gfx &g)
      : st_(st), g_(g), s_(st->imp->session()), opt_(*st->opt), px_(std::min(st->optsBtn.r - 60, kR - kOpW)),
        textL_(px_ + 16), right_(px_ + kOpW - 16) {}

  void paint();

private:
  // The parts of the panel.
  void importRows();
  void clipGainRow();
  void videoRow();
  void audioFiles();
  void subfolderBox();
  void mediaFound();
  void versionLine();

  // Draws one checkbox row. A disabled row shows an empty box and does nothing on a click.
  void row(const std::string &label, bool on, bool enabled, int id, std::string tip);

  // Draws a group heading.
  void heading(const char *text);

  State *st_;
  const Gfx &g_;
  const Session &s_;
  const ImportOptions &opt_;
  const double px_, textL_, right_; // the panel's left edge, and where its content starts and ends
  double y_ = 0;
};

// The text is muted while the row is disabled.
void OptionsPainter::row(const std::string &label, bool on, bool enabled, int id, std::string tip) {
  const double boxR = textL_ + 16, boxT = y_ + 6, boxB = y_ + 22;
  if (!enabled) {
    g_.rbox(textL_, boxT, boxR, boxB, 4, kLine, kPanel);
  } else if (on) {
    g_.rfill(textL_, boxT, boxR, boxB, 4, kBlue);
    g_.check(textL_, boxT, kWhite);
  } else {
    g_.rbox(textL_, boxT, boxR, boxB, 4, theme().empty, kPanel);
  }
  g_.text(st_->fBody, enabled ? kInk : kMute, label, px_ + 42, y_, right_, y_ + 28, DT_LEFT);
  addHit(st_, px_ + 10, y_ + 1, px_ + kOpW - 10, y_ + 27, enabled ? id : H_OPTS_BG, 0, std::move(tip));
  y_ += 28;
}

void OptionsPainter::heading(const char *text) {
  y_ += 8;
  g_.text(st_->fSmall, kMute, text, textL_, y_, right_, y_ + 20, DT_LEFT);
  y_ += 20;
}

// Shadow and panel first, then the parts from top to bottom.
void OptionsPainter::paint() {
  const double top = kTopH - 6;
  g_.rfill(px_ - 1, top + 1, px_ + kOpW + 3, top + kOpH + 5, 12, shadowColor());
  g_.rbox(px_, top, px_ + kOpW, top + kOpH, 12, kLine, kPop);
  addHit(st_, px_, top, px_ + kOpW, top + kOpH, H_OPTS_BG, 0);

  y_ = top + 4;
  heading("Import");
  importRows();
  clipGainRow();
  heading("Video");
  videoRow();
  heading("Audio files");
  audioFiles();
  subfolderBox();
  mediaFound();
  versionLine();
}

// What comes along from the AAF.
void OptionsPainter::importRows() {
  row("Fades and crossfades", opt_.fades, true, H_FADES, "Fade ins, fade outs and crossfades from the AAF.");
  row("Combine .L / .R tracks into stereo", st_->merge, true, H_MERGE,
      "Combines two mono tracks named .L and .R whose clips line up into one stereo track.");

  const bool markers = !s_.markers.empty();
  row(markers ? strprintf("Markers (%zu)", s_.markers.size()) : "Markers (none in this AAF)", opt_.markers && markers,
      markers, H_MARKERS, "Markers from the edit become REAPER markers.");

  const double folderT = y_;
  row("Folder tracks", opt_.folders, true, H_FOLDERS,
      "Folder tracks. Click a track name to choose its folder; the pencil renames a folder.");
  const std::string sorting = opt_.trackTemplate.empty() ? "Sorting\xe2\x80\xa6" : "Sorting + template\xe2\x80\xa6";
  button(st_, g_, right_ - g_.width(st_->fBody, sorting) - 24, folderT + 1, right_, folderT + 27, sorting, H_RULES, 0,
         "Which words send a track to DX, FX, MX or BG, and a REAPER track template with your stems and routing.");

  row("Show positions in samples too", st_->showSamples, true, H_SAMPLES,
      "The selected event's position and length also in samples (at the AAF's sample rate), for checking sync.");
}

// Clip gain: a switch with three positions.
void OptionsPainter::clipGainRow() {
  struct Choice {
    const char *label;
    int id;
    const char *tip;
  };
  static const Choice choices[3] = {
      {"On the items", H_GAIN_ITEMS, "Clip gain on the items, clip automation as take envelopes."},
      {"On the track", H_GAIN_TRACK, "Clip gain folded into the track's volume envelope."},
      {"Off", H_GAIN_OFF, "No clip gain."}};
  const int current = !opt_.clipGain ? 2 : opt_.clipGainToTrack ? 1 : 0;

  const double l = px_ + 96, t = y_ + 4, b = t + 26, w = (right_ - l) / 3;
  g_.text(st_->fBody, kInk, "Clip gain", textL_, y_, l, y_ + 32, DT_LEFT);
  g_.rbox(l, t, right_, b, 8, kLine, kPanel);
  for (int i = 0; i < 3; i++) {
    const double cl = l + i * w, cr = cl + w;
    if (i == current) g_.rfill(cl + 1, t + 1, cr - 1, b - 1, 7, kBlue);
    else if (i > 0 && i - 1 != current) g_.fill(cl, t + 5, cl + 1, b - 5, kLine);
    g_.text(st_->fSmall, i == current ? kWhite : kInk, choices[i].label, cl, t, cr, b, DT_CENTER);
    addHit(st_, cl, t, cr, b, choices[i].id, 0, choices[i].tip);
  }
  y_ += 34;
}

// The video that comes along, or the button to look for one.
void OptionsPainter::videoRow() {
  const double t = y_;
  const VideoClip *video = s_.video.empty() ? nullptr : &s_.video[0];
  if (video && fileExists(video->foundPath)) {
    row("Video: " + baseName(video->foundPath), opt_.video, true, H_VIDEO,
        video->manual
            ? "The picture you chose, on a VIDEO track at the top, at its own timecode (or where the AAF starts)."
            : "The picture the AAF points to, on a VIDEO track at the top.");
    button(st_, g_, right_ - 80, t + 1, right_, t + 27, "Change\xe2\x80\xa6", H_VIDEO_CHOOSE, 0,
           "Choose another video file.");
    return;
  }
  std::string tip =
      video ? "The AAF points to \"" + video->name +
                  "\", which isn't found. Choose the file: it goes on a VIDEO track at the top, where the AAF puts it."
            : "Choose the picture: it goes on a VIDEO track at the top, at its own timecode (or where the AAF starts).";
  g_.text(st_->fBody, kMute, video ? "The AAF's video isn't found." : "This AAF has no video.", textL_, t, px_ + 220,
          t + 28, DT_LEFT);
  button(st_, g_, right_ - 134, t + 1, right_, t + 27, "Search for video\xe2\x80\xa6", H_VIDEO_CHOOSE, 0,
         std::move(tip));
  y_ += 28;
}

// Whether WAV files are copied or stay where they are.
void OptionsPainter::audioFiles() {
  row("Copy audio into a subfolder", opt_.copyToSubdir, true, opt_.copyToSubdir ? H_COPY_NO : H_COPY_YES,
      "On: WAV files are copied into the audio subfolder. Off: they stay where they are. MXF, AIFF and embedded audio "
      "always become Broadcast WAV in the subfolder.");
}

// Where the audio goes: the shortened folder with the subfolder in full, which a click renames.
void OptionsPainter::subfolderBox() {
  const double r = px_ + kOpW - 104, t = y_ + 4, b = y_ + 44;
  g_.rbox(textL_, t, r, b, 8, kLine, kPanel);
  g_.text(st_->fSmall, kMute, opt_.copyToSubdir ? "Audio goes to" : "Converted audio goes to", textL_ + 8, t + 3, r - 8,
          t + 19, DT_LEFT);

  if (st_->editKind != EditKind::AudioSubfolder) {
    std::string folder = opt_.destDir;
    if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') folder += "/";
    std::string sub = opt_.subdir.empty() ? defaultSubdir(s_) : opt_.subdir;
    const size_t room = (size_t)std::max(24.0, (r - textL_ - 16) / 6.2); // in characters
    if (sub.size() > room / 2) sub = utf8Head(sub, room / 2 - 1) + "\xe2\x80\xa6";
    g_.text(st_->fSmall, kInk, shortPath(folder, std::max<size_t>(12, room - sub.size())) + sub, textL_ + 8, t + 19,
            r - 8, b - 3, DT_LEFT);
  }
  st_->subRc = devRect(st_, textL_ + 6, t + 19, r - 6, b - 3);
  addHit(st_, textL_, t, r, b, H_SUBDIR, 0, "Click to rename the audio subfolder.");
  button(st_, g_, r + 8, t + 5, right_, b - 5, "Choose\xe2\x80\xa6", H_DEST_CHOOSE, 0,
         "Choose the folder the audio subfolder goes into.");
  y_ += 52;
}

// How many media files were found, and the link to search for the others.
void OptionsPainter::mediaFound() {
  int ok = 0, total = 0;
  mediaCount(st_, &ok, &total);
  g_.text(st_->fSmall, ok == total ? theme().green : kRed,
          ok == total ? strprintf("All %d media files found", total)
                      : strprintf("%d of %d media files missing", total - ok, total),
          textL_, y_, px_ + 220, y_ + 24, DT_LEFT);

  const char *link = "Search for files\xe2\x80\xa6";
  const double w = g_.width(st_->fSmall, link);
  g_.text(st_->fSmall, kBlue, link, right_ - 6 - w, y_, right_, y_ + 24, DT_RIGHT);
  addHit(
      st_, right_ - 4 - w, y_, right_ + 4, y_ + 24, H_LOCATE, 0,
      "Choose a folder that holds media. All its subfolders are searched, and OLAAF remembers it for the next import.");
  y_ += 28;
}

// The version under a thin line, at the bottom of the panel.
void OptionsPainter::versionLine() {
  g_.fill(textL_, y_, right_, y_ + 1, kLine);
  g_.text(st_->fTag, kMute, "V " OLAAF_VERSION_STRING " developed with AI assistance \xc2\xb7 dmajorsound.com", textL_,
          y_ + 4, right_, y_ + 24, DT_LEFT);
}

} // namespace

// Draws the Options panel under its button: what is imported, the video, and where the audio files go.
void paintOptions(State *st, const Gfx &g) { OptionsPainter(st, g).paint(); }

} // namespace olaaf
