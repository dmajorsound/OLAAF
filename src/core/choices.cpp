// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Saving and restoring the dialog's choices for one AAF (see choices.h). The text format is line based and tab
// separated, starting with the line "OLAAF choices 1". A fingerprint of the AAF's events makes sure choices are only
// applied to the same edit: if the AAF was exported again with other events, the dialog starts fresh instead of
// applying choices that no longer fit.

#include "choices.h"
#include "sort_rules.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <utility>

namespace olaaf {

// What was done to an event, as saved in the "events" rows.
enum EventFlags { kRemoved = 1, kSwapped = 2, kMuted = 4 };

// Hashes the AAF's path (lower case, forward slashes) into a 16-digit hex file name.
std::string choicesFileName(const std::string &aafPath) {
  std::string p = aafPath;
  for (auto &c : p)
    if (c == '\\') c = '/';
  return strprintf("%016llx.txt", (unsigned long long)textHash(lower(p)));
}

// A fingerprint of the AAF's events (id, position and length of every clip), so choices are only put back onto the
// same edit. Returns "<count>-<hash>".
// Why (2026-11-24, commit ecadb0e): if the AAF was exported again with other events, the dialog starts fresh instead of
// putting the old choices back.
static std::string fingerprint(const Session &s) {
  std::vector<std::string> rows;
  for (auto &t : s.tracks)
    for (auto &c : t.clips)
      rows.push_back(strprintf("%d:%lld:%lld", c.id, llround(c.pos * 1000), llround(c.len * 1000)));
  std::sort(rows.begin(), rows.end());
  uint64_t h = kHashStart;
  for (auto &r : rows) h = textHash(r + ";", h);
  return strprintf("%zu-%016llx", rows.size(), (unsigned long long)h);
}

// Makes a value safe as one field: tabs and line breaks would split the line, so they become spaces.
static std::string field(std::string v) {
  for (auto &c : v)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return v;
}

// ---- Writing ----

// Writes the choices: the AAF, the events fingerprint, the options, the audio subfolder, a video picked by hand,
// every folder, and every track with its settings followed by an "events" line that lists its clips with their
// removed / swapped / muted flags.
std::string choicesToText(const Session &s, const ImportOptions &opt) {
  std::string out = "OLAAF choices 1\n";
  out += "aaf\t" + field(s.aafPath) + "\n";
  out += "events\t" + fingerprint(s) + "\n";
  out += strprintf("options\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", opt.mergeStereo, opt.fades, opt.markers,
                   opt.folders, opt.clipGain, opt.clipGainToTrack, opt.copyToSubdir, opt.video, opt.overwriteEnvelopes);
  out += "subdir\t" + field(opt.subdir) + "\n";
  if (!s.video.empty() && !s.video[0].foundPath.empty())
    out += strprintf("video\t%d\t%.6f\t", s.video[0].manual, s.video[0].pos) + field(s.video[0].foundPath) + "\n";
  for (auto &f : s.folders)
    out += "folder\t" + field(f.key) + strprintf("\t%06x\t", f.color) + field(f.name) + "\t" + field(f.parent) + "\n";
  for (auto &t : s.tracks) {
    out += strprintf("track\t%d\t%d\t%d\t%d\t%06x\t", t.uid, t.created, t.import, t.channels, t.color) +
           field(t.group) + "\t" + field(t.target) + "\t" + field(t.targetName) + "\t" + field(t.name) + "\n";
    std::string ev = "events";
    for (auto &c : t.clips)
      ev += strprintf("\t%d:%d", c.id, (c.excluded ? kRemoved : 0) | (c.swapLR ? kSwapped : 0) | (c.mute ? kMuted : 0));
    out += ev + "\n";
  }
  return out;
}

// ---- Reading ----

// The saved text as rows of fields, and what each kind of row means.
class SavedChoices {
public:
  using Row = std::vector<std::string>;

  // Splits the text into rows. False when it isn't a complete set of choices.
  bool parse(const std::string &text);

  bool mergeStereo() const { return isOn(1); }
  const std::string &eventsFingerprint() const { return (*events_)[1]; }

  // Writes the saved options over `opt`.
  void readOptions(ImportOptions &opt) const;

  // Rebuilds the folders and the tracks in the saved order from the loaded ones. False when they don't fit.
  std::vector<Folder> readFolders() const;
  bool readTracks(const Session &loaded, std::vector<Track> &tracks) const;

  // Puts the saved video back.
  void readVideo(Session &s) const;

private:
  // Returns the first row of a kind, or nullptr.
  const Row *find(const char *kind) const;

  // Returns whether an option is on; the options start at field 1.
  bool isOn(size_t option) const { return (*options_)[option] == "1"; }

