// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The import pipeline shared by the REAPER extension and the command line tool:
//   load AAF -> merge .L/.R -> prepare media (locate, copy, convert) -> REAPER track chunks
// The Importer holds the session and everything the dialog changes in it (folders, combined
// tracks, moved and removed events), so that the dialog only has to draw and call it.

#pragma once
#include "aaf_reader.h"
#include "model.h"

#include <functional>
#include <memory>

namespace olaaf {

// Everything that shapes an import, set in the dialog (or by the command line tool).
struct ImportOptions {
  ReadOptions read;
  bool mergeStereo = true; // ".L" + ".R" tracks -> one stereo track
  // Several AAFs: tracks with the same name share one REAPER track (else each AAF gets its own).
  bool reelsShareTracks = true;

  // How a color (0xRRGGBB) is written into the project file. REAPER keeps it in the system's own order
  // (its ColorToNative); the extension sets that here. Without it: 0xBBGGRR, REAPER's order on Windows.
  std::function<uint32_t(uint32_t rgb)> toNative;
  bool fades = true;            // import fades and crossfades
  bool clipGain = true;         // import clip gain as take volume
  bool clipGainToTrack = false; // ... or fold clip gain and its automation into the track volume envelope
  // Tracks put on existing REAPER tracks: replace their volume / pan envelopes over the AAF's time range with
  // the AAF's (off: leave them).
  bool overwriteEnvelopes = false;

  // Dialog view: draw volume / pan automation in the lanes (no effect on the import).
  bool showAutomation = false;
  bool video = true;   // video reference from the AAF on its own track
  bool markers = true; // AAF markers as REAPER markers
  bool folders = true; // create the folder tracks in Session::folders
  // Sort: numbered groups get a folder inside DX, FX, MX ... ("FX A 1", "FX A 2" -> FX > FX A).
  bool subFolders = false;
  bool copyToSubdir = false;              // copy WAVs into <dest>/<subdir>; no = reference in place
  std::string destDir;                    // usually the REAPER project folder
  std::string subdir;                     // default: AAF name + "_Audio"
  std::vector<std::string> searchFolders; // extra places to look for linked media
  double tcOffset = 0.0;                  // seconds added to every position
  std::string relativeTo;                 // write media paths relative to this folder when they are inside it
  std::string trackTemplate;              // a REAPER .RTrackTemplate added on import ("" = none)
};

// What the media stage did, for the import report and the final message.
struct MediaReport {
  int found = 0, missing = 0, copied = 0, converted = 0, extracted = 0, interleaved = 0;
  std::vector<std::string> missingNames;
  std::string logPath; // "OLAAF import log.txt" in the audio folder
};

// One REAPER track to create (or, with targetGuid, items and envelopes for an existing one).
struct TrackChunk {
  std::string text;                      // "<TRACK ... >"
  int folderDepth = 0;                   // REAPER I_FOLDERDEPTH: 1 opens a folder, -1 closes it
  uint32_t color = 0;                    // 0xRRGGBB
  bool videoFromFile = false;            // the VIDEO track: take each item's length from its file
  std::string targetGuid;                // set: no new track - put `items` on this existing REAPER track
  std::vector<std::string> items;        // the "<ITEM ... >" chunks of the track
  std::vector<GainPoint> volEnv, panEnv; // absolute times (offset applied); pan in REAPER's direction (+1 = left)
  std::string volEnvChunk, panEnvChunk;  // the same as "<VOLENV2 ... >" / "<PANENV2 ... >" blocks
  double rangeStart = 0, rangeEnd = 0;   // where the track's events are (offset applied)
  std::string folderKey;                 // the folder (Session::folders key) this track is in, or opens
  bool isFolder = false;                 // the folder track itself
};

// Sorting tracks into folders by their names: each rule is a folder with the words that send a
// track there ("Boom 1" -> DX, "ATMO Stereo 2" -> BG). Editable in the dialog, remembered.
struct SortRule {
  std::string name;
  uint32_t color;
  std::vector<std::string> words;
};

// Returns the folder name for an AAF's unpacked embedded audio (it changes when the AAF file changes).
std::string embeddedCacheName(const std::string &aafPath);

// Returns the built-in rules: DX, FX, MX, BG.
std::vector<SortRule> defaultSortRules();

// Sets the rules in use (an empty list means the defaults).
void setSortRules(const std::vector<SortRule> &rules);

// Turns DIA / MUS / ATMO folders of older versions into DX / MX / BG. True when something changed.
bool migrateFolder(std::string &name, uint32_t &color);

// Returns the rules in use.
const std::vector<SortRule> &sortRules();

// Writes the rules as one line of text for REAPER's settings, and reads them back.
std::string sortRulesToText(const std::vector<SortRule> &rules);
std::vector<SortRule> sortRulesFromText(const std::string &text);

// Splits typed words at commas: "boom, lav" -> {"boom", "lav"}.
std::vector<std::string> splitWords(const std::string &text);

// Returns the folder a track belongs in, from its name; "OTHER" when no rule matches.
std::string trackGroup(const std::string &trackName);

// Finds the name of a numbered group: "FX_A_01", "fx-a 2", "FXA3.L", "(01) FX A" -> key "fxa", shown as "FX A"
// (a name without a number is its own group). Returns false when nothing is left.
bool numberedGroup(const std::string &trackName, std::string *key, std::string *shown);

// Returns the color of a folder rule (gray for folders without one).
uint32_t groupColor(const std::string &group);

// Called with the progress (0..1) and what is being done; returning false cancels.
using Progress = std::function<bool(double fraction, const std::string &what)>;

// One import: the AAF's session as the dialog edits it, and the steps that turn it into REAPER tracks.
class Importer {
public:
  // Reads an AAF into a fresh session. Returns false with a message in `error` on failure.
  bool load(const std::string &aafPath, const ImportOptions &opt, std::string *error);

