// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The questions the session model answers itself (model.h), and the timecode conversions.

#include "model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "util.h"

namespace olaaf {

// Only the extension is looked at, not the content.
MediaKind mediaKindOf(const std::string &path) {
  const std::string ext = lower(fileExt(path));
  if (ext == "wav" || ext == "bwf" || ext == "wave") return MediaKind::Wav;
  if (ext == "aif" || ext == "aiff" || ext == "aifc") return MediaKind::Aiff;
  if (ext == "mxf") return MediaKind::Mxf;
  return MediaKind::Unknown;
}

bool Track::isImported() const {
  if (!import) return false;
  return !created || std::any_of(clips.begin(), clips.end(), [](const Clip &c) { return !c.excluded; });
}

const Folder *Session::folder(const std::string &key) const {
  for (const Folder &f : folders)
    if (f.key == key) return &f;
  return nullptr;
}

Folder *Session::folder(const std::string &key) {
  return const_cast<Folder *>(static_cast<const Session *>(this)->folder(key));
}

// Returns the position of the earliest clip on any track, or the composition start when there are no clips.
double Session::firstClip() const {
  double f = 0;
  bool any = false;
  for (auto &t : tracks)
    for (auto &c : t.clips)
      if (!any || c.pos < f) {
        f = c.pos;
        any = true;
      }
  return any ? f : start;
}

std::set<int> Session::usedMedia() const {
  std::set<int> used;
  for (const Track &t : tracks) {
    if (!t.import) continue;
    for (const Clip &c : t.clips) {
      if (c.excluded) continue;
      for (const Source &src : c.sources)
        if (src.media >= 0) used.insert(src.media);
    }
  }
  return used;
}

int Session::nextClipId() const {
  int last = 0;
  for (const Track &t : tracks)
    for (const Clip &c : t.clips) last = std::max(last, c.id);
  return last + 1;
}

// One more than the highest uid in use.
int Session::nextTrackUid() const {
  int last = 0;
  for (const Track &t : tracks) last = std::max(last, t.uid);
  return last + 1;
}

// ---- Timecode ----

// Formats seconds as timecode "HH:MM:SS:FF" (with a leading "-" for negative times). A tiny epsilon keeps exact frame
// positions from rounding down to the previous frame.
std::string formatTC(double seconds, double fps) {
  bool neg = seconds < 0;
  if (neg) seconds = -seconds;
  int ifps = (int)std::lround(fps);
  long long frames = (long long)std::floor(seconds * fps + 1e-6);
  int ff = (int)(frames % ifps);
  long long tot = frames / ifps;
  return strprintf("%s%02lld:%02lld:%02lld:%02d", neg ? "-" : "", tot / 3600, (tot / 60) % 60, tot % 60, ff);
}

// Parses typed timecode into seconds. It accepts "10:00:00:00", "10;00;00;00", "10.00.00.00" and plain digits
// ("10000000", or "1000" = 00:00:10:00). Fields are filled from the right (frames, seconds, minutes, hours) like a
// timecode keypad. Returns false for anything that is not a valid timecode at this frame rate.
bool parseTC(const std::string &s, double fps, double *seconds) {
  // Remove spaces and an optional sign first.
  std::string t;
  for (char c : s)
    if (c != ' ' && c != '\t') t += c;
  bool neg = !t.empty() && t[0] == '-';
  if (!t.empty() && (t[0] == '-' || t[0] == '+')) t.erase(0, 1);
  if (t.empty()) return false;

  // Split into digit groups at ":", ";" or ".".
  std::vector<std::string> groups(1);
  for (char c : t) {
    if (c >= '0' && c <= '9') groups.back() += c;
    else if (c == ':' || c == ';' || c == '.') groups.emplace_back();
    else return false;
  }
  int v[4] = {0, 0, 0, 0}; // frames, seconds, minutes, hours

  // Plain digits: pad to eight on the left and read them as HHMMSSFF. Separated groups: the last group is the frames.
  if (groups.size() == 1) {
    std::string d = groups[0];
    if (d.size() > 8) return false;
    d = std::string(8 - d.size(), '0') + d;
    for (int i = 0; i < 4; i++) v[3 - i] = atoi(d.substr((size_t)i * 2, 2).c_str());
  } else {
    if (groups.size() > 4) return false;
    for (size_t i = 0; i < groups.size(); i++) {
      const std::string &g = groups[groups.size() - 1 - i];
      if (g.size() > 3) return false;
      v[i] = g.empty() ? 0 : atoi(g.c_str());
    }
  }

  // Reject seconds or minutes above 59 and frame numbers the frame rate does not have.
  if (v[1] > 59 || v[2] > 59 || v[0] >= (int)std::ceil(fps)) return false;
  double sec = v[3] * 3600.0 + v[2] * 60.0 + v[1] + v[0] / fps;
  *seconds = neg ? -sec : sec;
  return true;
}

} // namespace olaaf
