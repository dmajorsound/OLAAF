// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Making a waveform overview from an audio file, and looking levels up in it (see peak_overview.h).

#include "peak_overview.h"
#include "sample_format.h"
#include "util.h"

#include <algorithm>
#include <cmath>

namespace olaaf {

static const int kBlock = 256; // Frames per fine peak.
static const int kCoarse = 64; // Fine peaks per coarse peak.

// A range that starts or ends inside a block counts the whole block.
float PeakOverview::peak(int channel, double t0, double t1) const {
  if (channel < 0 || channel >= channels) return -1;
  double b0 = t0 * rate / kBlock, b1 = t1 * rate / kBlock;
  if (b1 < 0 || b0 >= (double)blocks) return 0;
  const bool useCoarse = b1 - b0 > kCoarse * 2;
  if (useCoarse) {
    b0 /= kCoarse;
    b1 /= kCoarse;
  }
  const std::vector<unsigned char> &levels = useCoarse ? coarse : fine;
  const size_t count = useCoarse ? coarseBlocks : blocks;
  const size_t first = (size_t)std::max(0.0, std::floor(b0));
  const size_t end = std::min(std::max((size_t)std::max(0.0, std::ceil(b1)), first + 1), count);
  unsigned char highest = 0;
  for (size_t i = first; i < end; i++) highest = std::max(highest, levels[i * channels + channel]);
  return highest / 255.0f;
}

// Returns the highest level of one channel over some frames. `sample` is its first sample.
template <class Format> static float highestLevel(const unsigned char *sample, int64_t frames, int frameBytes) {
  typename Format::Level highest = 0;
  for (int64_t i = 0; i < frames; i++, sample += frameBytes) {
    const typename Format::Level level = Format::level(sample);
    if (level > highest) highest = level;
  }
  return Format::levelValue(highest);
}

// Reads the blocks of an open file into the fine level. Stops early at a read error or when `stop` is set.
static void scanBlocks(PcmFile &file, const std::atomic<bool> &stop, PeakOverview &peaks) {
  const int64_t frames = file.info().frames(), chunk = kBlock * 256;
  const int frameBytes = file.frameBytes(), channels = peaks.channels;
  std::vector<unsigned char> buf((size_t)(frameBytes * chunk));
  size_t block = 0;
  for (int64_t done = 0, got = 0; done < frames && !stop; done += got) {
    got = file.read(done, std::min(frames - done, chunk), buf.data());
    if (got <= 0) return;
    withSampleFormat(file.info(), [&](auto format) {
      size_t b = block;
      for (int64_t at = 0; at < got && b < peaks.blocks; at += kBlock, b++)
        for (int c = 0; c < channels; c++) {
          const unsigned char *sample = buf.data() + at * frameBytes + c * format.kBytes;
          const float level = highestLevel<decltype(format)>(sample, std::min<int64_t>(got - at, kBlock), frameBytes);
          peaks.fine[b * channels + c] = (unsigned char)std::lround(std::min(1.0f, level) * 255);
        }
    });
    block += (size_t)((got + kBlock - 1) / kBlock);
  }
}

// Builds the coarse level from the fine one.
static void makeCoarse(PeakOverview &peaks) {
  const size_t channels = (size_t)peaks.channels;
  peaks.coarseBlocks = (peaks.blocks + kCoarse - 1) / kCoarse;
  peaks.coarse.assign(peaks.coarseBlocks * channels, 0);
  for (size_t b = 0; b < peaks.blocks; b++)
    for (size_t c = 0; c < channels; c++) {
      unsigned char &highest = peaks.coarse[(b / kCoarse) * channels + c];
      highest = std::max(highest, peaks.fine[b * channels + c]);
    }
}

// Checks that the format can be shown, reads the file, and builds both levels.
std::shared_ptr<PeakOverview> scanPeaks(const std::string &path, MediaKind kind, const std::atomic<bool> &stop,
                                        std::string *why) {
  PcmInfo in;
  if (!readPcmInfo(path, kind, &in)) {
    *why = in.error.empty() ? "the file's audio format isn't understood" : in.error;
    return nullptr;
  }
  if (in.channels <= 0 || in.channels > 64 || in.rate <= 0) {
    *why = strprintf("%d channels at %d Hz can't be shown", in.channels, in.rate);
    return nullptr;
  }
  if (in.bits < 8 || in.bits / 8 > 8) {
    *why = strprintf("%d bit audio can't be shown", in.bits);
    return nullptr;
  }
  PcmFile file; // one block, frame-wrapped packets or AES3: all the same here
  if (!file.open(path, in)) {
    *why = "the file can't be opened";
    return nullptr;
  }

  auto peaks = std::make_shared<PeakOverview>();
  peaks->channels = in.channels;
  peaks->rate = in.rate;
  peaks->blocks = (size_t)((in.frames() + kBlock - 1) / kBlock);
  peaks->fine.assign(peaks->blocks * (size_t)in.channels, 0);
  scanBlocks(file, stop, *peaks);
  if (stop) return nullptr;
  makeCoarse(*peaks);
  return peaks;
}

} // namespace olaaf
