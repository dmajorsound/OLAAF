// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Automation lines: volume and pan over time, with straight lines between the points.

#include "envelope.h"

#include <algorithm>

namespace olaaf {

double envelopeAt(const Envelope &env, double time, double def) {
  if (env.empty()) return def;
  if (time <= env.front().time) return env.front().gain;
  if (time >= env.back().time) return env.back().gain;
  const auto b =
      std::lower_bound(env.begin(), env.end(), time, [](const GainPoint &p, double t) { return p.time < t; });
  const auto a = b - 1;
  const double share = (time - a->time) / (b->time - a->time);
  return a->gain + (b->gain - a->gain) * share;
}

// Copies the source envelope over [t0, t1] into dst and keeps dst's own values outside. Points just outside the range
// keep the change sharp at its edges.
void spliceEnvelope(const Envelope &src, double srcDef, Envelope &dst, double dstDef, double t0, double t1) {
  if (src.empty() && dst.empty()) return;
  Envelope out;
  const double eps = 1e-4;
  for (auto &p : dst)
    if (p.time < t0 - eps) out.push_back(p);
  out.push_back({t0 - eps, envelopeAt(dst, t0, dstDef)});
  out.push_back({t0, envelopeAt(src, t0, srcDef)});
  for (auto &p : src)
    if (p.time > t0 && p.time < t1) out.push_back(p);
  out.push_back({t1, envelopeAt(src, t1, srcDef)});
  out.push_back({t1 + eps, envelopeAt(dst, t1, dstDef)});
  for (auto &p : dst)
    if (p.time > t1 + eps) out.push_back(p);
  dst.swap(out);
}

} // namespace olaaf
