// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reading short stretches of samples (see pcm_reader.h).

#include "pcm_reader.h"
#include "sample_format.h"

#include <algorithm>
#include <cmath>

namespace olaaf {

// The extension decides how the file is read.
bool PcmReader::open(const std::string &path) {
  if (file_.isOpen() && path == path_) return true;
  close();
  PcmInfo in;
  if (!readPcmInfo(path, mediaKindOf(path), &in)) return false;
  if (in.channels <= 0 || in.rate <= 0 || in.bits < 8 || in.bits > 64) return false;
  if (!file_.open(path, in)) return false;
  path_ = path;
  return true;
}

void PcmReader::close() {
  file_.close();
  path_.clear();
}

// Only the part of the stretch inside the file is read; the rest stays at 0.
void PcmReader::read(double time, int channel, int n, std::vector<float> &out) {
  out.assign((size_t)std::max(0, n), 0.0f);
  if (!file_.isOpen() || n <= 0 || channel < 0 || channel >= channels()) return;

  // The part of the stretch that lies inside the file.
  const int64_t start = (int64_t)std::floor(time * rate());
  const int64_t first = std::max<int64_t>(0, start), end = std::min<int64_t>(file_.info().frames(), start + n);
  if (end <= first) return;
  const int frameBytes = file_.frameBytes();
  buf_.resize((size_t)((end - first) * frameBytes));
  const int64_t got = file_.read(first, end - first, buf_.data());

  float *to = out.data() + (first - start);
  withSampleFormat(file_.info(), [&](auto format) {
    const unsigned char *sample = buf_.data() + channel * format.kBytes;
    for (int64_t i = 0; i < got; i++, sample += frameBytes) to[i] = format.value(sample);
  });
}

} // namespace olaaf