  // The session being imported.
  Session &session() { return s_; }

  // ---- Audio inside the AAF (embedded), written out early for waveforms and listening in the dialog ----

  // Returns how many files are still inside the AAF (no preview file yet), and their size in `bytes`.
  int embeddedCount(uint64_t *bytes = nullptr) const;

  // Writes one embedded file into `dir` and returns its path ("" on failure). It does not touch the session:
  // safe on a worker thread while the dialog is open (one call at a time per Importer).
  std::string extractEmbeddedPreview(int media, const std::string &dir);

  // The files of an earlier, complete unpacking in `dir`: sets foundPath of every embedded file. False if incomplete.
  bool loadEmbeddedCache(const std::string &dir);

  // Writes the index of a complete unpacking in `dir`, for loadEmbeddedCache next time.
  void saveEmbeddedCache(const std::string &dir) const;

  // Reels: the combined session of all AAFs (after their media is ready) replaces this one.
  void adoptSession(Session s) {
    s_ = std::move(s);
    haveUnmerged_ = false;
  }

  // Locates linked media (search folders + AAF folder). Cheap, no file writes. Call before preview.
  void locateMedia(const ImportOptions &opt);

  // Merges .L/.R track pairs (in place). Returns how many pairs were merged.
  int mergeStereoTracks();

  // Switches the .L/.R merge on or off after loading (keeps the unmerged tracks to go back to).
  // Event edits (removed / moved clips) are reset by this.
  int setMergeStereo(bool on);

  // ---- Event edits from the dialog ----

  // Removes events from the import, or brings them back.
  void setExcluded(const std::vector<int> &clipIds, bool excluded);

  // Moves clips to another track; with `withAutomation` the track volume/pan automation under each
  // clip goes along (it replaces the target's automation over the clip's time range).
  void moveClips(const std::vector<int> &clipIds, int targetTrack, bool withAutomation);

  // Finds a clip by id; `track` gets its track index.
  Clip *findClip(int id, int *track = nullptr);

