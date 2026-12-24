// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reads short stretches of a PCM file (WAV, AIFF, MXF) as floats, for the stereo meter.

#pragma once
#include "audiofile.h"

#include <string>
#include <vector>

namespace olaaf {

class PcmReader {
public:
  // Opens a file (the same file again is a no-op). False if it isn't a readable PCM file.
  bool open(const std::string &path);

  // Closes the file and forgets its path.
  void close();
  bool isOpen() const { return file_.isOpen(); }
  int channels() const { return file_.info().channels; }
  int rate() const { return file_.info().rate; }

  // Reads n frames of one channel (0-based) from `time` seconds into out (-1..1). Parts before the start or after the
  // end of the file stay silent.
  void read(double time, int channel, int n, std::vector<float> &out);

private:
  PcmFile file_;
  std::string path_;
  std::vector<unsigned char> buf_;
};

} // namespace olaaf
