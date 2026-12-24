// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The waveform overview of one audio file: the highest level per block of 256 frames, plus a coarser level (x 64) for
// zoomed-out views. It is made by reading the file once and can be kept on disk.

#pragma once
#include "model.h"

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace olaaf {

struct PeakOverview {
  int channels = 0, rate = 0;
  size_t blocks = 0, coarseBlocks = 0;
  std::vector<unsigned char> fine, coarse; // one byte (0..255) per block and channel, interleaved

  // Returns the highest level (0..1) of one channel between two times in seconds, -1 for a channel it doesn't have.
  // Wide ranges use the coarse level so that drawing a zoomed-out view stays fast.
  float peak(int channel, double t0, double t1) const;
};

// Reads a file from start to end. Returns nullptr with a reason in `why` when it can't be read, or when `stop` is set.
std::shared_ptr<PeakOverview> scanPeaks(const std::string &path, MediaKind kind, const std::atomic<bool> &stop,
                                        std::string *why);

// Sets the folder for saved overviews and trims it; "" keeps none on disk.
void setPeakFolder(const std::string &dir);

// Loads the saved overview of a media file. Returns nullptr when there is none, or the file changed since.
std::shared_ptr<PeakOverview> loadPeaks(const std::string &mediaPath);

// Saves an overview for the next import of the same media file.
void savePeaks(const std::string &mediaPath, const PeakOverview &peaks);

} // namespace olaaf
