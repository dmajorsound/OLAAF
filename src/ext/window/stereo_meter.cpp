// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The stereo meter: a goniometer and the correlation of the stereo event that is selected or playing.

#include "stereo_meter.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// True for a stereo event: an L / R pair of files, or one stereo file used whole.
bool clipIsStereo(State *st, const Clip &c) {
  const Session &s = st->imp->session();
  if (c.sources.size() == 2) return true;
  if (c.sources.size() == 1 && c.sources[0].channel == 0 && c.sources[0].media >= 0)
    return s.media[(size_t)c.sources[0].media].channels == 2;
  return false;
}

// Opens the files of a stereo event for the meter.
void gonioStart(State *st, const Clip &c) {
  const Session &s = st->imp->session();
  st->rdL.close();
  st->rdR.close();
  st->gonio.clear();
  st->corr = 0;
  if (!clipIsStereo(st, c)) return;
  const Media &a = s.media[(size_t)c.sources[0].media];
  if (c.sources.size() == 2 && c.sources[1].media >= 0) {
    const Media &b = s.media[(size_t)c.sources[1].media];
    if (!st->rdL.open(a.foundPath) || !st->rdR.open(b.foundPath)) return;
    st->rdChL = std::max(0, c.sources[0].channel - 1);
    st->rdChR = std::max(0, c.sources[1].channel - 1);
  } else {
    if (!st->rdL.open(a.foundPath) || !st->rdR.open(a.foundPath)) return;
    st->rdChL = 0;
    st->rdChR = 1;
  }
  st->rdSwap = c.swapLR;
  st->rdOffset = c.srcOffset;
}

// Reads the stretch just played: the correlation (smoothed) and the points for the goniometer.
void gonioUpdate(State *st) {
  if (!st->rdL.isOpen() || !st->rdR.isOpen() || st->playPos < 0) return;
  const int n = 2048;
  double t = st->rdOffset + st->playPos - (double)n / std::max(1, st->rdL.rate());
  static std::vector<float> l, r;
  st->rdL.read(t, st->rdChL, n, l);
  st->rdR.read(t, st->rdChR, n, r);
  if (st->rdSwap) std::swap(l, r); // shown as it will be imported
  double lr = 0, ll = 0, rr = 0;
  for (int i = 0; i < n; i++) {
    lr += (double)l[(size_t)i] * r[(size_t)i];
    ll += (double)l[(size_t)i] * l[(size_t)i];
    rr += (double)r[(size_t)i] * r[(size_t)i];
  }
  if (ll > 1e-9 && rr > 1e-9) {
    double c = lr / std::sqrt(ll * rr);
    st->corr = st->corr * 0.7 + c * 0.3; // a little smoothing, like a meter
  }
  st->gonio.clear();
  for (int i = 0; i < n; i += 4) st->gonio.push_back({l[(size_t)i], r[(size_t)i]});
}

// True when a stereo event is selected, so the meter can show.
static bool selectionStereo(State *st) {
  for (int id : st->sel)
    if (Clip *k = st->imp->findClip(id))
      if (clipIsStereo(st, *k)) return true;
  return false;
}

