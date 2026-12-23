// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reads MXF files: enough of SMPTE 377 to find the PCM sound essence, its format and its timecode.

#include "mxf_reader.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

#include "audiofile.h"
#include "file_bytes.h"
#include "util.h"

namespace olaaf {

// ---- Packets ----

// Every SMPTE key starts with these four bytes.
static const unsigned char kKey[4] = {0x06, 0x0e, 0x2b, 0x34};

// One KLV packet: its 16-byte key, where its value starts in the file, and the value's length.
struct Klv {
  unsigned char key[16];
  uint64_t valueOffset;
  uint64_t len;
};

// Reads the key and the BER-coded length of the next KLV packet and leaves the file at the start of its value.
// Garbage between packets is skipped by searching for the next key prefix. Returns false at the end of the file or on
// a damaged length.
static bool readKlv(FILE *f, Klv *k) {
  int64_t start = ftell64(f);
  if (fread(k->key, 1, 16, f) != 16) return false;
  if (memcmp(k->key, kKey, 4)) {
    // Resync: search the next key prefix (some writers leave padding between sets).
    unsigned char buf[4096];
    int64_t base = start + 1;
    for (;;) {
      if (fseek64(f, base, SEEK_SET)) return false;
      size_t n = fread(buf, 1, sizeof(buf), f);
      if (n < 4) return false;
      for (size_t i = 0; i + 4 <= n; i++)
        if (!memcmp(buf + i, kKey, 4)) {
          fseek64(f, base + (int64_t)i, SEEK_SET);
          return readKlv(f, k);
        }
      base += (int64_t)n - 3;
    }
  }

  // The length is BER coded: one byte below 0x80, otherwise 0x80 plus the number of length bytes that follow.
  int b = fgetc(f);
  if (b < 0) return false;
  uint64_t len = 0;
  if (b & 0x80) {
    int n = b & 0x7f;
    if (n > 8) return false;
    for (int i = 0; i < n; i++) {
      int c = fgetc(f);
      if (c < 0) return false;
      len = (len << 8) | (unsigned)c;
    }
  } else len = (uint64_t)b;
  k->valueOffset = (uint64_t)ftell64(f);
  k->len = len;
  return true;
}

// Leaves the file behind the packet's value.
static bool skipValue(FILE *f, const Klv &k) { return fseek64(f, (int64_t)(k.valueOffset + k.len), SEEK_SET) == 0; }

// Reads the packet's whole value. Returns false when the file ends before it.
static bool readValue(FILE *f, const Klv &k, std::vector<unsigned char> *value) {
  value->resize((size_t)k.len);
  return fread(value->data(), 1, value->size(), f) == value->size();
}

// The kinds of packets that matter here. A sound essence element has 0x16 at byte 12; anything else is skipped.
static bool isPrimer(const Klv &k) {
  static const unsigned char key[16] = {0x06, 0x0e, 0x2b, 0x34, 0x02, 0x05, 0x01, 0x01,
                                        0x0d, 0x01, 0x02, 0x01, 0x01, 0x05, 0x01, 0x00};
  return !memcmp(k.key, key, 16);
}
static bool isLocalSet(const Klv &k) { return k.key[4] == 0x02 && k.key[5] == 0x53; }
static bool isEssence(const Klv &k) { return k.key[4] == 0x01 && k.key[5] == 0x02 && k.key[8] == 0x0d; }
static bool isSoundEssence(const Klv &k) { return isEssence(k) && k.key[12] == 0x16; }

// ---- Metadata ----

// The types of local sets with something to read (byte 14 of their key).
enum { kSourceClip = 0x11, kTimecodeComponent = 0x14 };

// Calls entry(tag, value, length) for every entry of a local set.
template <class F> static void forEachEntry(const std::vector<unsigned char> &set, F &&entry) {
  for (size_t at = 0; at + 4 <= set.size();) {
    const uint16_t tag = be16(&set[at]), length = be16(&set[at + 2]);
    if (at + 4 + length > set.size()) break;
    entry(tag, set.data() + at + 4, length);
    at += 4 + length;
  }
}

// A property of a local set: its usual tag and its UL.
struct Property {
  uint16_t tag;
  unsigned char ul[16];
};

static const Property kTimecodeStart = {
    0x1501, {0x06, 0x0e, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x02, 0x07, 0x02, 0x01, 0x03, 0x01, 0x05, 0x00, 0x00}};
static const Property kTimecodeBase = {
    0x1502, {0x06, 0x0e, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x01, 0x04, 0x04, 0x01, 0x01, 0x02, 0x06, 0x00, 0x00}};
static const Property kClipStart = {
    0x1201, {0x06, 0x0e, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x02, 0x07, 0x02, 0x01, 0x01, 0x04, 0x00, 0x00, 0x00}};
static const Property kSampleRate = {
    0x3D03, {0x06, 0x0e, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x05, 0x04, 0x02, 0x03, 0x01, 0x01, 0x01, 0x00, 0x00}};
static const Property kChannelCount = {
    0x3D07, {0x06, 0x0e, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x05, 0x04, 0x02, 0x01, 0x01, 0x04, 0x00, 0x00, 0x00}};
static const Property kBitDepth = {
    0x3D01, {0x06, 0x0e, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x04, 0x04, 0x02, 0x03, 0x03, 0x04, 0x00, 0x00, 0x00}};

// Collects what the packets of an MXF say about its sound: the primer pack maps local tags to ULs, the header metadata
// sets give the format and timecode, and the sound essence packets give where the samples are.
class MxfSound {
public:
  void addPrimer(const std::vector<unsigned char> &pack);
  void addSet(int type, const std::vector<unsigned char> &set);
  void addEssence(const Klv &packet);

