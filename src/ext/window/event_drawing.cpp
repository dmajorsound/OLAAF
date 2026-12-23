// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What is drawn inside an event or a lane: the waveform, the fades and the volume and pan automation.

#include "event_drawing.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "../dialog.h"
#include "../round.h"
#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"

namespace olaaf {

// Returns the value of an automation line at time t, in a straight line between its points; `def` without points.
// Used for the volume (dB scale, -60 to +12) and pan lines drawn over a lane, as they would be imported.
static double lerpEnv(const std::vector<GainPoint> &env, double t, double def) {
  if (env.empty()) return def;
  if (t <= env.front().time) return env.front().gain;
  if (t >= env.back().time) return env.back().gain;
  for (size_t i = 1; i < env.size(); i++)
    if (t <= env[i].time) {
      double a = env[i - 1].time, b = env[i].time;
      double f = b > a ? (t - a) / (b - a) : 1.0;
      return env[i - 1].gain + (env[i].gain - env[i - 1].gain) * f;
    }
  return def;
}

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
    double pn = (top + bot) / 2 - lerpEnv(tr.panEnv, t, tr.pan) * (bot - top) / 2;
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
        double v = volY(c.gain * lerpEnv(c.gainEnv, t, 1.0));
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

// The waveform of one event: one lane per channel for mono and stereo (two small waveforms for
// L+R), multichannel events as one combined lane. Drawn as soon as the background reader has the file.
void paintWave(State *st, const Gfx &g, const Clip &c, double l, double t, double r, double b, double clipX, double spp,
               COLORREF col) {
  if (r - l < 3 || b - t < 4) return;
  struct Lane {
    int media, chan;
  };
  std::vector<std::vector<Lane>> lanes; // each lane: the channels it shows (max of them)
  for (auto &src : c.sources) {
    if (src.media < 0) continue;
    if (src.channel > 0) {
      lanes.push_back({{src.media, src.channel - 1}});
    } else {
      int n = st->peaks.channels(src.media);
      if (n <= 0) continue;
      if (c.sources.size() == 1 && n == 2) {
        if (c.chanMode == 3) lanes.push_back({{src.media, 0}});
        else if (c.chanMode == 4) lanes.push_back({{src.media, 1}});
        else {
          lanes.push_back({{src.media, 0}});
          lanes.push_back({{src.media, 1}});
        }
      } else {
        std::vector<Lane> all;
        for (int k = 0; k < n; k++) all.push_back({src.media, k});
        lanes.push_back(all);
      }
    }
  }
  if (c.swapLR && lanes.size() == 2) std::swap(lanes[0], lanes[1]); // shown as it will be imported
  if (lanes.size() > 2) {                                           // multichannel: one combined lane
    std::vector<Lane> all;
    for (auto &ln : lanes) all.insert(all.end(), ln.begin(), ln.end());
    lanes.assign(1, all);
  }
  if (lanes.empty()) return;
  double top = t + 1, laneH = (b - t - 2) / lanes.size();
  double gain = std::max(0.0, c.gain);
  double step = 1.0 / st->scale; // one device pixel
  for (size_t i = 0; i < lanes.size(); i++) {
    double mid = top + laneH * (i + 0.5), half = laneH / 2 - (lanes.size() > 1 ? 0.5 : 0);
    if (lanes.size() > 1 && i > 0)
      g.fill(l + 2, top + laneH * i, r, top + laneH * i + std::max(step, 0.5), mixColor(col, kPanel, 0.6));
    for (double x = l; x < r; x += step) {
      double s0 = c.srcOffset + (x - clipX) * spp, s1 = s0 + step * spp;
      float pk = -1;
      for (auto &ln : lanes[i]) pk = std::max(pk, st->peaks.peak(ln.media, ln.chan, s0, s1));
      if (pk < 0) return; // not read yet (or not a PCM file)
      double fg = 1.0;    // the fades shape the waveform too, as in REAPER
      if (st->opt->fades) {
        double tc = (x - clipX) * spp;
        if (c.fadeIn.len > 0 && tc < c.fadeIn.len) fg *= fadeGain(c.fadeIn.shape, tc / c.fadeIn.len);
        if (c.fadeOut.len > 0 && c.len - tc < c.fadeOut.len)
          fg *= fadeGain(c.fadeOut.shape, (c.len - tc) / c.fadeOut.len);
      }
      double a = std::sqrt(std::min(1.0, pk * gain * fg)); // square root: quiet passages stay visible
      double h = std::max(a * half, 0.5 * step);
      g.fill(x, mid - h, x + step, mid + h, col);
    }
  }
}

} // namespace olaaf
