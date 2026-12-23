// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Writes audio files anew as Broadcast WAV: convertToBwf and interleaveToBwf (see audiofile.h).

#include "audiofile.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include "bwf_writer.h"

namespace olaaf {

// Files are copied in blocks of this many sample frames.
static const int64_t kBlock = 65536;

// Reverses the byte order of every sample in a buffer (big-endian AIFF to little-endian WAV).
static void swapBytes(unsigned char *p, size_t n, int bytesPerSample) {
  for (size_t i = 0; i + (size_t)bytesPerSample <= n; i += (size_t)bytesPerSample)
    std::reverse(p + i, p + i + bytesPerSample);
}

// Keeps the reason why something failed and returns false.
static bool fail(std::string *error, const std::string &reason) {
  if (error) *error = reason;
  return false;
}

// Copies the samples of any readable file, fixing the byte order for big-endian AIFF.
bool convertToBwf(const std::string &src, const PcmInfo &in, const std::string &dst, int64_t timeReference,
                  const std::string &description, std::string *error) {
  PcmFile file;
  if (!file.open(src, in)) return fail(error, "cannot read " + src);
  BwfWriter writer;
  if (!writer.open(dst, in, timeReference, description)) return fail(error, "cannot write " + dst);
  const int frameBytes = file.frameBytes();
  std::vector<unsigned char> samples((size_t)(kBlock * frameBytes));
  const int64_t total = in.frames();
  for (int64_t at = 0; at < total;) {
    const int64_t n = file.read(at, std::min(kBlock, total - at), samples.data());
    if (n <= 0) break;
    const size_t bytes = (size_t)(n * frameBytes);
    if (in.bigEndian) swapBytes(samples.data(), bytes, in.bits / 8);
    if (!writer.write(samples.data(), bytes)) return fail(error, "disk full while writing " + dst);
    at += n;
  }
  return writer.close();
}

// Puts one channel's samples into their places between the other channels' samples.
template <int Bytes> static void placeChannel(const unsigned char *from, int64_t n, size_t step, unsigned char *to) {
  for (int64_t i = 0; i < n; i++, from += Bytes, to += step) memcpy(to, from, Bytes);
}

static void placeChannel(const unsigned char *from, int64_t n, int bytes, size_t step, unsigned char *to) {
  switch (bytes) { // a fixed size lets the compiler copy each sample in one or two instructions
  case 2: return placeChannel<2>(from, n, step, to);
  case 3: return placeChannel<3>(from, n, step, to);
  case 4: return placeChannel<4>(from, n, step, to);
  }
  for (int64_t i = 0; i < n; i++, from += bytes, to += step) memcpy(to, from, (size_t)bytes);
}

// Interleaves mono files into one multichannel file. All sources must have the same rate, bit depth and sample type; a
// shorter source is padded with silence.
bool interleaveToBwf(const std::vector<std::string> &srcs, const std::vector<PcmInfo> &ins, const std::string &dst,
                     int64_t timeReference, const std::string &description, std::string *error) {
  if (srcs.empty() || ins.size() != srcs.size()) return false;
  PcmInfo format = ins[0];
  std::vector<std::unique_ptr<PcmFile>> files;
  int64_t total = 0;
  for (const PcmInfo &in : ins) {
    if (in.bits != format.bits || in.rate != format.rate || in.channels != 1 || in.isFloat != format.isFloat)
      return fail(error, "sources differ in format");
    total = std::max(total, in.frames());
  }
  for (size_t c = 0; c < srcs.size(); c++) {
    files.emplace_back(new PcmFile);
    if (!files[c]->open(srcs[c], ins[c])) return fail(error, "cannot read " + srcs[c]);
  }
  format.channels = (int)srcs.size();
  BwfWriter writer;
  if (!writer.open(dst, format, timeReference, description)) return fail(error, "cannot write " + dst);

  const int bytes = format.bits / 8;
  const size_t frameBytes = (size_t)bytes * srcs.size();
  std::vector<unsigned char> channel((size_t)(kBlock * bytes)), samples((size_t)kBlock * frameBytes);
  for (int64_t at = 0; at < total; at += kBlock) {
    const int64_t n = std::min(kBlock, total - at);
    for (size_t c = 0; c < srcs.size(); c++) {
      const size_t got = (size_t)(files[c]->read(at, n, channel.data()) * bytes);
      if (ins[c].bigEndian) swapBytes(channel.data(), got, bytes);
      std::fill(channel.begin() + (long)got, channel.begin() + (long)(n * bytes), (unsigned char)0);
      placeChannel(channel.data(), n, bytes, frameBytes, samples.data() + c * (size_t)bytes);
    }
    if (!writer.write(samples.data(), (size_t)n * frameBytes)) return fail(error, "disk full while writing " + dst);
  }
  return writer.close();
}

} // namespace olaaf
