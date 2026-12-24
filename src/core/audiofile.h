// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Small, dependency-free readers and writers for the PCM formats OLAAF handles: WAV/BWF (read and write), AIFF/AIFC
// (read), and MXF OP-Atom/OP1a with PCM (read). It also finds the start timecode of a video file. REAPER cannot play
// MXF or big-endian AIFF from an AAF directly, so such files are rewritten losslessly as Broadcast WAV.

#pragma once
#include "model.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace olaaf {

// Where the samples of an MXF lie when they are not one block: frame-wrapped essence is many KLV packets, and AES3
// essence has its own sample layout. One PcmSeg describes one packet.
struct PcmSeg {
  uint64_t offset = 0; // file offset of the packet's value
  uint64_t bytes = 0;
  int64_t firstFrame = 0; // the first sample frame in it
  int64_t frames = 0;
};

// The format and location of the samples in one audio file, as found by the read...Info functions.
struct PcmInfo {
  int channels = 0;
  int rate = 0;
  int bits = 0;
  bool isFloat = false;
  bool bigEndian = false;  // AIFF
  bool signed8 = false;    // 8 bit samples are signed (AIFF), not unsigned (WAV)
  uint64_t dataOffset = 0; // byte offset of the first sample
  uint64_t dataBytes = 0;
  int64_t timeReference = -1; // BWF / MXF timecode in samples since midnight, -1 = none
  std::vector<PcmSeg> segs;   // MXF: the essence packets (empty: one block at dataOffset)
  bool aes3 = false;          // MXF AES3 essence (SMPTE 331M): decoded to 24 bit by PcmFile
  int aesChannels = 8;        // channel slots per AES3 sample
  std::string error;

  // Returns the number of sample frames (one sample per channel) in the file.
  int64_t frames() const {
    if (!segs.empty()) return segs.back().firstFrame + segs.back().frames;
    int ba = channels * (bits / 8);
    return ba > 0 ? (int64_t)(dataBytes / (uint64_t)ba) : 0;
  }
};

// Read the format, data location and timecode of a WAV/BWF/RF64, AIFF/AIFC or MXF file. Each returns false with a
// short reason in out->error when the file cannot be used.
bool readWavInfo(const std::string &path, PcmInfo *out);
bool readAiffInfo(const std::string &path, PcmInfo *out);
bool readMxfInfo(const std::string &path, PcmInfo *out);

// Reads a file as the kind it is; everything but AIFF and MXF is read as WAV.
bool readPcmInfo(const std::string &path, MediaKind kind, PcmInfo *out);

// Reads sample frames of a WAV / AIFF / MXF file, whatever the MXF layout (one block, frame-wrapped
// packets, AES3). The bytes come in the file's sample format (bits, byte order as in the PcmInfo).
class PcmFile {
public:
  PcmFile() = default;
  PcmFile(const PcmFile &) = delete;
  PcmFile &operator=(const PcmFile &) = delete;
  ~PcmFile() { close(); }

  // Opens the file described by `info` (from one of the read...Info functions). False if it cannot be opened.
  bool open(const std::string &path, const PcmInfo &info);

  // Closes the file; safe to call when nothing is open.
  void close();
  bool isOpen() const { return f_ != nullptr; }
  const PcmInfo &info() const { return in_; }
  int frameBytes() const { return in_.channels * (in_.bits / 8); }

  // Reads up to n frames starting at `frame` into out (n * frameBytes() bytes) and returns the frames read. Reading
  // forward is fastest, because the packet read last is remembered.
  int64_t read(int64_t frame, int64_t n, unsigned char *out);

private:
  void findPacket(int64_t frame);
  int64_t readAes3(const PcmSeg &packet, int64_t first, int64_t n, unsigned char *out);

  FILE *f_ = nullptr;
  PcmInfo in_;
  size_t seg_ = 0; // the packet read last (reading goes forward)
  std::vector<unsigned char> tmp_;
};

// Finds the start timecode of a video file (the MOV / MP4 timecode track or the MXF timecode) in seconds. Returns
// false if the file has none.
bool videoStartTimecode(const std::string &path, double *seconds);

// Streams PCM from any of the readers above into a little-endian Broadcast WAV with the given BWF time reference and
// description. Lossless: samples are copied (with the byte order fixed for AIFF), nothing is resampled. False with a
// reason in `error` on failure.
bool convertToBwf(const std::string &src, const PcmInfo &in, const std::string &dst, int64_t timeReference,
                  const std::string &description, std::string *error);

// Interleaves mono sources of the same rate and bit depth into one multichannel BWF, so that a stereo pair becomes
// one stereo file. Shorter sources are padded with silence.
bool interleaveToBwf(const std::vector<std::string> &srcs, const std::vector<PcmInfo> &ins, const std::string &dst,
                     int64_t timeReference, const std::string &description, std::string *error);

} // namespace olaaf