  // Fills `info` with what was collected and sensible defaults for missing values. Returns false with a reason in
  // info->error.
  bool finish(PcmInfo *info);

private:
  bool is(uint16_t tag, const Property &property) const;
  void numberPackets(uint64_t headerBytes, uint64_t frameBytes);

  std::map<uint16_t, std::vector<unsigned char>> primer_; // local tag -> UL
  int64_t timecodeStart_ = 0, clipStart_ = 0;
  int timecodeBase_ = 25;
  int rateNumerator_ = 0, rateDenominator_ = 1;
  int channels_ = 0, bits_ = 0;
  bool compressed_ = false, aes3_ = false;
  std::vector<PcmSeg> packets_;
};

// The primer pack: a count and an entry size, then (local tag, UL) pairs. The first pair of a tag counts.
void MxfSound::addPrimer(const std::vector<unsigned char> &pack) {
  const size_t count = be32(&pack[0]), size = be32(&pack[4]);
  if (size < 18) return;
  for (size_t i = 0; i < count && 8 + (i + 1) * size <= pack.size(); i++) {
    const unsigned char *pair = &pack[8 + i * size];
    primer_.emplace(be16(pair), std::vector<unsigned char>(pair + 2, pair + 18));
  }
}

// True when a tag means a property: by its number, or by the UL the primer gave it, since writers number dynamic tags
// differently. The registry version (byte 7) and the last byte of the UL do not matter.
bool MxfSound::is(uint16_t tag, const Property &property) const {
  if (tag == property.tag) return true;
  const auto found = primer_.find(tag);
  if (found == primer_.end()) return false;
  const unsigned char *ul = found->second.data();
  return !memcmp(ul, property.ul, 7) && !memcmp(ul + 8, property.ul + 8, 7);
}

// Takes over the properties of one set that say something about the sound or the timecode.
void MxfSound::addSet(int type, const std::vector<unsigned char> &set) {
  forEachEntry(set, [&](uint16_t tag, const unsigned char *value, int length) {
    if (type == kTimecodeComponent) {
      if (length == 8 && is(tag, kTimecodeStart)) timecodeStart_ = std::max(timecodeStart_, (int64_t)be64(value));
      if (length == 2 && is(tag, kTimecodeBase)) timecodeBase_ = be16(value);
    } else if (type == kSourceClip) {
      if (length == 8 && is(tag, kClipStart)) clipStart_ = std::max(clipStart_, (int64_t)be64(value));
    } else if (length == 8 && is(tag, kSampleRate)) {
      rateNumerator_ = (int)be32(value);
      rateDenominator_ = (int)be32(value + 4);
    } else if (length == 4 && is(tag, kChannelCount)) channels_ = (int)be32(value);
    else if (length == 4 && is(tag, kBitDepth)) bits_ = (int)be32(value);
  });
}

// A sound essence element: byte 14 is 0x01/0x02 for BWF frame/clip wrapped and 0x03/0x04 for AES3 frame/clip wrapped
// (PCM). Anything else (for example compressed audio) is refused later.
void MxfSound::addEssence(const Klv &packet) {
  const int type = packet.key[14];
  if (type < 0x01 || type > 0x04) compressed_ = true;
  if (type == 0x03 || type == 0x04) aes3_ = true;
  PcmSeg segment;
  segment.offset = packet.valueOffset;
  segment.bytes = packet.len;
  packets_.push_back(segment);
}

// Numbers the sample frames through all packets, each with a header of its own and frames of `frameBytes`.
void MxfSound::numberPackets(uint64_t headerBytes, uint64_t frameBytes) {
  int64_t next = 0;
  for (PcmSeg &segment : packets_) {
    segment.firstFrame = next;
    segment.frames = segment.bytes >= headerBytes ? (int64_t)((segment.bytes - headerBytes) / frameBytes) : 0;
    next += segment.frames;
  }
}

bool MxfSound::finish(PcmInfo *info) {
  auto refuse = [&](const char *reason) {
    info->error = reason;
    return false;
  };
  if (compressed_) return refuse("MXF holds compressed audio");
  if (packets_.empty()) return refuse("no PCM audio found in MXF");
  info->rate = rateDenominator_ ? (int)std::lround((double)rateNumerator_ / rateDenominator_) : 48000;
  info->channels = channels_ ? channels_ : 1;
  info->bits = bits_ ? bits_ : 24;
  info->dataOffset = packets_[0].offset;
  info->dataBytes = packets_[0].bytes;
  info->aes3 = aes3_;
  if (aes3_) {
    // SMPTE 331M: per packet a 4 byte header (flags, sample count, valid channels), then per sample 8 channel slots
    // of 4 bytes with the audio in bits 4..27. It is read as 24 bit.
    info->bits = 24;
    info->aesChannels = 8;
    if (info->channels > info->aesChannels) return refuse("AES3 MXF with more than 8 channels");
    numberPackets(4, (uint64_t)info->aesChannels * 4);
    info->segs = std::move(packets_);
  } else if (packets_.size() > 1) { // frame-wrapped PCM: the packets one after the other, each with a KLV header
    const int frameBytes = info->channels * (info->bits / 8);
    if (frameBytes <= 0) return refuse("MXF audio format not understood");
    numberPackets(0, (uint64_t)frameBytes);
    info->segs = std::move(packets_);
  }

  // Tape timecode plus where this file starts on the tape (the SourceClip edit rate is the audio rate for sound
  // tracks).
  info->timeReference = (timecodeBase_ > 0 ? timecodeStart_ * info->rate / timecodeBase_ : 0) + clipStart_;
  return true;
}

// Reads an MXF file packet by packet. Clip-wrapped PCM is one block; frame-wrapped and AES3 essence become a list of
// segments. Compressed audio is refused. Returns false with a reason in info->error.
bool readMxfInfo(const std::string &path, PcmInfo *info) {
  FilePtr f(openUtf8(path, "rb"));
  if (!f) {
    info->error = "cannot open";
    return false;
  }
  MxfSound sound;
  std::vector<unsigned char> value;
  for (Klv packet; readKlv(f.get(), &packet);) {
    const bool primer = isPrimer(packet) && packet.len >= 8 && packet.len < (1u << 24);
    if (primer || (isLocalSet(packet) && packet.len < (1u << 20))) {
      if (!readValue(f.get(), packet, &value)) break;
      if (primer) sound.addPrimer(value);
      else sound.addSet(packet.key[14], value);
      continue;
    }
    if (isSoundEssence(packet)) sound.addEssence(packet);
    if (!skipValue(f.get(), packet)) break;
  }
  return sound.finish(info);
}

// The start timecode comes from the TimecodeComponent in the header metadata. The search stops at the first essence
// packet, since the header metadata comes before it, and after a generous number of packets.
bool mxfStartTimecode(const std::string &path, double *seconds) {
  FilePtr f(openUtf8(path, "rb"));
  if (!f) return false;
  int64_t start = -1;
  int base = 0, skipped = 0;
  std::vector<unsigned char> value;
  for (Klv packet; readKlv(f.get(), &packet);) {
    if (isEssence(packet) && packet.key[9] == 0x01 && packet.key[10] == 0x03) break;
    if (isLocalSet(packet) && packet.key[14] == kTimecodeComponent && packet.len < (1u << 16)) {
      if (!readValue(f.get(), packet, &value)) break;
      forEachEntry(value, [&](uint16_t tag, const unsigned char *v, int length) {
        if (tag == kTimecodeStart.tag && length == 8) start = std::max(start, (int64_t)be64(v));
        if (tag == kTimecodeBase.tag && length == 2) base = be16(v);
      });
      continue;
    }
    if (++skipped > 200000 || !skipValue(f.get(), packet)) break;
  }
  if (start < 0 || base <= 0) return false;
  *seconds = (double)start / base;
  return true;
}

} // namespace olaaf
