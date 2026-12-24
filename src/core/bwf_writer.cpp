// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The Broadcast WAV writer (see bwf_writer.h).

#include "bwf_writer.h"

#include <algorithm>
#include <cstring>
#include <ctime>

#include "util.h"

namespace olaaf {

bool BwfWriter::open(const std::string &path, const PcmInfo &format, int64_t timeReference,
                     const std::string &description) {
  f_.reset(openUtf8(path, "wb"));
  if (!f_) return false;
  frameBytes_ = format.channels * format.bits / 8;
  bytes_ = 0;
  put("RIFF", 4);
  u32(0);
  put("WAVE", 4);
  put("JUNK", 4); // turned into ds64 if the file grows past 4 GB (RF64)
  u32(28);
  zero(28);
  writeBext(timeReference, description);
  writeFormat(format);
  put("data", 4);
  dataSizeAt_ = ftell64(f_.get());
  u32(0);
  return !ferror(f_.get());
}

// The bext chunk: description, originator "OLAAF", date and time, and the time reference that places the file on the
// timeline.
void BwfWriter::writeBext(int64_t timeReference, const std::string &description) {
  put("bext", 4);
  u32(602);
  text(description, 256);
  text("OLAAF", 32);
  zero(32); // originator reference

  const time_t now = time(nullptr);
  struct tm local;
#if defined(_WIN32)
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char stamp[19];
  strftime(stamp, sizeof(stamp), "%Y-%m-%d%H:%M:%S", &local);
  put(stamp, 18);
  u64(timeReference > 0 ? (uint64_t)timeReference : 0);
  u16(1);    // version
  zero(64);  // UMID
  zero(10);  // loudness
  zero(180); // reserved
}

// The fmt chunk. More than two channels need the extensible form.
void BwfWriter::writeFormat(const PcmInfo &format) {
  const uint16_t pcmOrFloat = format.isFloat ? 3 : 1;
  const bool extensible = format.channels > 2;
  put("fmt ", 4);
  u32(extensible ? 40 : 16);
  u16(extensible ? 0xFFFE : pcmOrFloat);
  u16((uint16_t)format.channels);
  u32((uint32_t)format.rate);
  u32((uint32_t)(format.rate * frameBytes_));
  u16((uint16_t)frameBytes_);
  u16((uint16_t)format.bits);
  if (!extensible) return;
  static const unsigned char guidEnd[14] = {0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
  u16(22);
  u16((uint16_t)format.bits);
  u32(0); // no speaker positions
  u16(pcmOrFloat);
  put(guidEnd, sizeof(guidEnd));
}

bool BwfWriter::write(const void *samples, size_t bytes) {
  bytes_ += bytes;
  return fwrite(samples, 1, bytes, f_.get()) == bytes;
}

// A file above 4 GB becomes RF64: the RIFF id changes and the JUNK chunk becomes ds64 with the 64-bit sizes.
bool BwfWriter::close() {
  if (!f_) return false;
  if (bytes_ & 1) fputc(0, f_.get());
  const uint64_t riffBytes = (uint64_t)ftell64(f_.get()) - 8;
  if (riffBytes + 8 > 0xFFFFFFFFull) {
    fseek64(f_.get(), 0, SEEK_SET);
    put("RF64", 4);
    u32(0xFFFFFFFF);
    fseek64(f_.get(), 12, SEEK_SET);
    put("ds64", 4);
    u32(28);
    u64(riffBytes);
    u64(bytes_);
    u64(bytes_ / (uint64_t)frameBytes_);
    u32(0);
    fseek64(f_.get(), dataSizeAt_, SEEK_SET);
    u32(0xFFFFFFFF);
  } else {
    fseek64(f_.get(), 4, SEEK_SET);
    u32((uint32_t)riffBytes);
    fseek64(f_.get(), dataSizeAt_, SEEK_SET);
    u32((uint32_t)bytes_);
  }
  const bool ok = !ferror(f_.get());
  return fclose(f_.release()) == 0 && ok;
}

void BwfWriter::text(const std::string &value, size_t field) {
  const size_t length = std::min(strlen(value.c_str()), field - 1);
  put(value.data(), length);
  zero(field - length);
}

void BwfWriter::zero(size_t n) {
  static const char zeros[256] = {0};
  put(zeros, n); // no field is longer
}

void BwfWriter::u16(uint16_t v) {
  const unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)};
  put(b, 2);
}

void BwfWriter::u32(uint32_t v) {
  u16((uint16_t)v);
  u16((uint16_t)(v >> 16));
}

void BwfWriter::u64(uint64_t v) {
  u32((uint32_t)v);
  u32((uint32_t)(v >> 32));
}

} // namespace olaaf
