// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Writes the import as REAPER track chunks, and as a whole project: folders, tracks with their automation, and items with
// their fades, gain and files.

#include "importer.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "util.h"

namespace olaaf {

// ---- Text of a project file ----

// Quotes a string for a REAPER project file with a quote character the text does not contain.
static std::string quoted(const std::string &s) {
  if (s.find('"') == std::string::npos) return "\"" + s + "\"";
  if (s.find('\'') == std::string::npos) return "'" + s + "'";
  std::string t = s;
  std::replace(t.begin(), t.end(), '`', '\'');
  return "`" + t + "`";
}

// Formats a number for a REAPER project file, precise enough for sample-accurate positions.
static std::string num(double v) { return strprintf("%.10f", v); }

// Returns the line with a track's color: 0x01000000 ("a color of its own") plus the color in the system's order.
// Nothing without a color.
static std::string colorLine(uint32_t rgb, const ImportOptions &opt) {
  if (!rgb) return "";
  const uint32_t swapped = ((rgb & 0xff) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 0xff);
  const uint32_t native = opt.toNative ? opt.toNative(rgb & 0xffffff) & 0xffffff : swapped;
  return strprintf("PEAKCOL %u\n", 0x1000000u | native);
}

// Returns an envelope block named `type`, or nothing without points.
static std::string envelopeChunk(const char *type, const std::vector<GainPoint> &points) {
  if (points.empty()) return "";
  std::string out = strprintf("<%s\nACT 1 -1\nVIS 1 1 1\nLANEHEIGHT 0 0\nARM 0\nDEFSHAPE 0 -1 -1\n", type);
  for (const GainPoint &p : points) out += "PT " + num(p.time) + " " + num(p.gain) + " 0\n";
  return out + ">\n";
}

// ---- Video ----

// Returns the track with the video reference.
static TrackChunk videoTrack(const Session &s, const ImportOptions &opt) {
  TrackChunk track;
  track.text = "<TRACK\nNAME \"VIDEO\"\nNCHAN 2\n";
  for (const VideoClip &v : s.video) {
    const std::string file = v.foundPath.empty() ? uriToPath(v.originalUri) : v.foundPath;
    double len = v.len;
    if (v.manual || len <= 0) { // unknown here: the AAF's length for now; REAPER sets the file's own later
      len = std::max(1.0, s.end - v.pos);
      track.videoFromFile = true;
    }
    track.text += "<ITEM\nPOSITION " + num(v.pos + opt.tcOffset) + "\nLENGTH " + num(len) + "\nLOOP 0\nNAME " +
                  quoted(v.name.empty() ? baseName(file) : v.name) + "\nSOFFS " + num(v.srcOffset) +
                  "\n<SOURCE VIDEO\nFILE " + quoted(file) + "\n>\n>\n";
  }
  track.text += ">\n";
  return track;
}

// ---- The order of the tracks ----

namespace {

// A track in the order it is written, with the folders that open right before it and how many close after it.
struct Entry {
  const Track *track;
  std::string folder; // the key of the folder it is in, "" = none
  std::vector<std::string> opens;
  int closes;
};

} // namespace

// Returns the folder a track is written into, or nullptr. A track that goes onto an existing REAPER track is in none.
static const Folder *writtenFolder(const Session &s, const ImportOptions &opt, const Track &t) {
  return opt.folders && t.target.empty() ? s.folder(t.group) : nullptr;
}

// Returns the tracks in the order they are written: folder by folder, each with its sub-folders, then the tracks outside
// any folder. A folder without tracks is not written.
static std::vector<Entry> writeOrder(const Session &s, const ImportOptions &opt) {
  std::vector<Entry> order;

  // Adds the tracks right inside a folder. `opens` are the folders that open before the first of them. Returns whether
  // there were any.
  auto addTracks = [&](const Folder &f, std::vector<std::string> opens) {
    const size_t before = order.size();
    for (const Track &t : s.tracks) {
      if (!t.isImported() || writtenFolder(s, opt, t) != &f) continue;
      order.push_back({&t, f.key, opens, 0});
      opens.clear();
    }
    return order.size() > before;
  };
  for (const Folder &f : s.folders) {
    if (!f.parent.empty()) continue;
    bool open = addTracks(f, {f.key});
    for (const Folder &sub : s.folders) {
      if (sub.parent != f.key) continue;
      if (!addTracks(sub, open ? std::vector<std::string>{sub.key} : std::vector<std::string>{f.key, sub.key}))
        continue;
      order.back().closes++;
      open = true;
    }
    if (open) order.back().closes++;
  }
  for (const Track &t : s.tracks)
    if (t.isImported() && !writtenFolder(s, opt, t)) order.push_back({&t, "", {}, 0});
  return order;
}

// Returns the track that opens a folder.
static TrackChunk folderTrack(const Folder &f, const ImportOptions &opt) {
  TrackChunk track;
  track.text = "<TRACK\nNAME " + quoted(f.name) + "\n" + colorLine(f.color, opt) + "ISBUS 1 1\nNCHAN 2\n>\n";
  track.folderDepth = 1;
  track.color = f.color;
  track.folderKey = f.key;
  track.isFolder = true;
  return track;
}

// ---- Items ----

// Returns a file's path as it is written: relative to the project when it lies inside its folder and that is asked for.
static std::string writtenPath(const std::string &path, const ImportOptions &opt) {
  if (opt.relativeTo.empty()) return path;
  std::string base = opt.relativeTo;
  if (base.back() != '/' && base.back() != '\\') base += "/";
  return path.compare(0, base.size(), base) == 0 ? path.substr(base.size()) : path;
}

// Returns an event as a REAPER item. With `gainOnItem` it carries its clip gain and the automation of it; otherwise that
// is folded into the track's envelope.
static std::string itemChunk(const Track &t, const Clip &c, const ImportOptions &opt, bool gainOnItem) {
  const Fade none, &in = opt.fades ? c.fadeIn : none, &out = opt.fades ? c.fadeOut : none;

  // An event of one side of a combined stereo track is panned hard to its side.
  const bool oneSide = t.isCombined() && c.sources.size() == 1;
  const double pan = !oneSide ? 0.0 : c.side == 1 ? -1.0 : c.side == 2 ? 1.0 : 0.0;
  const std::string file = writtenPath(c.outPath, opt);

  std::string item = "<ITEM\nPOSITION " + num(c.pos + opt.tcOffset) + "\nLENGTH " + num(c.len) + "\nLOOP 0\n";
  item += strprintf("FADEIN %d ", in.shape) + num(in.len) + " 0\n";
  item += strprintf("FADEOUT %d ", out.shape) + num(out.len) + " 0\n";
  if (c.mute) item += "MUTE 1 0\n";
  item += "NAME " + quoted(c.name) + "\n";
  item += "VOLPAN " + num(gainOnItem ? c.gain : 1.0) + " " + num(pan) + " 1 -1\n";
  item += "SOFFS " + num(c.srcOffset) + "\n";
  if (c.chanMode) item += strprintf("CHANMODE %d\n", c.chanMode);
  item += lower(fileExt(file)) == "mxf" ? "<SOURCE VIDEO\n" : "<SOURCE WAVE\n";
  item += "FILE " + quoted(file) + "\n>\n";

  // Clip gain automation becomes the take volume envelope (times from the item start, linear amplitude).
  if (gainOnItem) item += envelopeChunk("VOLENV", c.gainEnv);
  return item + ">\n";
}

// ---- Tracks ----

// Returns an envelope moved to its place in the project, with every value times `factor`.
static std::vector<GainPoint> moved(std::vector<GainPoint> points, double offset, double factor) {
  for (GainPoint &p : points) {
    p.time += offset;
    p.gain *= factor;
  }
  return points;
}

// Adds what an existing REAPER track needs besides the items: the envelopes and the time range they replace there.
static void addOverwrite(TrackChunk &chunk, const Track &t, double offset) {
  double start = offset, end = offset;
  bool first = true;
  for (const Clip &c : t.clips) {
    if (c.excluded) continue;
    start = first ? c.pos + offset : std::min(start, c.pos + offset);
    end = first ? c.pos + c.len + offset : std::max(end, c.pos + c.len + offset);
    first = false;
  }
  for (const std::vector<GainPoint> *env : {&chunk.volEnv, &chunk.panEnv})
    for (const GainPoint &p : *env) {
      start = std::min(start, p.time);
      end = std::max(end, p.time);
    }
  chunk.rangeStart = start;
  chunk.rangeEnd = end;
}

// Returns one track with its automation and items. `closes` is the number of folders that end with it.
static TrackChunk audioTrack(const Importer &imp, const Track &t, const ImportOptions &opt, int closes) {
  TrackChunk track;
  track.folderDepth = -closes;
  track.color = imp.trackColor(t, opt);
  track.targetGuid = t.target;

  // A track put on an existing REAPER track keeps that track's envelopes, unless they are overwritten. Clip gain that
  // was to be folded into them then stays on the items. REAPER pan envelopes run the other way round: +1 = left.
  const bool ownEnvelopes = t.target.empty() || opt.overwriteEnvelopes;
  const bool gainOnItems = opt.clipGain && (!opt.clipGainToTrack || !ownEnvelopes);
  std::vector<GainPoint> vol = moved(imp.trackVolumeEnvelope(t, opt), opt.tcOffset, 1);
  std::vector<GainPoint> pan = moved(t.panEnv, opt.tcOffset, -1);
  const std::string volChunk = envelopeChunk("VOLENV2", vol), panChunk = envelopeChunk("PANENV2", pan);

  track.text = "<TRACK\nNAME " + quoted(t.name) + "\n" + colorLine(track.color, opt);
  track.text += "VOLPAN " + num(t.volume) + " " + num(t.pan) + " -1 -1 1\n";
  if (closes) track.text += strprintf("ISBUS 2 -%d\n", closes); // -2: a sub-folder and the folder around it
  track.text += strprintf("NCHAN %d\n", std::max(2, (t.channels + 1) / 2 * 2));
  track.text += volChunk + panChunk;
  for (const Clip &c : t.clips) {
    if (c.excluded) continue;
    track.items.push_back(itemChunk(t, c, opt, gainOnItems));
    track.text += track.items.back();
  }
  track.text += ">\n";

  if (!t.target.empty() && opt.overwriteEnvelopes) {
    track.volEnv = std::move(vol);
    track.panEnv = std::move(pan);
    track.volEnvChunk = volChunk;
    track.panEnvChunk = panChunk;
    addOverwrite(track, t, opt.tcOffset);
  }
  return track;
}

// Writes the REAPER track chunks of the import: the video track on top, then the folders with their tracks (each folder
// opened right before its first track and closed after its last), then the tracks outside any folder.
std::vector<TrackChunk> Importer::trackChunks(const ImportOptions &opt) const {
  std::vector<TrackChunk> out;
  if (opt.video && !s_.video.empty()) out.push_back(videoTrack(s_, opt));
  for (const Entry &e : writeOrder(s_, opt)) {
    for (const std::string &key : e.opens) out.push_back(folderTrack(*s_.folder(key), opt));
    TrackChunk track = audioTrack(*this, *e.track, opt, e.closes);
    track.folderKey = e.folder;
    out.push_back(std::move(track));
  }
  return out;
}

// Writes a complete REAPER project with the sample rate, the markers and all tracks, for the command line tool and
// REAPER's project import.
std::string Importer::projectRpp(const ImportOptions &opt) const {
  std::string r = "<REAPER_PROJECT 0.1 \"7.0/OLAAF\" 0\n";
  r += strprintf("SAMPLERATE %d 0 0\n", s_.sampleRate);
  if (opt.markers) {
    int n = 1;
    for (auto &m : s_.markers)
      r += strprintf("MARKER %d %s %s 0\n", n++, num(m.pos + opt.tcOffset).c_str(),
                     quoted(m.name.empty() ? m.comment : m.name).c_str());
  }
  for (auto &c : trackChunks(opt)) r += c.text; // (a new project: there are no existing tracks to match)
  r += ">\n";
  return r;
}

} // namespace olaaf
