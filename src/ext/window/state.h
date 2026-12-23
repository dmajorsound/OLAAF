// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What one window knows: the State struct and the small types in it.

#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../../core/choices.h"
#include "../../core/peaks.h"
#include "../../core/track_template.h"
#include "../dialog.h"
#include "../theme.h"

namespace olaaf {

// A clickable area in device pixels, with its id, its index and the hint shown in the footer.
struct Hit {
  RECT r;
  int id;
  int idx;
  std::string tip;
};

// An event's area in device pixels and its clip id, for clicks on events.
struct ClipHit {
  RECT r;
  int id;
};

// One line in the arrange window: a folder, a track, or the "new track" drop line.
struct Row {
  int kind; // 0 track, 1 folder, 2 drop line
  int track = -1;
  std::string folder;
};

// The start window: what it offers, and what was picked.
struct StartData {
  std::vector<std::string> recent;                           // AAFs opened before, newest first
  std::function<std::vector<std::string>(HWND parent)> pick; // the file chooser (several at once)
  std::vector<std::string> result;
  std::function<void(const char *key)> saveTheme; // keeps the look picked here ("system", "dark", "light")
};

// Everything one window knows: the AAF being imported and its options, the layout, what is selected, dragged, open or
// playing, and the fonts. One State per window (the import dialog or the start window).
struct State {
  PeakCache peaks;   // waveform overviews, read in the background
  int peakSeen = -1; // peaks.version() at the last paint
  Importer *imp = nullptr;
  ImportOptions *opt = nullptr;
  const DialogHost *host = nullptr;
  HWND hwnd = nullptr;
  double scale = 1.0;    // device pixels per layout pixel (DPI x window zoom)
  double base = 1.0;     // DPI scale (Windows), 1 on macOS
  double ox = 0, oy = 0; // layout origin in the window (centered)
  std::vector<Hit> hits;
  std::vector<ClipHit> clipHits;
  std::vector<Row> rows;  // what the arrange window shows, top to bottom
  std::vector<int> order; // track indices in the order they are shown
  // The hint in the footer; empty shows the general one.
  // Why (2026-11-25, bug, commit 3a0b8d7; 2026-12-23, Bernd's request to clean up the code): hints are copies, never
  // pointers into a text that the next repaint rebuilds. Such a pointer showed random characters in the footer, first
  // in the import window and later in the start window.
  std::string tip;
  int scrollRow = 0;
  double viewStart = 0, viewLen = 60;
  bool tcMinus = false;
  double tcAbs = 0;
  RECT vTrack{}, vThumb{}, hTrack{}, hThumb{}, lanesRc{};
  double rangeA = 0, rangeB = 1;
  int drag = 0; // 1 vertical thumb, 2 horizontal thumb, 3 events
  int dragFromX = 0, dragFromY = 0;
  double dragValue = 0;
  bool dragMoved = false;
  int dragRows = 0;         // tracks the events are being dragged by (in shown order)
  bool dragBlocked = false; // ... onto a spot another event holds, with no free track beyond
  int dragEff = 0;          // where they really go (the next free track when the spot is taken)
  int dragFromPos = 0;      // shown position of the track the drag started on
  int pressedClip = 0;
  std::set<int> selTracks; // tracks selected by their names (to drag them into a folder)
  int pressedTrack = -1;
  int anchorTrack = -1; // Shift-click selects from here to the clicked track
  int dropRow = -1;     // slot (line above that row) the selected tracks would be dropped at
  int dragMouseY = 0;
  int rangeFromRow = -1;      // dragging over names selects from this row
  unsigned lastNameClick = 0; // double-click on a track name renames it
  int lastNameTrack = -1;
  RECT nameRc{};
  std::set<int> sel; // selected clip ids
  bool moveAutomation = true;
  bool edited = false;
  bool merge = true;
  bool accepted = false;
  // Why (2026-11-23, commit 254438c): the import window no longer blocks REAPER, so the edit cursor can be moved and
  // the project scrolled while it is open.
  bool modeless = false; // REAPER stays usable while the window is open
  bool optsOpen = false; // the Options panel
  struct {
    double l, t, r, b;
  } optsBtn{0, 0, 0, 0};
  bool fpsDismissed = false; // the frame rate warning was closed
  // Which media files exist (mediaThere).
  Importer *exImp = nullptr;
  int exRev = -1, mediaRev = 0;
  long long exTick = 0;
  std::vector<char> ex;
  StartData *start = nullptr; // the start window (no AAF yet)
  int startHover = -1;
  // Audio inside the AAF: asked once per AAF whether to unpack it now (waveforms, listening) or show the items only.
  bool embedAsk = false;
  std::set<Importer *> embedAsked;
  struct EmbedJob { // one AAF being unpacked on a worker thread
    Importer *imp = nullptr;
    std::string dir;
    std::vector<int> media;
    std::thread th;
    std::mutex mu;
    std::vector<std::pair<int, std::string>> ready; // unpacked, not yet put into the session (the window does that)
    std::atomic<int> done{0};
    std::atomic<bool> stop{false}, finished{false};
  };
  std::unique_ptr<EmbedJob> embedJob;
  std::vector<std::pair<Importer *, std::string>> embedQueue; // AAFs waiting their turn
  bool reelAsk = false;                                       // after adding AAFs: same tracks or their own tracks?
  bool reelAskRelated = false; // ... they look like one film (numbered reels / same track layout)
  std::string reelAskWhy, reelAskNames;
  int hoverRow = -1;                 // row under the mouse (its track icons show)
  int playClip = 0;                  // the event being listened to (0 = none)
  double playPos = -1;               // seconds into it
  bool playTL = false;               // listening to the whole timeline
  double playhead = -1;              // timeline seconds (AAF time); -1 = where the AAF starts
  double playFrom = 0;               // where timeline playback started (stop goes back there)
  bool helpOpen = false;             // the help and shortcut window
  std::map<long long, int> laneShow; // reel + track uid (laneKey) -> automation shown: 1 volume (V), 2 pan (P)
  unsigned menuTick = 0;             // when a right-click menu last opened
  double mouseLX = -1, mouseLY = -1; // mouse, in layout units
  std::string updTag, updUrl;        // a newer OLAAF on GitHub
  bool blinkOn = true;               // the update dot blinks
  int updPolls = 0;
  bool logOpen = false;      // the error log popover
  bool logBlinkOn = true;    // the error log dot blinks while there are entries nobody has looked at
  int logShown = -1;         // errorLogCount() at the last check, to repaint when entries arrive
  double logR = 0, logB = 0; // the note's right and bottom edge (layout), where the popover hangs
  std::string logNote;       // what the last Save as / Send to support did

