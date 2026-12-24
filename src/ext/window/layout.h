// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The window's fixed numbers: its size and geometry in layout pixels, the timers and the ids of everything that can be
// clicked. The layout is designed at W x H and zoomed to the window (relayout in widgets.h).

#pragma once
namespace olaaf {

// The size of the import window in layout pixels.
const int W = 1180, H = 742;

// The window's timers: waveforms arriving, playback position, the update check, the blinking update dot, the download
// progress and the error log note (new entries, blinking).
const int kPeakTimer = 7, kPlayTimer = 8, kUpdTimer = 10, kBlinkTimer = 11, kDlTimer = 12, kLogTimer = 13;

// From top to bottom: the bar on top, the arrange window (ruler, lanes, horizontal scrollbar), the bar for the
// selected events and the footer.
const double kL = 16, kR = W - 16;
const double kTopH = 64;       // the bar on top
const double kAT = kTopH + 12; // arrange window top
const double kHdr = 220;       // lane header width
// Why (2026-11-23, commit cafd920): rows became 36 tall so the event name and its waveform both fit.
const double kRuler = 30, kRowH = 36, kSb = 12;
const int kRows = 15;
const double kLT = kAT + 1 + kRuler;                // first lane
const double kLB = kLT + kRows * kRowH;             // below the last lane
const double kAB = kLB + kSb + 2;                   // arrange window bottom
const double kTlx = kL + kHdr + 1;                  // timeline left
const double kTlr = kR - 1 - kSb;                   // timeline right (vertical scrollbar beside it)
const double kFootH = 28;                           // footer: hints for what is under the mouse
const double kEvT = kAB + 4, kEvB = H - kFootH - 2; // the bar under the arrange view

// What a clickable area does. Painting registers every area with its id (and an index, such as the track) in
// State::hits, and a click looks up the area under the mouse.
enum HitId {
  H_NONE,
  H_THEME,
  H_VIDEO,
  H_MARKERS,
  H_FOLDERS,
  H_ZOOM_FIT,
  H_TRACK_CHECK,
  H_TRACK_COLOR,
  H_ZOOM_IN,
  H_ZOOM_OUT,
  H_MERGE,
  H_FADES,
  H_COPY_YES,
  H_COPY_NO,
  H_SUBDIR,
  H_DEST_CHOOSE,
  H_LOCATE,
  H_CANCEL,
  H_IMPORT,
  H_TC_VALUE,
  H_TC_CURSOR,
  H_PAL,
  H_PAL_CUSTOM,
  H_PAL_NONE,
  H_LANES,
  H_TRACK_NAME,
  H_FOLD_ASSIGN,
  H_FOLD_NONE,
  H_FOLD_RENAME,
  H_FOLD_DELETE,
  H_FOLD_NEW,
  H_FOLD_POP,
  H_FOLD_COLOR,
  H_PAL_BG,
  H_FROW_RENAME,
  H_FROW_COLOR,
  H_EV_REMOVE,
  H_EV_RESTORE,
  H_EV_UP,
  H_EV_DOWN,
  H_EV_AUTOMATION,
  H_EV_RESET,
  H_EV_MUTE,
  H_NEW_FOLDER,
  H_TRACK_FOLDERMENU,
  H_TRACK_DELETE,
  H_VIDEO_CHOOSE,
  H_SHOW_AUTO,
  H_TRACK_DEST,
  H_DEST_NEW,
  H_DEST_MATCHALL,
  H_DEST_PICK,
  H_DEST_POP,
  H_DEST_OVERWRITE,
  H_OPTS,
  H_OPTS_BG,
  H_GAIN_ITEMS,
  H_GAIN_TRACK,
  H_GAIN_OFF,
  H_FPS_OK,
  H_FPS_SHOW,
  H_EV_PLAY,
  H_TL_PLAY,
  H_RULER,
  H_HELP,
  H_HELP_CLOSE,
  H_HELP_BG,
  H_UPDATE,
  H_EV_SWAP,
  H_GONIO_CLOSE,
  H_GONIO_BG,
  H_GONIO_TOGGLE,
  H_TRACK_SOLO,
  H_SAMPLES,
  H_MISS_OPEN,
  H_MISS_BG,
  H_MISS_PICK,
  H_THEME_PICK,
  H_THEME_BG,
  H_RULES,
  H_RULES_BG,
  H_RULE_COLOR,
  H_RULE_NAME,
  H_RULE_WORDS,
  H_RULES_SORT,
  H_RULES_RESET,
  H_TPL_CHOOSE,
  H_TPL_CLEAR,
  H_RULES_CLOSE,
  H_FRESH,
  H_REEL,
  H_REEL_ADD,
  H_REEL_REMOVE,
  H_MISS_PAGE,
  H_MISS_CLOSE,
  H_TC_RESET,
  H_REMOVE_EMPTY,
  H_TRACK_STEREO,
  H_FOLD_TOGGLE,
  H_SORT_NOW,
  H_REEL_SHARE,
  H_REEL_OWN,
  H_REEL_ASK_BG,
  H_REEL_MODE,
  H_SORT_RESET,
  H_EMBED_LOAD,
  H_EMBED_SKIP,
  H_EMBED_BG,
  H_SORT_SUBS,
  H_HELP_MANUAL,
  H_START_PICK,
  H_START_RECENT,
  H_START_CANCEL,
  H_START_FMT,
  H_LOG,       // the "Error log" note on top
  H_LOG_BG,    // the error log popover
  H_LOG_SAVE,  // ... Save as
  H_LOG_SEND,  // ... Send to support
  H_LOG_CLEAR, // ... Clear log
  H_LOG_CLOSE  // ... its close button
};

} // namespace olaaf
