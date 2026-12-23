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

// Finds out once per media file whether it is there: many events can use the same file.
class PlayableMedia {
public:
  explicit PlayableMedia(const Session &s) : s_(s), known_(s.media.size(), Unknown) {}

  // Returns the media with this number when its file is there, else nullptr.
  const Media *find(int index) {
    if (index < 0) return nullptr;
    const Media &m = s_.media[(size_t)index];
    Known &known = known_[(size_t)index];
    if (known == Unknown) known = !m.foundPath.empty() && fileExists(m.foundPath) ? There : Missing;
    return known == There ? &m : nullptr;
  }

private:
  enum Known : unsigned char { Unknown, There, Missing };
  const Session &s_;
  std::vector<Known> known_;
};

// Returns what to play of one event: one part per file, so both files of an L / R pair.
static std::vector<PreviewPart> eventParts(const Clip &c, PlayableMedia &media) {
  std::vector<PreviewPart> parts;
  const bool pair = c.sources.size() == 2;
  for (size_t i = 0; i < c.sources.size() && i < 2; i++) {
    const Source &src = c.sources[i];
    const Media *m = media.find(src.media);
    if (!m) continue;
    PreviewPart p;
    p.path = m->foundPath;
    p.offset = c.srcOffset;
    p.length = c.len;
    p.gain = std::max(0.0, c.gain);
    if (pair) p.side = (i == 0) != c.swapLR ? 1 : 2;
    else if (c.swapLR) p.side = 3; // one stereo file, reversed
    else p.side = c.chanMode == 3 ? 1 : c.chanMode == 4 ? 2 : 0;
    if (src.channel > 0 && m->channels > 1) p.chan = src.channel - 1; // one channel of the file, as the AAF says
    parts.push_back(std::move(p));
  }
  return parts;
}

// Returns every event the import brings along, with its track's level and pan as they come into REAPER. A track on
// solo silences the others.
static std::vector<MixEvent> timelineEvents(const State *st) {
  const Session &s = st->imp->session();
  const ImportOptions &opt = *st->opt;
  PlayableMedia media(s);
  std::vector<MixEvent> events;
  auto shared = [](const Envelope &env) { return env.empty() ? nullptr : std::make_shared<const Envelope>(env); };
  for (const Track &t : s.tracks) {
    if (!t.import || (!st->solo.empty() && !st->solo.count(t.uid))) continue;
    MixEvent onTrack;
    onTrack.vol = t.volume;
    onTrack.pan = t.pan;
    onTrack.volEnv = shared(t.volEnv);
    onTrack.panEnv = shared(t.panEnv);
    for (const Clip &c : t.clips) {
      if (c.excluded || c.mute) continue;
      for (PreviewPart &part : eventParts(c, media)) {
        MixEvent e = onTrack;
        e.path = std::move(part.path);
        e.pos = c.pos;
        e.len = part.length;
        e.offset = part.offset;
        e.gain = opt.clipGain ? part.gain : 1.0;
        if (opt.fades) {
          e.fadeIn = c.fadeIn.len;
          e.fadeOut = c.fadeOut.len;
        }
        // An event that plays on one side of a combined track only.
        const bool oneSide = t.isCombined() && c.sources.size() != 2 && (c.side == 1 || c.side == 2);
        e.side = oneSide ? c.side : part.side;
        e.chan = part.chan;
        events.push_back(std::move(e));
      }
    }
  }
  return events;
}

// Listen to the timeline from the playhead: every imported event, mixed.
void toggleTimeline(State *st) {
  if (st->playClip || st->playTL) {
    stopPlay(st);
    return;
  }
  if (!st->host || !st->host->playTimeline) return;
  const std::vector<MixEvent> events = timelineEvents(st);
  double end = 0;
  for (const MixEvent &e : events) end = std::max(end, e.pos + e.len);
  st->playhead = playheadTime(st);
  if (events.empty() || !st->host->playTimeline(events, st->playhead, end)) {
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
  const Clip *c = st->imp->findClip(*st->sel.begin());
  if (!c) return;
  PlayableMedia media(st->imp->session());
  const std::vector<PreviewPart> parts = eventParts(*c, media);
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
