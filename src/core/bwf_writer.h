// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Writes Broadcast WAV files.

#pragma once
#include <cstdint>
#include <string>

#include "audiofile.h"
#include "file_bytes.h"

namespace olaaf {

// Writes a Broadcast WAV: the header with a bext chunk first, then the samples as they come, and the final sizes on
// close(). A JUNK chunk is reserved up front so that the file can become RF64 when it grows past 4 GB.
class BwfWriter {
public:
  // Creates the file and writes its headers with placeholder sizes. Channels, rate, bits and sample type come from
  // `format`. False if the file cannot be created.
  bool open(const std::string &path, const PcmInfo &format, int64_t timeReference, const std::string &description);

  // Appends sample bytes. False when the disk is full.
  bool write(const void *samples, size_t bytes);

  // Pads the data to an even size and writes the real sizes into the header. Returns false on a write error.
  bool close();

private:
  // The parts of the header.
  void writeBext(int64_t timeReference, const std::string &description);
  void writeFormat(const PcmInfo &format);

  // Low-level writers: raw bytes, text in a field of fixed size, zeros, and little-endian integers.
  void put(const void *p, size_t n) { fwrite(p, 1, n, f_.get()); }
  void text(const std::string &value, size_t field);
  void zero(size_t n);
  void u16(uint16_t v);
  void u32(uint32_t v);
  void u64(uint64_t v);

  FilePtr f_;
  int frameBytes_ = 3;
  uint64_t bytes_ = 0;     // sample bytes written so far
  int64_t dataSizeAt_ = 0; // where the size of the data chunk is in the file
};

} // namespace olaaf