// Draws the stereo meter panel: the goniometer and the correlation of the stereo event that plays.
void paintGonio(State *st, const Gfx &g) {
  if (!st->gonioOpen || !selectionStereo(st)) return;
  double w = 248, h = 330;
  double l = kR - w - 14, t = kLB - h - 10;
  g.rfill(l - 1, t + 2, l + w + 3, t + h + 6, 14, mixColor(kFace, RGB(0, 0, 0), olaaf::darkTheme() ? 0.35 : 0.10));
  g.rbox(l, t, l + w, t + h, 14, kLine, kPop);
  addHit(st, l, t, l + w, t + h, H_GONIO_BG, 0,
         "Goniometer and correlation of the event that plays. Up = mono, sideways = wide, a flat line or red = "
         "one channel inverted.");
  g.text(st->fBold, kInk, "Stereo", l + 16, t + 10, l + w - 40, t + 32, DT_LEFT);
  button(st, g, l + w - 36, t + 9, l + w - 12, t + 33, "\xc3\x97", H_GONIO_CLOSE, 0, "Close the stereo meter.");

  // Goniometer: a diamond, M up, S sideways, L and R on the diagonals.
  double cx = l + w / 2, cy = t + 40 + 92, rad = 84;
  COLORREF grid = mixColor(kPop, kInk, 0.15);
  g.line(cx, cy - rad, cx + rad, cy, grid);
  g.line(cx + rad, cy, cx, cy + rad, grid);
  g.line(cx, cy + rad, cx - rad, cy, grid);
  g.line(cx - rad, cy, cx, cy - rad, grid);
  g.line(cx, cy - rad, cx, cy + rad, grid);
  g.line(cx - rad, cy, cx + rad, cy, grid);
  g.line(cx - rad / 2, cy - rad / 2, cx + rad / 2, cy + rad / 2, grid);
  g.line(cx + rad / 2, cy - rad / 2, cx - rad / 2, cy + rad / 2, grid);
  g.text(st->fSmall, kMute, "M", cx - 10, cy - rad - 18, cx + 10, cy - rad - 2, DT_CENTER);
  g.text(st->fSmall, kMute, "L", cx - rad / 2 - 22, cy - rad / 2 - 18, cx - rad / 2 - 4, cy - rad / 2 - 2, DT_CENTER);
  g.text(st->fSmall, kMute, "R", cx + rad / 2 + 4, cy - rad / 2 - 18, cx + rad / 2 + 22, cy - rad / 2 - 2, DT_CENTER);
  g.text(st->fSmall, kMute, "\xe2\x88\x92S", cx - rad - 22, cy - 8, cx - rad - 2, cy + 8, DT_CENTER);
  g.text(st->fSmall, kMute, "+S", cx + rad + 2, cy - 8, cx + rad + 22, cy + 8, DT_CENTER);

  // Points: scaled so a loud signal fills the diamond.
  float pk = 0.05f;
  for (auto &p : st->gonio) pk = std::max(pk, std::max(std::fabs(p.first), std::fabs(p.second)));
  double k = rad / (pk * 1.414);
  double dot = 1.6 / g.s;
  for (auto &p : st->gonio) {
    double m = (p.first + p.second) * 0.7071, sd = (p.second - p.first) * 0.7071;
    double x = cx + sd * k, y = cy - m * k;
    if (std::fabs(x - cx) + std::fabs(y - cy) > rad) continue;
    g.fill(x - dot, y - dot, x + dot, y + dot, kBlue);
  }

  // Correlation meter: -1 ... 0 ... +1.
  double by = cy + rad + 26, bl = l + 20, br = l + w - 20;
  g.text(st->fSmall, kMute, "Correlation", bl, by - 2, bl + 120, by + 14, DT_LEFT);
  double c = std::max(-1.0, std::min(1.0, st->corr));
  COLORREF cc = c < 0 ? kRed : c < 0.3 ? kWarn : theme().green;
  g.text(st->fMono, cc, strprintf("%+.2f", c), br - 70, by - 4, br, by + 16, DT_RIGHT);
  by += 18;
  g.rfill(bl, by, br, by + 14, 5, mixColor(kPop, kInk, 0.10));
  double mid = (bl + br) / 2;
  double px = mid + c * (br - bl) / 2;
  if (px > mid) g.rfill(mid, by, px, by + 14, 5, cc);
  else g.rfill(px, by, mid, by + 14, 5, cc);
  for (int q = 0; q <= 4; q++) { // ticks at -1, -0.5, 0, +0.5, +1
    double tx = bl + (br - bl) * q / 4.0;
    g.fill(tx - 0.5, by + 14, tx + 0.5, by + 18, kMute);
  }
  g.fill(mid - 1, by - 2, mid + 1, by + 16, kInk);
  g.text(st->fSmall, kMute,
         "\xe2\x88\x92"
         "1",
         bl - 4, by + 18, bl + 24, by + 34, DT_LEFT);
  g.text(st->fSmall, kMute, "0", mid - 10, by + 18, mid + 10, by + 34, DT_CENTER);
  g.text(st->fSmall, kMute, "+1", br - 24, by + 18, br + 4, by + 34, DT_RIGHT);
  by += 16;
  const char *what = st->playClip == 0 ? "Play the event (Shift + Space) to measure."
                     : c < 0           ? "Out of phase: one channel may be inverted."
                     : c < 0.3         ? "Wide or barely related channels."
                                       : "Coherent.";
  g.text(st->fSmall, cc, what, l + 20, by + 20, l + w - 12, by + 38, DT_LEFT);
}

} // namespace olaaf
