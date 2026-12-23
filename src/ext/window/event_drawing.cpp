// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What is drawn inside an event or a lane: the waveform, the fades and the volume and pan automation.

#include "event_drawing.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "../../core/envelope.h"
#include "../dialog.h"
#include "../round.h"
#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"

namespace olaaf {

// Draws a track's automation over its lane. `mask`: 1 volume, 2 pan. `always` draws the pan line even when the track
// sits in the center (P on that track).
void paintAutomation(State *st, const Gfx &g, const Track &tr, double y, double spp, int mask, bool always) {
  const ImportOptions &opt = *st->opt;
  double top = y + 4, bot = y + kRowH - 5;
  auto volY = [&](double gain) {
    double db = gain > 1e-6 ? 20.0 * std::log10(gain) : -60.0;
    double n = std::max(0.0, std::min(1.0, (db + 60.0) / 72.0));
    return bot - n * (bot - top);
  };
  const COLORREF panC = RGB(0x8E, 0x44, 0xAD); // purple: orange is the DX folder color
  bool hasPan = (mask & 2) && (always || !tr.panEnv.empty() || std::fabs(tr.pan) > 1e-4);
  double px = -1, pv = 0, pp = 0;
  for (double x = kTlx + 1; x <= kTlr - 1; x += 2) {
    double t = st->viewStart + (x - kTlx) * spp;
    double v = volY(st->imp->trackVolumeAt(tr, t, opt));
    double pn = (top + bot) / 2 - envelopeAt(tr.panEnv, t, tr.pan) * (bot - top) / 2;
    if (px >= 0) {
      if (mask & 1) g.line(px, pv, x, v, kBlue);
      if (hasPan) g.line(px, pp, x, pn, panC);
    }
    px = x;
    pv = v;
    pp = pn;
  }

  // Clip automation that stays on the items: a thin line inside each clip.
  if ((mask & 1) && opt.clipGain && !opt.clipGainToTrack)
    for (auto &c : tr.clips) {
      if (c.excluded || c.gainEnv.empty()) continue;
      double x0 = kTlx + (c.pos - st->viewStart) / spp, x1 = kTlx + (c.pos + c.len - st->viewStart) / spp;
      double lx = -1, lv = 0;
      for (double x = std::max(x0, kTlx + 1); x <= std::min(x1, kTlr - 1); x += 2) {
        double t = st->viewStart + (x - kTlx) * spp - c.pos;
        double v = volY(c.gain * envelopeAt(c.gainEnv, t, 1.0));
        if (lx >= 0) g.line(lx, lv, x, v, kInk);
        lx = x;
        lv = v;
      }
    }
}

// Returns the gain of REAPER's fade shapes at t from 0 to 1 (as a fade in).
static double fadeGain(int shape, double t) {
  t = std::max(0.0, std::min(1.0, t));
  switch (shape) {
  case 1: return 1 - (1 - t) * (1 - t);       // fast start
  case 2: return t * t;                       // fast end
  case 3: return 1 - std::pow(1 - t, 4);      // fast start, steep
  case 4: return std::pow(t, 4);              // fast end, steep
  case 5: return (1 - std::cos(kPi * t)) / 2; // slow start and end
  case 6: {                                   // slow start and end, steep
    double u = (1 - std::cos(kPi * t)) / 2;
    return (1 - std::cos(kPi * u)) / 2;
  }
  default: return t; // linear
  }
}

// Draws a fade as REAPER does: the curve, and the part it takes away shaded. a to b is where the fade runs (layout x,
// may lie outside the view); `in` is a fade in.
void paintFade(const Gfx &g, double a, double b, double y0, double y1, int shape, bool in, bool shade, COLORREF shadeC,
               COLORREF lineC, bool shadeBelow) {
  if (b - a < 1.5) return;
  double l = std::max(a, (double)kTlx), r = std::min(b, (double)kTlr);
  if (r <= l) return;
  int n = std::max(8, std::min(96, (int)((r - l) / 2)));
  std::vector<double> curve, area;
  for (int i = 0; i <= n; i++) {
    double x = l + (r - l) * i / n;
    double t = (x - a) / (b - a);
    double gn = in ? fadeGain(shape, t) : fadeGain(shape, 1 - t);
    double y = y1 - (y1 - y0) * gn;
    curve.push_back(g.X(x));
    curve.push_back(g.Y(y));
  }
  if (shade) { // above the curve up to the top edge (or, for the hidden half of a crossfade, below it)
    area = curve;
    double ye = shadeBelow ? y1 : y0;
    area.push_back(g.X(r));
    area.push_back(g.Y(ye));
    area.push_back(g.X(l));
    area.push_back(g.Y(ye));
    olPolyFill(g.dc, area.data(), (int)area.size() / 2, shadeC);
  }
  olPolyline(g.dc, curve.data(), (int)curve.size() / 2, lineC, 0.75 * g.s); // a fine line, as in REAPER
}

// ---- Waveforms ----

// One channel of a file whose waveform is drawn.
struct WaveChannel {
  std::shared_ptr<const PeakOverview> peaks; // nullptr: not read yet, or not a PCM file
  int channel;
};
using WaveLane = std::vector<WaveChannel>; // the channels one lane shows (the highest of them)

// Returns what the lanes of an event show: one lane per channel for mono and stereo (two small waveforms for L + R),
// multichannel events as one combined lane.
static std::vector<WaveLane> waveLanes(const State *st, const Clip &c) {
  std::vector<WaveLane> lanes;
  for (const Source &src : c.sources) {
    if (src.media < 0) continue;
    const auto peaks = st->peaks.overview(src.media);
    if (src.channel > 0) {
      lanes.push_back({{peaks, src.channel - 1}});
      continue;
    }
    if (!peaks) continue;
    if (c.sources.size() == 1 && peaks->channels == 2) { // one stereo file, or one side of it
      if (c.chanMode != 4) lanes.push_back({{peaks, 0}});
      if (c.chanMode != 3) lanes.push_back({{peaks, 1}});
      continue;
    }
    WaveLane all;
    for (int k = 0; k < peaks->channels; k++) all.push_back({peaks, k});
    lanes.push_back(std::move(all));
  }
  if (c.swapLR && lanes.size() == 2) std::swap(lanes[0], lanes[1]); // shown as it will be imported
  for (; lanes.size() > 2; lanes.pop_back()) lanes[0].insert(lanes[0].end(), lanes.back().begin(), lanes.back().end());
  return lanes;
}

// Returns the highest level a lane shows between two source times, -1 when none of its files was read.
static float laneLevel(const WaveLane &lane, double t0, double t1) {
  float level = -1;
  for (const WaveChannel &ch : lane)
    if (ch.peaks) level = std::max(level, ch.peaks->peak(ch.channel, t0, t1));
  return level;
}

// Returns how far the fades turn an event down at a time counted from its start: they shape the waveform too, as in
// REAPER.
static double fadesAt(const Clip &c, double time) {
  double gain = 1.0;
  if (c.fadeIn.len > 0 && time < c.fadeIn.len) gain *= fadeGain(c.fadeIn.shape, time / c.fadeIn.len);
  if (c.fadeOut.len > 0 && c.len - time < c.fadeOut.len)
    gain *= fadeGain(c.fadeOut.shape, (c.len - time) / c.fadeOut.len);
  return gain;
}

// Draws the waveform of one event as soon as the background reader has the file: one column per device pixel.
void paintWave(State *st, const Gfx &g, const Clip &c, double l, double t, double r, double b, double clipX, double spp,
               COLORREF col) {
  if (r - l < 3 || b - t < 4) return;
  const std::vector<WaveLane> lanes = waveLanes(st, c);
  const double top = t + 1, laneH = (b - t - 2) / (double)lanes.size();
  const double step = 1.0 / st->scale, gain = std::max(0.0, c.gain);
  const Brush brush(col);
  for (size_t i = 0; i < lanes.size(); i++) {
    const double laneT = top + laneH * (double)i, mid = top + laneH * ((double)i + 0.5);
    const double half = laneH / 2 - (lanes.size() > 1 ? 0.5 : 0);
    if (i > 0) g.fill(l + 2, laneT, r, laneT + std::max(step, 0.5), mixColor(col, kPanel, 0.6));
    for (double x = l; x < r; x += step) {
      const double time = (x - clipX) * spp, source = c.srcOffset + time;
      const float level = laneLevel(lanes[i], source, source + step * spp);
      if (level < 0) return;
      const double fades = st->opt->fades ? fadesAt(c, time) : 1.0;
      const double height = std::sqrt(std::min(1.0, level * gain * fades)); // square root: quiet passages stay visible
      const double h = std::max(height * half, 0.5 * step);
      g.fill(x, mid - h, x + step, mid + h, brush);
    }
  }
}

} // namespace olaaf