  std::vector<Row> rows_;
  const Row *events_ = nullptr, *options_ = nullptr;
};

// Reads a color as saved ("1f9a8a").
static uint32_t colorFromHex(const std::string &hex) { return (uint32_t)strtoul(hex.c_str(), nullptr, 16); }

const SavedChoices::Row *SavedChoices::find(const char *kind) const {
  for (const Row &r : rows_)
    if (r[0] == kind) return &r;
  return nullptr;
}

// Rows are separated by line breaks and fields by tabs; the first line names the format.
bool SavedChoices::parse(const std::string &text) {
  std::istringstream in(text);
  std::string line;
  if (!std::getline(in, line) || line != "OLAAF choices 1") return false;
  while (std::getline(in, line))
    if (!line.empty()) rows_.push_back(splitText(line, '\t'));
  events_ = find("events");
  options_ = find("options");
  return events_ && events_->size() >= 2 && options_ && options_->size() >= 10;
}

// The options are in a fixed order, as choicesToText wrote them.
void SavedChoices::readOptions(ImportOptions &opt) const {
  opt.mergeStereo = isOn(1);
  opt.fades = isOn(2);
  opt.markers = isOn(3);
  opt.folders = isOn(4);
  opt.clipGain = isOn(5);
  opt.clipGainToTrack = isOn(6);
  opt.copyToSubdir = isOn(7);
  opt.video = isOn(8);
  opt.overwriteEnvelopes = isOn(9);
  if (const Row *subdir = find("subdir")) opt.subdir = subdir->size() > 1 ? (*subdir)[1] : "";
}

// Reads the folders in the saved order.
std::vector<Folder> SavedChoices::readFolders() const {
  std::vector<Folder> folders;
  for (const Row &r : rows_) {
    if (r[0] != "folder" || r.size() < 4) continue;
    Folder f{r[1], r[3], colorFromHex(r[2]), r.size() >= 5 ? r[4] : std::string()};
    std::string key = f.key;
    if (migrateFolder(key, f.color)) { // a folder saved by an older version
      if (f.name == f.key) f.name = key;
      f.key = key;
    }
    folders.push_back(std::move(f));
  }
  return folders;
}

// Puts the events of one saved "events" row on their track. Returns false for an event that isn't in the AAF or was
// already placed: `unplaced` holds the events that still wait for their track.
static bool placeEvents(const SavedChoices::Row &row, std::map<int, const Clip *> &unplaced, Track &track) {
  for (size_t i = 1; i < row.size(); i++) {
    int id = 0, flags = 0;
    if (sscanf(row[i].c_str(), "%d:%d", &id, &flags) != 2) continue;
    const auto found = unplaced.find(id);
    if (found == unplaced.end()) return false;
    Clip clip = *found->second;
    clip.excluded = (flags & kRemoved) != 0;
    clip.swapLR = (flags & kSwapped) != 0;
    clip.mute = (flags & kMuted) != 0;
    track.clips.push_back(std::move(clip));
    unplaced.erase(found);
  }
  return true;
}

// Each track row is followed by a row with its events; every event of the AAF must be placed exactly once.
bool SavedChoices::readTracks(const Session &loaded, std::vector<Track> &tracks) const {
  std::map<int, const Track *> byUid;
  std::map<int, const Clip *> unplaced;
  for (const Track &t : loaded.tracks) {
    byUid[t.uid] = &t;
    for (const Clip &c : t.clips) unplaced[c.id] = &c;
  }

  for (size_t i = 0; i < rows_.size(); i++) {
    const Row &r = rows_[i];
    if (r[0] != "track") continue;
    if (r.size() < 10) return false;

    // An AAF track by its uid, or a track added in the dialog anew.
    const int uid = atoi(r[1].c_str());
    Track t;
    if (r[2] == "1") {
      t.created = true;
      t.uid = uid;
      t.channels = atoi(r[4].c_str());
    } else {
      const auto found = byUid.find(uid);
      if (found == byUid.end()) return false;
      t = *found->second;
      t.clips.clear();
    }

    t.import = r[3] == "1";
    t.color = colorFromHex(r[5]);
    t.group = r[6];
    if (!t.group.empty()) { // older versions: DIA/MUS/ATMO, and the folder's old color copied onto the track
      uint32_t folderColor = t.color;
      migrateFolder(t.group, folderColor);
      if (folderColor != t.color) t.color = 0; // the track takes its folder's color again
    }
    t.target = r[7];
    t.targetName = r[8];
    if (!r[9].empty()) t.name = r[9];

    if (i + 1 < rows_.size() && rows_[i + 1][0] == "events" && !placeEvents(rows_[i + 1], unplaced, t)) return false;
    tracks.push_back(std::move(t));
  }
  return unplaced.empty();
}

// A video picked by hand comes back as long as its file is still there; a video found for the AAF only replaces one
// that is missing now.
void SavedChoices::readVideo(Session &s) const {
  const Row *row = find("video");
  if (!row || row->size() < 4 || !fileExists((*row)[3])) return;
  const std::string &path = (*row)[3];
  if ((*row)[1] == "1") {
    VideoClip v;
    v.manual = true;
    v.foundPath = path;
    v.name = baseName(path);
    v.pos = atof((*row)[2].c_str());
    s.video = {v};
  } else if (!s.video.empty() && !fileExists(s.video[0].foundPath)) {
    s.video[0].foundPath = path;
  }
}

// Puts saved choices back onto a freshly loaded AAF. Every event must find its place exactly once. If anything does
// not fit (other events, a missing track), nothing is changed and false is returned. The options are written to opt
// only on success.
bool applyChoices(const std::string &text, Importer &imp, ImportOptions &opt, std::string *why) {
  SavedChoices saved;
  if (!saved.parse(text)) return false;

  // The .L / .R setting first: it decides which tracks there are, and with that the fingerprint.
  const bool otherMerge = saved.mergeStereo() != opt.mergeStereo;
  if (otherMerge) imp.setMergeStereo(saved.mergeStereo());
  Session &s = imp.session();
  std::vector<Track> tracks;
  if (fingerprint(s) != saved.eventsFingerprint() || !saved.readTracks(s, tracks)) {
    if (otherMerge) imp.setMergeStereo(opt.mergeStereo);
    if (why) *why = "This AAF changed since the last import: it starts fresh.";
    return false;
  }

  s.tracks = std::move(tracks);
  s.folders = saved.readFolders();
  for (Track &t : s.tracks)
    if (!s.folder(t.group)) t.group.clear(); // a folder that is gone: the track goes outside any folder
  saved.readVideo(s);
  saved.readOptions(opt);
  if (why) *why = "Your choices from the last import of this AAF are back.";
  return true;
}

} // namespace olaaf
