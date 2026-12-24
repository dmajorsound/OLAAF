// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reading binary files: 64-bit file positions, a FILE that closes itself, and integers in both byte orders. Shared by
// the audio file readers and writers.

#pragma once
#include <cstdint>
#include <cstdio>
#include <memory>

// 64-bit file positions, so files above 2 GB work on every platform.
#if defined(_WIN32)
#define fseek64 _fseeki64
#define ftell64 _ftelli64
#else
#define fseek64 fseeko
#define ftell64 ftello
#endif

namespace olaaf {

// Closes a FILE when a FilePtr goes out of scope, so that early returns cannot leak open files.
struct FileCloser {
  void operator()(FILE *f) const {
    if (f) fclose(f);
  }
};
using FilePtr = std::unique_ptr<FILE, FileCloser>;

// Read little-endian (WAV) and big-endian (AIFF, MXF, QuickTime) integers from a byte buffer.
inline uint32_t le32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
inline uint16_t le16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint64_t le64(const unsigned char *p) { return (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32); }
inline uint32_t be32(const unsigned char *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
inline uint16_t be16(const unsigned char *p) { return (uint16_t)((p[0] << 8) | p[1]); }
inline uint64_t be64(const unsigned char *p) { return ((uint64_t)be32(p) << 32) | be32(p + 4); }

} // namespace olaaf
