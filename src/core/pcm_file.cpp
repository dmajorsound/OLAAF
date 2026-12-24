// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reads sample frames from WAV, AIFF and MXF files (PcmFile in audiofile.h).

#include "audiofile.h"

#include <algorithm>

#include "file_bytes.h"
#include "util.h"

namespace olaaf {

bool readPcmInfo(const std::string &path, MediaKind kind, PcmInfo *out) {
  if (kind == MediaKind::Mxf) return readMxfInfo(path, out);
  if (kind == MediaKind::Aiff) return readAiffInfo(path, out);
  return readWavInfo(path, out);
}

bool PcmFile::open(const std::string &path, const PcmInfo &info) {
  close();
  f_ = openUtf8(path, "rb");
  if (!f_) return false;
  in_ = info;
  seg_ = 0;
  return true;
}

void PcmFile::close() {
  if (f_) fclose(f_);
  f_ = nullptr;
}

// Reads frames of `size` bytes from a place in the file. Returns how many were read.
static int64_t readFrames(FILE *f, uint64_t at, size_t size, int64_t frames, unsigned char *out) {
  if (fseek64(f, (int64_t)at, SEEK_SET)) return 0;
  return (int64_t)fread(out, size, (size_t)frames, f);
}

// One block is a single seek and read; segmented MXF essence is read packet by packet. The result is shorter at the
// end of the file.
int64_t PcmFile::read(int64_t frame, int64_t n, unsigned char *out) {
  const int size = frameBytes();
  if (!f_ || n <= 0 || frame < 0 || size <= 0) return 0;
  if (in_.segs.empty()) {
    n = std::min(n, in_.frames() - frame);
    return n > 0 ? readFrames(f_, in_.dataOffset + (uint64_t)(frame * size), (size_t)size, n, out) : 0;
  }

  findPacket(frame);
  int64_t got = 0;
  while (got < n && seg_ < in_.segs.size()) {
    const PcmSeg &packet = in_.segs[seg_];
    const int64_t first = frame + got - packet.firstFrame;
    if (first >= packet.frames) {
      seg_++;
      continue;
    }
    const int64_t want = std::min(n - got, packet.frames - first);
    unsigned char *to = out + got * size;
    const int64_t count = in_.aes3 ? readAes3(packet, first, want, to)
                                   : readFrames(f_, packet.offset + (uint64_t)(first * size), (size_t)size, want, to);
    got += count;
    if (count < want) break;
  }
  return got;
}

// Finds the packet that holds a frame: usually the same or the next one, else a binary search.
void PcmFile::findPacket(int64_t frame) {
  const std::vector<PcmSeg> &packets = in_.segs;
  if (seg_ < packets.size() && packets[seg_].firstFrame <= frame) return;
  const auto after = std::upper_bound(packets.begin(), packets.end(), frame,
                                      [](int64_t f, const PcmSeg &packet) { return f < packet.firstFrame; });
  seg_ = after == packets.begin() ? 0 : (size_t)(after - packets.begin()) - 1;
}

// Reads frames of an AES3 packet and unpacks them to 24 bit: behind the packet's 4 byte header, each sample has 8 slots
// of 4 bytes, and the audio is in bits 4..27 of each little-endian word.
int64_t PcmFile::readAes3(const PcmSeg &packet, int64_t first, int64_t n, unsigned char *out) {
  const size_t slots = (size_t)in_.aesChannels * 4;
  tmp_.resize((size_t)n * slots);
  const int64_t count = readFrames(f_, packet.offset + 4 + (uint64_t)first * slots, slots, n, tmp_.data());
  for (int64_t i = 0; i < count; i++)
    for (int c = 0; c < in_.channels; c++) {
      const uint32_t audio = le32(&tmp_[(size_t)i * slots + (size_t)c * 4]) >> 4;
      *out++ = (unsigned char)audio;
      *out++ = (unsigned char)(audio >> 8);
      *out++ = (unsigned char)(audio >> 16);
    }
  return count;
}

} // namespace olaaf
