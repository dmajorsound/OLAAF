// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Finds the start timecode of a video file: MXF (see mxf_reader.h) or QuickTime / MP4.

#include "audiofile.h"

#include <cstring>
#include <vector>

#include "file_bytes.h"
#include "mxf_reader.h"
#include "util.h"

namespace olaaf {

// Loads the moov box, which describes the tracks, into memory. It is at the top level of the file; boxes above 64 MB
// are not read. Returns false if there is none.
static bool readMoov(FILE *f, std::vector<unsigned char> *moov) {
  fseek64(f, 0, SEEK_END);
  const int64_t fileSize = ftell64(f);
  for (int64_t at = 0; at + 8 <= fileSize;) {
    unsigned char head[16];
    fseek64(f, at, SEEK_SET);
    if (fread(head, 1, 8, f) != 8) return false;
    uint64_t size = be32(head);
    uint64_t headSize = 8;
    if (size == 1) { // a 64-bit size follows
      if (fread(head + 8, 1, 8, f) != 8) return false;
      size = be64(head + 8);
      headSize = 16;
    } else if (size == 0) size = (uint64_t)(fileSize - at); // to the end of the file
    if (size < headSize || size > (uint64_t)(fileSize - at)) return false;
    if (!memcmp(head + 4, "moov", 4)) {
      if (size == headSize || size - headSize > (64u << 20)) return false;
      moov->resize((size_t)(size - headSize));
      return fread(moov->data(), 1, moov->size(), f) == moov->size();
    }
    at += (int64_t)size;
  }
  return false;
}

// Calls box(type, start, end) for every box inside [from, to) of `data`; start and end enclose its content.
template <class F> static void forEachBox(const std::vector<unsigned char> &data, size_t from, size_t to, F &&box) {
  while (from + 8 <= to) {
    uint64_t size = be32(&data[from]);
    size_t head = 8;
    if (size == 1 && from + 16 <= to) {
      size = be64(&data[from + 8]);
      head = 16;
    }
    if (size < head || size > to - from) break;
    box((const char *)&data[from + 4], from + head, from + (size_t)size);
    from += (size_t)size;
  }
}

// What a track says about its timecode.
struct TimecodeTrack {
  bool isTimecode = false;
  uint32_t timeScale = 0, frameDuration = 0;
  uint64_t offset32 = 0, offset64 = 0; // where its first sample is in the file, from the box with 32 or 64 bits

  // Reads the boxes in [from, to): the handler type, the timecode sample description and the first chunk offset, also
  // from the boxes nested in mdia, minf and stbl.
  void read(const std::vector<unsigned char> &data, size_t from, size_t to) {
    forEachBox(data, from, to, [&](const char *type, size_t a, size_t b) {
      auto is = [type](const char *name) { return !memcmp(type, name, 4); };
      if (is("mdia") || is("minf") || is("stbl")) read(data, a, b);
      else if (is("hdlr") && a + 12 <= b) isTimecode = isTimecode || !memcmp(&data[a + 8], "tmcd", 4);
      else if (is("stsd") && a + 8 + 16 + 17 <= b) {
        const size_t entry = a + 8; // the first sample description: size, format, 8 more bytes, then its values
        if (memcmp(&data[entry + 4], "tmcd", 4)) return;
        timeScale = be32(&data[entry + 24]);
        frameDuration = be32(&data[entry + 28]);
      } else if (is("stco") && a + 12 <= b && be32(&data[a + 4]) > 0) {
        offset32 = be32(&data[a + 8]);
      } else if (is("co64") && a + 16 <= b && be32(&data[a + 4]) > 0) {
        offset64 = be64(&data[a + 8]);
      }
    });
  }
};

// QuickTime / MP4: the first sample of the timecode track is the number of the start frame.
static bool movStartTimecode(const std::string &path, double *seconds) {
  FilePtr f(openUtf8(path, "rb"));
  std::vector<unsigned char> moov;
  if (!f || !readMoov(f.get(), &moov)) return false;
  bool found = false;
  forEachBox(moov, 0, moov.size(), [&](const char *type, size_t a, size_t b) {
    if (found || memcmp(type, "trak", 4)) return;
    TimecodeTrack track;
    track.read(moov, a, b);
    if (!track.isTimecode || !track.timeScale || !track.frameDuration) return;
    unsigned char frame[4];
    fseek64(f.get(), (int64_t)(track.offset64 ? track.offset64 : track.offset32), SEEK_SET);
    if (fread(frame, 1, 4, f.get()) != 4) return;
    *seconds = (double)be32(frame) * track.frameDuration / track.timeScale;
    found = true;
  });
  return found;
}

// Chooses the reader by the file extension. Other formats have no timecode OLAAF can read.
bool videoStartTimecode(const std::string &path, double *seconds) {
  const std::string ext = lower(fileExt(path));
  if (ext == "mxf") return mxfStartTimecode(path, seconds);
  if (ext == "mov" || ext == "mp4" || ext == "m4v") return movStartTimecode(path, seconds);
  return false;
}

} // namespace olaaf
