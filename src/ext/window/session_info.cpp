// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Questions about the import that painting and input both ask: the reels (AAF tabs) and where they land, the media that
// are there, the number of tracks, and the texts for gains, frame rates and paths.

#include "session_info.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "../../core/reels.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "colors.h"
#include "state.h"

namespace olaaf {

// Returns the reels that have a tab; a closed first tab stays loaded but is not shown or imported.
std::vector<int> shownReels(const State *st) {
  std::vector<int> v;
  for (int i = 0; i < reelCount(st); i++)
    if (!reelHidden(st, i)) v.push_back(i);
  return v;
}

// Returns reel i's importer and options; the shown reel's are the window's own.
bool reelAt(const State *st, int i, Importer **imp, ImportOptions **opt) {
  if (i == st->reel) {
    *imp = st->imp;
    *opt = st->opt;
    return true;
  }
  return st->host && st->host->reelAt && st->host->reelAt(i, imp, opt);
}

// Returns where reel i lands in REAPER, from its first event to its end. For the shown reel the offset being typed
// counts.
static bool reelSpan(const State *st, int i, double *a, double *b) {
  Importer *imp;
  ImportOptions *opt;
  if (!reelAt(st, i, &imp, &opt)) return false;
  const Session &s = imp->session();
  double off = i == st->reel ? tcOffset(st) : opt->tcOffset;
  *a = s.firstClip() + off;
  *b = std::max(s.end, s.firstClip()) + off;
  return true;
}

// Returns the first other reel that reel i lands on top of in REAPER, or -1.
int reelOverlaps(const State *st, int i) {
  double a0, a1, b0, b1;
  if (!reelSpan(st, i, &a0, &a1)) return -1;
  for (int k = 0; k < reelCount(st); k++)
    if (k != i && !reelHidden(st, k) && reelSpan(st, k, &b0, &b1) && reelsOverlap(a0, a1, b0, b1)) return k;
  return -1;
}

// Returns the time from the first event's start to the last event's end, at least one second long; an AAF without
// events gives its first minute.
void sessionRange(const Session &s, double *a, double *b) {
  bool any = false;
  *a = s.start;
  *b = s.start + 60;
  for (auto &t : s.tracks)
    for (auto &c : t.clips) {
      if (!any || c.pos < *a) *a = c.pos;
      if (!any || c.pos + c.len > *b) *b = c.pos + c.len;
      any = true;
    }
  if (*b - *a < 1) *b = *a + 1;
}

// Formats a gain as dB with one decimal, "0 dB" or "-inf dB".
std::string dbText(double gain) {
  if (gain <= 0.0) return "-inf dB";
  double db = 20.0 * std::log10(gain);
  if (std::fabs(db) < 0.05) return "0 dB";
  return strprintf("%+.1f dB", db);
}

// Formats the AAF's frame rate, such as "25 fps" or "29.97 fps DF".
std::string fpsText(const Session &s) {
  if (std::fabs(s.fps - std::round(s.fps)) < 0.001)
    return strprintf("%d fps%s", (int)std::lround(s.fps), s.dropFrame ? " DF" : "");
  return strprintf("%.3g fps%s", s.fps, s.dropFrame ? " DF" : "");
}

// Shortens a path for display: the home folder as "~" (macOS and Linux), and cut at the front with an ellipsis when
// it is longer than maxLen bytes.
std::string shortPath(std::string p, size_t maxLen) {
#ifndef _WIN32
  if (const char *home = getenv("HOME")) {
    std::string h = home;
    if (!h.empty() && p.compare(0, h.size(), h) == 0) p = "~" + p.substr(h.size());
  }
#endif
  if (p.size() <= maxLen) return p;
  size_t cut = p.size() - (maxLen - 1);
  while (cut < p.size() && ((unsigned char)p[cut] & 0xC0) == 0x80) cut++; // keep UTF-8 characters whole
  return "\xe2\x80\xa6" + p.substr(cut);
}

// Returns at most the first n bytes of s, without splitting a UTF-8 character.
std::string utf8Head(const std::string &s, size_t n) {
  if (n >= s.size()) return s;
  while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
  return s.substr(0, n);
}

// Returns true when the AAF's frame rate differs from the REAPER project's (drop frame counts at 29.97). Unknown
// rates never differ. `projFps` receives the project's rate.
bool fpsMismatch(State *st, double *projFps) {
  if (!st->host || !st->host->projectFps) return false;
  const Session &s = st->imp->session();
  bool drop = false;
  double pf = st->host->projectFps(&drop);
  if (projFps) *projFps = pf;
  if (pf <= 0 || s.fps <= 0) return false;
  return std::fabs(pf - s.fps) > 0.01 || (drop != s.dropFrame && std::fabs(s.fps - 29.97) < 0.02);
}

// Returns true when the AAF's sample rate differs from the one the REAPER project runs at. `projSr` receives the
// project's rate.
bool srMismatch(State *st, double *projSr) {
  if (!st->host || !st->host->projectSrate) return false;
  double pr = st->host->projectSrate();
  if (projSr) *projSr = pr;
  const Session &s = st->imp->session();
  return pr > 0 && s.sampleRate > 0 && std::fabs(pr - s.sampleRate) > 1;
}

// Formats a frame rate as a number: whole rates without decimals.
std::string fpsShort(double f) {
  if (std::fabs(f - std::lround(f)) < 0.001) return strprintf("%d", (int)std::lround(f));
  return strprintf("%.3f", f);
}

// Is a media file there? Asked for every file on every repaint, so the answers are kept for two seconds
// (a drive that was just plugged in still shows up) and until the session or a path changes (mediaRev).
bool mediaThere(State *st, int mi) {
  const Session &s = st->imp->session();
  long long now =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
          .count();
  if (st->exImp != st->imp || st->exRev != st->mediaRev || st->ex.size() != s.media.size() || now - st->exTick > 2000) {
    st->ex.assign(s.media.size(), 0);
    for (size_t i = 0; i < s.media.size(); i++)
      st->ex[i] = s.media[i].kind == MediaKind::Embedded || fileExists(s.media[i].foundPath);
    st->exImp = st->imp;
    st->exRev = st->mediaRev;
    st->exTick = now;
  }
  return mi >= 0 && mi < (int)st->ex.size() && st->ex[(size_t)mi];
}

// Returns the media the import needs: those of the events that go along.
static std::set<int> usedMedia(State *st) {
  std::set<int> used;
  for (auto &tr : st->imp->session().tracks)
    if (tr.import)
      for (auto &c : tr.clips)
        if (!c.excluded)
          for (auto &src : c.sources)
            if (src.media >= 0) used.insert(src.media);
  return used;
}

// Counts the media the import needs and how many of them are there.
void mediaCount(State *st, int *ok, int *total) {
  *ok = *total = 0;
  for (int mi : usedMedia(st)) {
    (*total)++;
    if (mediaThere(st, mi)) (*ok)++;
  }
}

// Returns the color a track is drawn in: its own, that of its folder, or a plain blue.
COLORREF trackColorRef(State *st, const Track &t) {
  const uint32_t color = st->imp->trackColor(t, *st->opt);
  return color ? rgbToRef(color) : RGB(0x7f, 0x9c, 0xd8);
}

// Counts the shown AAF's tracks that come into REAPER: tracks from the AAF that are on, and added tracks that hold an
// event.
int tracksToImport(State *st) {
  int ntr = 0;
  for (auto &tr : st->imp->session().tracks) {
    if (!tr.import) continue;
    bool any = !tr.created;
    for (auto &c : tr.clips) any = any || !c.excluded;
    ntr += any;
  }
  return ntr;
}

// All open AAFs together: tracks with the same name (and the same "put on" target) share one REAPER
// track, so they count once. `tip` lists the AAFs.
int totalTracks(State *st, std::string *tip) {
  std::set<std::string> keys;
  std::string list;
  for (int i : shownReels(st)) {
    Importer *ri;
    ImportOptions *ro;
    if (!reelAt(st, i, &ri, &ro)) continue;
    int own = 0;
    for (auto &tr : ri->session().tracks) {
      if (!tr.import) continue;
      bool any = !tr.created;
      for (auto &c : tr.clips) any = any || !c.excluded;
      if (!any) continue;
      own++;
      std::string k = lower(tr.name);
      while (!k.empty() && k.back() == ' ') k.pop_back();
      if (!ro->reelsShareTracks) k += strprintf("|reel%d", i); // every AAF its own tracks
      keys.insert(k + "|" + tr.target);
    }
    list += (list.empty() ? "" : ", ") + reelLabel(ri->session(), i) + strprintf(": %d", own);
  }
  if (tip)
    *tip = strprintf("%d tracks in REAPER from all AAFs (%s). %s", (int)keys.size(), list.c_str(),
                     st->opt->reelsShareTracks ? "Tracks with the same name share one track."
                                               : "Every AAF gets its own tracks.");
  return (int)keys.size();
}

// Returns the media the import needs that are not there; embedded audio is always there.
std::vector<int> missingMedia(State *st) {
  std::vector<int> out;
  for (int mi : usedMedia(st))
    if (!mediaThere(st, mi)) out.push_back(mi);
  return out;
}

} // namespace olaaf
