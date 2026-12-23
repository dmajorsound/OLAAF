// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Listening in the import window: one event or the whole timeline.

#include "playback.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "layout.h"
#include "state.h"
#include "stereo_meter.h"

namespace olaaf {

double playheadTime(const State *st) { return st->playhead < 0 ? st->imp->session().firstClip() : st->playhead; }

// Stops listening; the timeline playhead goes back to where it started, as in REAPER.
void stopPlay(State *st) {
  if ((st->playClip || st->playTL) && st->host && st->host->stopPreview) st->host->stopPreview();
  if (st->playTL) st->playhead = st->playFrom; // back to where it started, as in REAPER
  st->gonio.clear();
  st->corr = 0;
  st->playClip = 0;
  st->playTL = false;
  st->playPos = -1;
  if (st->hwnd && st->hwnd != (HWND)1) KillTimer(st->hwnd, kPlayTimer);
}

// Listen to the timeline from the playhead: every imported event, mixed.
void toggleTimeline(State *st) {
  if (st->playClip || st->playTL) {
    stopPlay(st);
    return;
  }
  if (!st->host || !st->host->playTimeline) return;
  Session &s = st->imp->session();
  ImportOptions &opt = *st->opt;
  std::vector<MixEvent> evs;
  double end = 0;
  for (auto &tr : s.tracks) {
    if (!tr.import) continue;
    if (!st->solo.empty() && !st->solo.count(tr.uid)) continue; // solo
    // The track's level and pan as they come into REAPER, with their automation.
    auto envOf = [](const std::vector<GainPoint> &env) {
      std::shared_ptr<const std::vector<std::pair<double, double>>> out;
      if (env.empty()) return out;
      auto v = std::make_shared<std::vector<std::pair<double, double>>>();
      for (auto &p : env) v->push_back({p.time, p.gain});
      out = v;
      return out;
    };
    auto volEnv = envOf(tr.volEnv), panEnv = envOf(tr.panEnv);
    bool combined = tr.isCombined();
    for (auto &c : tr.clips) {
      if (c.excluded || c.mute) continue;
      bool pair = c.sources.size() == 2;
      for (size_t i = 0; i < c.sources.size() && i < 2; i++) {
        const Source &src = c.sources[i];
        if (src.media < 0) continue;
        const Media &m = s.media[(size_t)src.media];
        if (m.foundPath.empty() || !fileExists(m.foundPath)) continue;
        MixEvent e;
        e.path = m.foundPath;
        e.pos = c.pos;
        e.len = c.len;
        e.offset = c.srcOffset;
        e.gain = opt.clipGain ? std::max(0.0, c.gain) : 1.0;
        if (opt.fades) {
          e.fadeIn = c.fadeIn.len;
          e.fadeOut = c.fadeOut.len;
        }
        e.side = pair ? (int)i + 1 : (c.chanMode == 3 ? 1 : c.chanMode == 4 ? 2 : 0);
        if (pair && c.swapLR) e.side = 3 - e.side;
        if (!pair && c.swapLR) e.side = 3;
        if (combined && !pair && (c.side == 1 || c.side == 2)) e.side = c.side; // one side of a combined track
        if (src.channel > 0 && m.channels > 1) e.chan = src.channel - 1; // one channel of a stereo / multichannel file
        e.vol = tr.volume;
        e.pan = tr.pan;
        e.volEnv = volEnv;
        e.panEnv = panEnv;
        evs.push_back(e);
        end = std::max(end, c.pos + c.len);
      }
    }
  }
  st->playhead = playheadTime(st);
  if (evs.empty() || !st->host->playTimeline(evs, st->playhead, end)) {
    st->tip =
        "Nothing to play here: the audio isn't found, or REAPER can't read it directly (it is converted on import).";
    return;
  }
  st->playTL = true;
  st->playFrom = st->playhead;
  st->playPos = st->playhead;
  SetTimer(st->hwnd, kPlayTimer, 30, NULL);
}

// Puts the playhead somewhere else (see playback.h).
void movePlayhead(State *st, double time) {
  const bool playing = st->playTL;
  if (playing) stopPlay(st);
  st->playhead = time;
  if (playing) toggleTimeline(st);
}

// Solo for one track at a time (see playback.h).
void toggleSolo(State *st, int track) {
  const Session &s = st->imp->session();
  if (track < 0 || track >= (int)s.tracks.size()) return;
  const int uid = s.tracks[(size_t)track].uid;
  const bool on = !st->solo.count(uid);
  st->solo.clear();
  if (on) st->solo.insert(uid);
  movePlayhead(st, st->playhead); // starts the mix again
}

// Listen to the selected event (both files of an L / R pair).
void togglePlay(State *st) {
  if (st->playClip || st->playTL) {
    stopPlay(st);
    return;
  }
  if (st->sel.empty() || !st->host || !st->host->playPreview) return;
  Session &s = st->imp->session();
  Clip *c = st->imp->findClip(*st->sel.begin());
  if (!c) return;
  std::vector<PreviewPart> parts;
  bool pair = c->sources.size() == 2;
  for (size_t i = 0; i < c->sources.size() && i < 2; i++) {
    const Source &src = c->sources[i];
    if (src.media < 0) continue;
    const Media &m = s.media[(size_t)src.media];
    if (m.foundPath.empty() || !fileExists(m.foundPath)) continue;
    PreviewPart p;
    p.path = m.foundPath;
    p.offset = c->srcOffset;
    p.length = c->len;
    p.gain = std::max(0.0, c->gain);
    p.side = pair ? (int)i + 1 : (c->chanMode == 3 ? 1 : c->chanMode == 4 ? 2 : 0);
    if (pair && c->swapLR) p.side = 3 - p.side;
    if (!pair && c->swapLR) p.side = 3;                              // one stereo file, reversed
    if (src.channel > 0 && m.channels > 1) p.chan = src.channel - 1; // one channel of the file, as the AAF says
    parts.push_back(p);
  }
  if (parts.empty()) {
    st->tip = "This event's audio isn't there (or is embedded in the AAF), so it can't be played here.";
    return;
  }
  if (!st->host->playPreview(parts)) {
    st->tip = "REAPER can't play this file directly. It is converted to Broadcast WAV when you import.";
    return;
  }
  st->playClip = c->id;
  st->playPos = 0;
  gonioStart(st, *c); // stereo: the meter opens
  SetTimer(st->hwnd, kPlayTimer, 30, NULL);
}

} // namespace olaaf