  // Undo / redo of the edits made here (tracks, folders and the selection as they were).
  struct Snap {
    std::vector<Track> tracks;
    std::vector<Folder> folders;
    std::set<int> sel;
    bool edited;
  };
  std::vector<Snap> undo, redo;

  // Drag to select events.
  bool marquee = false;
  double mqX0 = 0, mqY0 = 0, mqX1 = 0, mqY1 = 0; // device pixels
  std::set<int> mqBase;                          // the selection before (Shift adds)
  bool showSamples = false;                      // positions also in samples
  bool missingOpen = false;                      // the list of missing media
  int missScroll = 0;                            // ... scrolled by this many files
  bool rulesOpen = false;                        // the folder sorting rules and the track template
  std::set<std::string> closedFolders;           // folders shown closed in the track list (their tracks still import)
  bool choicesBack = false;                      // the last import's choices for this AAF were put back
  bool freshNow = false;                         // "Start fresh" was the last step (nothing to go back to)
  struct Fresh {
    std::vector<Track> tracks;
    std::vector<Folder> folders;
    std::vector<VideoClip> video;
    ImportOptions opt;
  };
  Fresh fresh; // how it was before, for "Start fresh"
  // Reels: what each AAF tab had when another one was shown.
  struct ReelView {
    bool inited = false;
    int scrollRow = 0;
    double viewStart = 0, viewLen = 60, tcAbs = 0, playhead = -1;
    bool tcMinus = false, edited = false, merge = true, choicesBack = false, freshNow = false;
    std::set<int> sel, solo;
    std::vector<Snap> undo, redo;
    Fresh fresh;
  };
  std::vector<ReelView> reelViews;
  int reel = 0; // the AAF shown
  std::string reelMsg;
  std::string tplLoaded; // the template the list below is from
  std::vector<olaaf::TemplateTrack> tplTracks;
  bool themeMenu = false; // the look menu in the footer
  std::string headTip;    // everything about the AAF, for the footer
  double missingX = 0;
  std::set<int> solo;     // soloed tracks (uid): only these play; listening only, not the import
  bool gonioOpen = false; // the stereo meter is wanted (shows while a stereo event is selected)
  PcmReader rdL, rdR;     // the files the meter reads (one stereo file: both the same)
  int rdChL = 0, rdChR = 1;
  bool rdSwap = false;
  double rdOffset = 0;                        // file time where the event starts
  double corr = 0;                            // smoothed correlation
  std::vector<std::pair<float, float>> gonio; // the latest points (L, R)
  std::function<void(bool)> onClose;          // modeless: called after the window is gone
  // Popovers
  int palTrack = -1;     // color popover for this track ...
  std::string palFolder; // ... or for this folder
  double palX = 0, palY = 0, palY0 = 0;
  int folderTrack = -1; // folder popover for this track
  int destTrack = -1;   // "put on" popover for this track (an existing REAPER track or a new one)
  double dpX = 0, dpY = 0, dpY0 = 0;
  int destScroll = 0;
  std::vector<std::pair<std::string, std::string>> projTracks; // GUID, name - read when the popover opens
  double fpX = 0, fpY = 0, fpY0 = 0;

  // In-place text editor
  HWND tcEdit = nullptr;
  int editKind = 0; // 0 none, 1 timecode offset, 2 folder name, 3 audio subfolder, 4 track name
  int editTrack = -1;
  std::string editKey;
  RECT tcRc{}, subRc{}, editRc{};
  HBRUSH editBrush = nullptr;
  HFONT fClip = nullptr, fTag = nullptr, fBody = nullptr, fBold = nullptr, fSmall = nullptr, fSec = nullptr,
        fMono = nullptr, fMonoBig = nullptr, fMonoSmall = nullptr, fHead = nullptr, fWord = nullptr, fKey = nullptr,
        fName = nullptr, fTiny = nullptr, fMicro = nullptr, fHero = nullptr;
};

} // namespace olaaf
