// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Automation lines: volume and pan over time, with straight lines between the points.

#pragma once
#include <vector>

#include "model.h"

namespace olaaf {

using Envelope = std::vector<GainPoint>;

// Returns the value at a time, or `def` for an envelope without points. Before the first and after the last point their
// values go on.
double envelopeAt(const Envelope &env, double time, double def);

// Copies `src` over the time from t0 to t1 into `dst`, which keeps its own values outside. The defaults are the values
// of an envelope without points.
void spliceEnvelope(const Envelope &src, double srcDef, Envelope &dst, double dstDef, double t0, double t1);

} // namespace olaaf
