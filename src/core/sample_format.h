// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Decoding single PCM samples. Each sample format is a small type, so that a loop over many samples is compiled for its
// format instead of asking for the format at every sample.

#pragma once
#include "audiofile.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace olaaf {

// Integer samples of 1 to 4 bytes. They are read into the upper bytes of 32 bits, so all sizes have the same range.
template <int Bytes, bool BigEndian, bool Unsigned = false> struct IntSample {
  using Level = uint32_t; // the absolute value, comparable without converting to float
  static constexpr int kBytes = Bytes;

  static int32_t raw(const unsigned char *p) {
    uint32_t v = 0;
    for (int i = 0; i < Bytes; i++) v |= (uint32_t)p[BigEndian ? Bytes - 1 - i : i] << (8 * (4 - Bytes + i));
    return (int32_t)(Unsigned ? v ^ 0x80000000u : v);
  }
  static float value(const unsigned char *p) { return (float)raw(p) / 2147483648.0f; }
  static Level level(const unsigned char *p) {
    const uint32_t v = (uint32_t)raw(p);
    return v >> 31 ? 0u - v : v;
  }
  static float levelValue(Level l) { return (float)l / 2147483648.0f; }
};

// Float samples of 4 or 8 bytes.
template <class Float, bool BigEndian> struct FloatSample {
  using Level = float;
  static constexpr int kBytes = (int)sizeof(Float);

  static float value(const unsigned char *p) {
    unsigned char b[sizeof(Float)];
    for (size_t i = 0; i < sizeof(Float); i++) b[i] = p[BigEndian ? sizeof(Float) - 1 - i : i];
    Float v;
    memcpy(&v, b, sizeof(Float));
    return (float)v;
  }
  static Level level(const unsigned char *p) { return std::fabs(value(p)); }
  static float levelValue(Level l) { return l; }
};

// Calls f(format) with the type above that reads the samples of `in`. Returns false for a format none of them reads.
template <bool BigEndian, class F> bool withSampleFormat(const PcmInfo &in, F &&f) {
  if (in.isFloat) {
    if (in.bits == 32) f(FloatSample<float, BigEndian>());
    else if (in.bits == 64) f(FloatSample<double, BigEndian>());
    else return false;
    return true;
  }
  switch (in.bits) {
  case 8:
    if (in.signed8) f(IntSample<1, false>());
    else f(IntSample<1, false, true>());
    return true;
  case 16: f(IntSample<2, BigEndian>()); return true;
  case 24: f(IntSample<3, BigEndian>()); return true;
  case 32: f(IntSample<4, BigEndian>()); return true;
  }
  return false;
}
template <class F> bool withSampleFormat(const PcmInfo &in, F &&f) {
  return in.bigEndian ? withSampleFormat<true>(in, f) : withSampleFormat<false>(in, f);
}

} // namespace olaaf
