// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The session model: everything OLAAF reads from an AAF, as plain structs that depend on neither
// libAAF nor REAPER. The reader fills it, the dialog edits it, and the importer writes REAPER
// tracks from it. All times are in seconds on the absolute timecode timeline
// (01:00:00:00 = 3600.0).

#pragma once
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace olaaf {

// A fade at the start or end of a clip. The shape uses REAPER's numbers (C_FADEINSHAPE): 0 linear,
// 1 fast start, 2 fast end, 3 fast start steep, 4 fast end steep, 5 slow start/end,
// 6 slow start/end steep.
struct Fade {
  double len = 0.0;
  int shape = 0;
};

// What a media file is, which decides whether it can be used as it is or needs converting or extracting.
enum class MediaKind { Wav, Aiff, Mxf, Embedded, Unknown };

// Guesses what a file is from its extension; Unknown when it isn't one of the above.
MediaKind mediaKindOf(const std::string &path);

// One audio file referenced by the AAF (one essence), linked on disk or embedded in the AAF.
struct Media {
  std::string name;        // name shown in the editor
  std::string originalUri; // as written in the AAF (file:///...)
  std::string foundPath;   // where we found it on disk (empty = missing)
  std::string outPath;     // file REAPER will use (after copy / conversion)
  MediaKind kind = MediaKind::Unknown;
  int channels = 1;
  int sampleRate = 48000;
  int bits = 24;
  int64_t length = 0;         // samples per channel
  int64_t timeReference = 0;  // samples since midnight (BWF), from the source mob
  void *aafEssence = nullptr; // aafiAudioEssenceFile*, used for embedded extraction

  // Returns whether this is a linked file that was not found.
  bool isMissing() const { return kind != MediaKind::Embedded && foundPath.empty(); }
};

// Which media file, and which channel of it, feeds one channel of a clip.
struct Source {
  int media = -1;  // index into Session::media
  int channel = 0; // 0 = all channels of the file, else 1-based channel
};

// One point of a gain or pan envelope.
struct GainPoint {
  double time; // seconds from clip start
  double gain; // linear
};

// One event on a track: a piece of one or more media files at a timeline position.
struct Clip {
  std::string name;
  double pos = 0.0;       // timeline position (s)
  double len = 0.0;       // length (s)
  double srcOffset = 0.0; // start inside the source file (s)
  double gain = 1.0;      // linear clip gain
  bool mute = false;
  Fade fadeIn, fadeOut;
  std::vector<Source> sources;    // one per clip channel
  std::vector<GainPoint> gainEnv; // clip gain automation (optional)
  std::string outPath;            // file used by REAPER for this clip (set by media stage)
  int chanMode = 0;               // REAPER take channel mode (0 normal, 3 left, 4 right)
  int id = 0;                     // unique within the session (selection in the dialog)
  int home = 0;                   // uid of the AAF track it came from (to send it back from a deleted new track)
  bool excluded = false;          // removed from the import in the dialog
  bool swapLR = false;            // stereo: left and right channels exchanged on import

  // On a stereo track combined from two mono tracks whose events don't line up (Importer::combineTracks):
  // 1 = this event plays on the left only, 2 = on the right only (written as the take's pan).
  int side = 0;
};

// The video reference of the AAF, placed on its own track in REAPER.
struct VideoClip {
  std::string name;
  std::string originalUri;
  std::string foundPath;
  double pos = 0.0, len = 0.0, srcOffset = 0.0;
  bool manual = false; // chosen in the dialog (the AAF had none): length comes from the file in REAPER
};

// A marker or a region (len > 0) on the timeline.
struct Marker {
  double pos = 0.0, len = 0.0;
  std::string name, comment;
  uint32_t color = 0; // 0xRRGGBB, 0 = default
};

// One audio track of the AAF, or one added in the dialog, with its events and automation.
struct Track {
  std::string name;
  int channels = 1;
  std::vector<Clip> clips;
  bool import = true;
  bool created = false;           // added in the dialog to move events onto; skipped when it stays empty
  int uid = 0;                    // stable id (tracks can be reordered)
  std::string target;             // GUID of an existing REAPER track to put the events on ("" = a new track)
  std::string targetName;         // its name, for the dialog
  uint32_t color = 0;             // 0xRRGGBB, 0 = no color
  double volume = 1.0;            // constant track fader gain from the AAF
  double pan = 0.0;               // -1 left .. +1 right
  std::vector<GainPoint> volEnv;  // track volume automation (absolute time, linear gain)
  std::vector<GainPoint> panEnv;  // track pan automation (absolute time, -1..+1)
  std::string mergedFrom;         // "SFX 1.L + SFX 1.R" when merged
  std::string aafName;            // the name in the AAF (shown under a renamed track); "" for tracks added here
  double panL = -1.0, panR = 1.0; // the pans the halves had (to split the track again)
  std::string group;              // key of the folder it goes into (Session::folders), "" = no folder

  // Returns whether this is one stereo track combined from an .L / .R pair of mono tracks.
  bool isCombined() const { return channels == 2 && !mergedFrom.empty(); }

  // Returns whether the track comes into REAPER: it is on, and a track added in the dialog also holds an event.
  bool isImported() const;
};

// A folder track the import creates. The key stays the same when the user renames the folder, so tracks keep
// pointing at it.
struct Folder {
  std::string key;  // DIALOG, FOLEY, FX, ATMO, MUSIC, OTHER or F1, F2 ... for folders the user added
  std::string name; // shown and written as the folder track's name
  uint32_t color = 0;
  std::string parent; // key of the folder it sits in ("FX A" inside FX), "" = a top-level folder
};

// Everything read from one AAF (or the combined reels of several), as edited in the dialog.
struct Session {
  std::string aafPath;
  std::string name;
  std::string company, product, version;
  double fps = 25.0;
  bool dropFrame = false;
  double start = 0.0; // composition start (s)
  double end = 0.0;   // composition end (s)
  int sampleRate = 48000;
  int bits = 24;
  std::vector<Track> tracks;
  std::vector<Media> media;
  std::vector<VideoClip> video;
  std::vector<Marker> markers;
  std::vector<Folder> folders; // in the order they are written
  std::vector<std::string> warnings;

  // Returns the folder with this key, or nullptr.
  Folder *folder(const std::string &key);
  const Folder *folder(const std::string &key) const;

  // Returns the position of the earliest clip on any track (the composition start if there are none).
  double firstClip() const;

  // Returns the media the import needs: those of the events that are not removed, on tracks that are on.
  std::set<int> usedMedia() const;

  // Return the next free clip id and track uid.
  int nextClipId() const;
  int nextTrackUid() const;
};

// ---- Timecode helpers ----

// Formats seconds as "HH:MM:SS:FF" at the given frame rate.
std::string formatTC(double seconds, double fps);

// Parses typed timecode ("HH:MM:SS:FF", other separators or plain digits) into seconds. False if invalid.
bool parseTC(const std::string &s, double fps, double *seconds);

} // namespace olaaf
