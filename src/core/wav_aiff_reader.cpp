// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reads what WAV and AIFF files say about their samples. Only the chunks are parsed.

#include "audiofile.h"

#include <cmath>
#include <cstring>

#include "file_bytes.h"
#include "util.h"

namespace olaaf {

// ---------------------------------------------------------------- WAV

// Reads the chunks of a WAV, BWF, RF64 or BW64 file: the format from "fmt ", the time reference from "bext", and
// where the samples are from "data". RF64 files keep their real sizes in "ds64". Only PCM and float are accepted.
// Returns false with a reason in o->error.
bool readWavInfo(const std::string &path, PcmInfo *o) {
  FilePtr f(openUtf8(path, "rb"));
  if (!f) {
    o->error = "cannot open";
    return false;
  }
  unsigned char h[12];
  if (fread(h, 1, 12, f.get()) != 12) {
    o->error = "too short";
    return false;
  }
  bool rf64 = !memcmp(h, "RF64", 4) || !memcmp(h, "BW64", 4);
  if ((memcmp(h, "RIFF", 4) && !rf64) || memcmp(h + 8, "WAVE", 4)) {
    o->error = "not a WAV file";
    return false;
  }

  // Walk the chunks one after the other; chunks are padded to an even size.
  uint64_t ds64Data = 0;
  bool haveFmt = false, haveData = false;
  for (;;) {
    unsigned char ch[8];
    if (fread(ch, 1, 8, f.get()) != 8) break;
    uint64_t sz = le32(ch + 4);
    int64_t pos = ftell64(f.get());
    if (!memcmp(ch, "ds64", 4)) {
      unsigned char d[28];
      if (fread(d, 1, 28, f.get()) == 28) ds64Data = le64(d + 8);
    } else if (!memcmp(ch, "fmt ", 4)) {
      unsigned char d[40] = {0};
      size_t n = fread(d, 1, sz < 40 ? (size_t)sz : 40, f.get());
      if (n < 16) break;
      uint16_t tag = le16(d);
      o->channels = le16(d + 2);
      o->rate = (int)le32(d + 4);
      o->bits = le16(d + 14);
      if (tag == 0xFFFE && n >= 26) tag = le16(d + 24);
      o->isFloat = tag == 3;
      if (tag != 1 && tag != 3) {
        o->error = "compressed WAV";
        return false;
      }
      haveFmt = true;
    } else if (!memcmp(ch, "bext", 4)) {
      unsigned char d[346];
      if (sz >= 346 && fread(d, 1, 346, f.get()) == 346) o->timeReference = (int64_t)le64(d + 338);
    } else if (!memcmp(ch, "data", 4)) {
      o->dataOffset = (uint64_t)pos;
      o->dataBytes = (rf64 && sz == 0xFFFFFFFF && ds64Data) ? ds64Data : sz;
      haveData = true;
      if (haveFmt) break;
    }
    if (rf64 && sz == 0xFFFFFFFF && !memcmp(ch, "data", 4)) sz = ds64Data;
    if (fseek64(f.get(), pos + (int64_t)sz + (int64_t)(sz & 1), SEEK_SET)) break;
  }
  if (!haveFmt || !haveData) {
    o->error = "WAV without fmt or data";
    return false;
  }
  return true;
}

// ---------------------------------------------------------------- AIFF

// Decodes the 80-bit extended float that AIFF uses for the sample rate.
static double ext80(const unsigned char *p) {
  int e = ((p[0] & 0x7f) << 8) | p[1];
  uint64_t m = be64(p + 2);
  if (!e && !m) return 0;
  double v = std::ldexp((double)m, e - 16383 - 63);
  return (p[0] & 0x80) ? -v : v;
}

// Reads the chunks of an AIFF or AIFC file: the format from "COMM" and the sample location from "SSND". AIFC is
// accepted uncompressed ("NONE", "twos"), little-endian ("sowt") or as 32-bit float. Returns false with a reason in
// o->error.
bool readAiffInfo(const std::string &path, PcmInfo *o) {
  FilePtr f(openUtf8(path, "rb"));
  if (!f) {
    o->error = "cannot open";
    return false;
  }
  unsigned char h[12];
  if (fread(h, 1, 12, f.get()) != 12 || memcmp(h, "FORM", 4)) {
    o->error = "not an AIFF file";
    return false;
  }
  bool aifc = !memcmp(h + 8, "AIFC", 4);
  if (!aifc && memcmp(h + 8, "AIFF", 4)) {
    o->error = "not an AIFF file";
    return false;
  }
  o->bigEndian = o->signed8 = true;
  bool haveComm = false, haveData = false;
  for (;;) {
    unsigned char ch[8];
    if (fread(ch, 1, 8, f.get()) != 8) break;
    uint64_t sz = be32(ch + 4);
    int64_t pos = ftell64(f.get());
    if (!memcmp(ch, "COMM", 4)) {
      unsigned char d[22] = {0};
      if (fread(d, 1, sz < 22 ? (size_t)sz : 22, f.get()) < 18) break;
      o->channels = be16(d);
      o->bits = be16(d + 6);
      o->rate = (int)std::lround(ext80(d + 8));
      if (aifc && sz >= 22) {
        if (!memcmp(d + 18, "sowt", 4)) o->bigEndian = false;
        else if (!memcmp(d + 18, "fl32", 4) || !memcmp(d + 18, "FL32", 4)) o->isFloat = true;
        else if (memcmp(d + 18, "NONE", 4) && memcmp(d + 18, "twos", 4)) {
          o->error = "compressed AIFF";
          return false;
        }
      }
      haveComm = true;
    } else if (!memcmp(ch, "SSND", 4)) {
      unsigned char d[8];
      if (fread(d, 1, 8, f.get()) != 8) break;
      o->dataOffset = (uint64_t)pos + 8 + be32(d);
      o->dataBytes = sz - 8 - be32(d);
      haveData = true;
    }
    if (fseek64(f.get(), pos + (int64_t)sz + (int64_t)(sz & 1), SEEK_SET)) break;
  }
  if (!haveComm || !haveData) {
    o->error = "AIFF without COMM or SSND";
    return false;
  }

  // AIFF stores odd bit depths (like 20 bit) in whole bytes.
  o->bits = (o->bits + 7) / 8 * 8;
  return true;
}

} // namespace olaaf