  // Appends an empty track (same channel count and folder as `like`) and returns its index.
  int addTrack(int like);

  // Deletes a track added in the dialog; its events go back to the AAF tracks they came from.
  // AAF tracks cannot be deleted (returns false).
  bool removeCreatedTrack(int track, bool withAutomation);

  // Empty means nothing can be lost by deleting it: no events on it (not even removed ones), no
  // events that came from it and go back to it on Reset, no volume or pan automation.
  bool trackIsEmpty(int track) const;

  // One .L / .R pair at a time (the button on the track): the other half of a mono track
  // ("Dia.L" <-> "Dia.R"), -1 if there is none.
  int stereoPartner(int track) const;

  // Combines the track and its partner into one stereo track; returns its index, -1 (and why) if
  // their events don't line up.
  int combineStereo(int track, std::string *why);

  // Any two mono tracks into one stereo track (left = `left`), for pairs not named .L / .R.
  // Their events must line up; returns the stereo track's index, -1 (and why) if they can't be combined.
  int combineTracks(int left, int right, std::string *why);

  // Returns the name a combined pair gets: what the two names share ("Boom 1" + "Boom 2" -> "Boom").
  static std::string stereoName(const std::string &left, const std::string &right);

  // Splits a combined stereo track into its two mono tracks again; returns the index of the L half.
  int splitStereo(int track, std::string *why);

  // Returns the indexes of the empty tracks.
  std::vector<int> emptyTracks() const;

  // Deletes the empty tracks (each checked again), puts their names in `names` and returns how many.
  int removeEmptyTracks(std::vector<std::string> *names);

  // Puts the tracks in a new order: newOrder lists every track index once (new position -> old index).
  void reorderTracks(const std::vector<int> &newOrder);

  // Returns the track color as imported: its own color, otherwise the color of its folder (when folders are on).
  uint32_t trackColor(const Track &t, const ImportOptions &opt) const;

  // Returns the track volume as imported at absolute time t (track automation x clip gain when folded into the
  // track).
  double trackVolumeAt(const Track &t, double time, const ImportOptions &opt) const;

  // The track volume envelope as written: the track's own automation, with clip gain folded in when asked.
  std::vector<GainPoint> trackVolumeEnvelope(const Track &t, const ImportOptions &opt) const;

  // ---- Folder tracks ----

  // Sorts the tracks into the folders of the sort rules (DX, FX, MX, BG) and OTHER by their names, only when
  // that gives at least two folders. The dialog can rename, add and remove folders. With subFolders, numbered
  // groups get their own folder inside DX, FX, MX ... ("FX A 1", "FX A 2" -> FX > FX A).
  void assignDefaultFolders(bool subFolders = false);

  // Returns the folder a track goes back to by its name ("" = none there).
  std::string groupFor(const Track &t) const;

  // Removes all folders and puts the tracks in the AAF's order again.
  void clearFolders();

  // Adds a folder and returns its new key.
  std::string addFolder(const std::string &name);

  // Removes a folder and its sub-folders; their tracks go into the folder around them or outside any folder.
  void removeFolder(const std::string &key);

  // ---- Writing ----

  // Copies / converts / extracts media into the destination and assigns each clip its file.
  bool prepareMedia(const ImportOptions &opt, MediaReport *rep, const Progress &progress);

  // Returns the REAPER state chunks, one per imported track ("<TRACK ... >").
  std::vector<TrackChunk> trackChunks(const ImportOptions &opt) const;

  // Returns a complete .rpp project (for the command line tool and REAPER's project import).
  std::string projectRpp(const ImportOptions &opt) const;

private:
  // Numbers the tracks and makes each the home of its own events.
  void assignUids();

  Session s_;
  std::unique_ptr<AafFile> aaf_;
  std::vector<Track> unmerged_;
  bool haveUnmerged_ = false;
};

// Returns the default audio subfolder name: the AAF's name plus "_Audio".
std::string defaultSubdir(const Session &s);

} // namespace olaaf
