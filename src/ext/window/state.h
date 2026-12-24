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
#include "../../core/pcm_reader.h"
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

// What a line in the arrange window shows: a track, a folder, or the drop line for new tracks.
enum class RowKind { Track, Folder, NewTrack };

// What the mouse is dragging while its button is down.
enum class Drag {
  None,
  VerticalScroll,   // the thumb of the vertical scrollbar
  HorizontalScroll, // the thumb of the horizontal scrollbar
  Events,           // the selected events, to other tracks
  Tracks,           // the selected tracks, by their names
  NameRange,        // over track names, to select them
  NameClick,        // nothing yet: a click on a name with a modifier key, decided on release
  Marquee           // a frame over the lanes, to select events
};

// Which value the text field changes.
enum class EditKind { None, Timecode, FolderName, AudioSubfolder, TrackName, RuleWords, RuleName };

// One line in the arrange window; `track` or `folder` is set for its kind.
struct Row {
  RowKind kind;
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

// The edit as it was before a step, for undo and redo: the tracks, the folders and the selection.
struct Snap {
  std::vector<Track> tracks;
  std::vector<Folder> folders;
  std::set<int> sel;
  bool edited;
};

// What belongs to one AAF tab (reel) and is kept while another one is shown: its view, selection and undo steps.
struct ReelView {
  bool visited = false; // the tab was shown before
  int scrollRow = 0;
  double viewStart = 0, viewLen = 60; // the part of the timeline shown, in seconds
  double tcAbs = 0;                   // the timecode offset (tcOffset) without its sign
  bool tcMinus = false;               // ... and its sign
  double playhead = -1;               // timeline seconds (AAF time); -1 = where the AAF starts
  std::set<int> sel;                  // selected clip ids
  // The tracks selected by their names, to drag them into a folder.
  // Why (2026-12-23, Bernd's request to clean up the code): indices into the shown AAF's tracks, so they belong to its
  // tab. They used to stay when another tab was shown, and + Folder crashed when that AAF had fewer tracks.
  std::set<int> selTracks;
  std::set<int> solo; // soloed tracks (uid): only these play; listening only, not the import
  bool edited = false;
  bool merge = true;        // .L / .R pairs are combined
  bool choicesBack = false; // the last import's choices for this AAF were put back
  bool freshNow = false;    // "Start fresh" was the last step (nothing to go back to)
  std::vector<Snap> undo, redo;

  // The AAF as it was before the last import's choices, for "Start fresh".
  struct Fresh {
    std::vector<Track> tracks;
    std::vector<Folder> folders;
    std::vector<VideoClip> video;
    ImportOptions opt;
  } fresh;
};

// Everything one window knows: the AAF being imported and its options, the layout, what is selected, dragged, open or
// playing, and the fonts. One State per window (the import dialog or the start window). The ReelView in it is the shown AAF's.
struct State : ReelView {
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
  RECT vTrack{}, vThumb{}, hTrack{}, hThumb{}, lanesRc{};
  double rangeA = 0, rangeB = 1;
  Drag drag = Drag::None;
  int dragFromX = 0, dragFromY = 0;
  double dragValue = 0;
  bool dragMoved = false;
  int dragRows = 0;         // tracks the events are being dragged by (in shown order)
  bool dragBlocked = false; // ... onto a spot another event holds, with no free track beyond
  int dragEff = 0;          // where they really go (the next free track when the spot is taken)
  int dragFromPos = 0;      // shown position of the track the drag started on
  int pressedClip = 0;
  int pressedTrack = -1;
  int anchorTrack = -1; // Shift-click selects from here to the clicked track
  int dropRow = -1;     // slot (line above that row) the selected tracks would be dropped at
  int dragMouseY = 0;
  int rangeFromRow = -1;      // dragging over names selects from this row
  unsigned lastNameClick = 0; // double-click on a track name renames it
  int lastNameTrack = -1;
  RECT nameRc{};
  bool moveAutomation = true;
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

  // Drag to select events.
  bool marquee = false;
  double mqX0 = 0, mqY0 = 0, mqX1 = 0, mqY1 = 0; // device pixels
  std::set<int> mqBase;                          // the selection before (Shift adds)
  bool showSamples = false;                      // positions also in samples
  bool missingOpen = false;                      // the list of missing media
  int missScroll = 0;                            // ... scrolled by this many files
  bool rulesOpen = false;                        // the folder sorting rules and the track template
  std::set<std::string> closedFolders;           // folders shown closed in the track list (their tracks still import)
  std::vector<ReelView> reelViews;               // what each AAF tab had when another one was shown
  int reel = 0;                                  // the AAF shown
  std::string reelMsg;
  std::string tplLoaded; // the template the list below is from
  std::vector<olaaf::TemplateTrack> tplTracks;
  bool themeMenu = false; // the look menu in the footer
  std::string headTip;    // everything about the AAF, for the footer
  double missingX = 0;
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
  EditKind editKind = EditKind::None;
  int editTrack = -1;
  std::string editKey;
  RECT tcRc{}, subRc{}, editRc{};
  HBRUSH editBrush = nullptr;
  HFONT fClip = nullptr, fTag = nullptr, fBody = nullptr, fBold = nullptr, fSmall = nullptr, fSec = nullptr,
        fMono = nullptr, fMonoBig = nullptr, fMonoSmall = nullptr, fHead = nullptr, fWord = nullptr, fKey = nullptr,
        fName = nullptr, fTiny = nullptr, fMicro = nullptr, fHero = nullptr;

  // Asks the system to paint the window again.
  void repaint() const { InvalidateRect(hwnd, NULL, FALSE); }

  // Converts device pixels (the mouse) to layout pixels.
  double layoutX(double x) const { return (x - ox) / scale; }
  double layoutY(double y) const { return (y - oy) / scale; }

  // Whether something is being typed into the text field.
  bool editing() const { return editKind != EditKind::None; }

  // Whether a drag of this kind is under way: the button is down and the mouse has moved.
  bool dragging(Drag kind) const { return drag == kind && dragMoved; }

  // The popovers that hang on one track or folder: its folder, the REAPER track it goes on, its color.
  bool popoverOpen() const { return folderTrack >= 0 || destTrack >= 0 || paletteOpen(); }
  bool paletteOpen() const { return palTrack >= 0 || !palFolder.empty(); }
  void closePopovers() {
    folderTrack = destTrack = -1;
    closePalette();
  }
  void closePalette() {
    palTrack = -1;
    palFolder.clear();
  }

  // The panels opened from the bar on top (the error log is separate, because switching tabs leaves it open).
  bool panelOpen() const { return optsOpen || helpOpen || missingOpen || rulesOpen || themeMenu; }
  void closePanels() { optsOpen = helpOpen = missingOpen = rulesOpen = themeMenu = false; }

  // Selects one track, or one event, and nothing else of its kind.
  void selectOnlyTrack(int track) { selTracks = {track}; }
  void selectOnlyEvent(int clipId) { sel = {clipId}; }

  // Lets go of every event and track; needed whenever the tracks are built anew.
  void clearSelection() {
    sel.clear();
    selTracks.clear();
  }

  // Keeps a setting for the next time OLAAF runs.
  void saveSetting(const char *key, const std::string &value) const {
    if (host && host->setSetting) host->setSetting(key, value);
  }
};

} // namespace olaaf
