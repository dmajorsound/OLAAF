// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Clicks in the Options panel, on the video and in the list of missing media.

#include <string>

#include "../../core/audiofile.h"
#include "../../core/util.h"
#include "click_handlers.h"
#include "edits.h"
#include "file_dialogs.h"
#include "layout.h"
#include "media_search.h"
#include "missing_panel.h"
#include "state.h"
#include "text_edit.h"

namespace olaaf {

// Chooses the video by hand. The AAF's own (missing) picture keeps its place. Any other file goes to its own timecode
// when it has one (MOV / MP4 timecode track, MXF), otherwise to where the AAF starts.
static void chooseVideo(State *st) {
  Session &s = st->imp->session();
  std::string path;
  if (!st->host->pickFile || !st->host->pickFile("OLAAF: choose the video for this AAF", &path) || path.empty()) return;
  st->opt->video = true;
  if (!s.video.empty() && !s.video[0].manual) {
    s.video[0].foundPath = path;
    st->tip = "Video found: " + baseName(path) + ", placed where the AAF puts it.";
    return;
  }
  double tc = 0;
  const bool hasTc = videoStartTimecode(path, &tc) && (tc > 0 || s.firstClip() < 1.0);
  VideoClip v;
  v.foundPath = path;
  v.name = baseName(path);
  v.pos = hasTc ? tc : s.firstClip();
  v.manual = true;
  s.video = {v};
  st->tip = hasTc ? "Video placed at its own timecode " + formatTC(tc, s.fps) + "."
                  : "The video has no timecode: placed where the AAF starts, " + formatTC(v.pos, s.fps) + ".";
}

// Turns combining .L / .R pairs on or off. The tracks are rebuilt, so the undo steps no longer fit them.
static void toggleMergeStereo(State *st) {
  st->undo.clear();
  st->redo.clear();
  st->merge = !st->merge;
  keepTrackChoices(st, [&]() { st->imp->setMergeStereo(st->merge); });
  st->opt->mergeStereo = st->merge;
  st->clearSelection();
  st->edited = false;
}

// Options, video and missing media (see click_handlers.h).
bool clickOptions(State *st, const Hit &hit) {
  Session &s = st->imp->session();
  ImportOptions &opt = *st->opt;
  switch (hit.id) {
  case H_OPTS:
    st->optsOpen = !st->optsOpen;
    st->closePopovers();
    break;
  case H_MERGE: toggleMergeStereo(st); break;
  case H_FADES: opt.fades = !opt.fades; break;
  case H_MARKERS: opt.markers = !opt.markers; break;
  case H_FOLDERS:
    opt.folders = !opt.folders;
    st->folderTrack = -1;
    break;
  case H_SAMPLES:
    st->showSamples = !st->showSamples;
    st->saveSetting("samples", st->showSamples ? "1" : "0");
    break;
  case H_GAIN_ITEMS:
  case H_GAIN_TRACK:
    opt.clipGain = true;
    opt.clipGainToTrack = hit.id == H_GAIN_TRACK;
    break;
  case H_GAIN_OFF: opt.clipGain = false; break;

  // Where the audio goes
  case H_COPY_YES: opt.copyToSubdir = true; break;
  case H_COPY_NO: opt.copyToSubdir = false; break;
  case H_SUBDIR:
    startEdit(st, EditKind::AudioSubfolder, st->subRc, opt.subdir.empty() ? defaultSubdir(s) : opt.subdir);
    break;
  case H_DEST_CHOOSE: {
    std::string dir;
    if (pickFolder(st->hwnd, "OLAAF: choose where the audio subfolder goes", opt.destDir, &dir)) opt.destDir = dir;
    break;
  }

  // The picture
  case H_VIDEO: opt.video = !opt.video; break;
  case H_VIDEO_CHOOSE: chooseVideo(st); break;

  // Missing media
  case H_MISS_OPEN:
    st->missingOpen = !st->missingOpen;
    st->optsOpen = false;
    break;
  case H_MISS_CLOSE: st->missingOpen = false; break;
  case H_MISS_PAGE: st->missScroll += hit.idx * ((int)kMissRows - 1); break;
  case H_MISS_PICK: locateOne(st, hit.idx); break;
  case H_LOCATE: locateFolder(st); break;
  default: return false;
  }
  return true;
}

} // namespace olaaf
