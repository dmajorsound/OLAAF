// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The mix for listening (see timeline_source.h).

#include "timeline_source.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace olaaf {

TimelineSource::TimelineSource(const std::vector<MixEvent> &events, double end) : end_(end) {
  std::map<std::string, PCM_source *> opened; // nullptr: REAPER can't read it (it is converted on import)
  for (const MixEvent &event : events) {
    auto found = opened.find(event.path);
    if (found == opened.end()) {
      PCM_source *file = PCM_Source_CreateFromFileEx(event.path.c_str(), true);
      if (file) files_.push_back(file);
      found = opened.emplace(event.path, file).first;
    }
    if (found->second) events_.push_back({found->second, event});
  }

  // In the order of their positions, a block can stop at the first event that starts after it.
  std::stable_sort(events_.begin(), events_.end(),
                   [](const Event &a, const Event &b) { return a.mix.pos < b.mix.pos; });
}

TimelineSource::~TimelineSource() {
  for (PCM_source *file : files_) delete file;
}

void TimelineSource::GetSamples(PCM_source_transfer_t *block) {
  if (block->nch <= 0 || block->length <= 0 || block->samplerate <= 0) return;
  std::fill(block->samples, block->samples + block->nch * block->length, 0.0);
  const double from = block->time_s, to = from + block->length / block->samplerate;
  for (const Event &event : events_) {
    if (event.mix.pos >= to) break;
    if (event.mix.pos + event.mix.len > from) mixEvent(event, block);
  }
  block->samples_out = block->length;
}

// The left and right output of one moment of an event.
struct StereoSample {
  double left, right;
};

// Picks the outputs from the file's channels at one moment, as the AAF says: one channel of the file (channel 2 of a
// stereo file is its right side) goes to one side or both, a stereo file keeps its sides or has them exchanged.
static StereoSample pickSides(const MixEvent &e, const ReaSample *in, int channels) {
  const bool single = e.chan >= 0 && e.chan < channels;
  const double one = single ? in[e.chan] : in[0];
  if (e.side == 1) return {one, 0};
  if (e.side == 2) return {0, one};
  if (single || channels == 1) return {one, one};
  if (e.side == 3) return {in[1], in[0]};
  return {in[0], in[1]};
}

// Returns the gain of the event's fades `time` seconds into it.
static double fadesAt(const MixEvent &e, double time) {
  double gain = 1.0;
  if (e.fadeIn > 0 && time < e.fadeIn) gain *= time / e.fadeIn;
  if (e.fadeOut > 0 && e.len - time < e.fadeOut) gain *= std::max(0.0, (e.len - time) / e.fadeOut);
  return gain;
}

// The value of a track's fader or pan at a time: its automation, or the constant value without one.
static double automationAt(const std::shared_ptr<const Envelope> &envelope, double time, double constant) {
  return envelope ? envelopeAt(*envelope, time, constant) : constant;
}

// Reads the event's samples from its file in one go and adds them with its gain, fades, channel choice and pan.
void TimelineSource::mixEvent(const Event &event, PCM_source_transfer_t *block) {
  const MixEvent &e = event.mix;
  const double rate = block->samplerate, blockStart = block->time_s;
  const int first = std::max(0, (int)std::ceil((e.pos - blockStart) * rate));
  const int last = std::min(block->length, (int)std::floor((e.pos + e.len - blockStart) * rate));
  if (last <= first) return;
  const int frames = last - first, channels = std::max(1, std::min(8, event.file->GetNumChannels()));
  const double start = blockStart + first / rate, end = blockStart + last / rate;

  buffer_.resize((size_t)frames * channels);
  PCM_source_transfer_t part{};
  part.time_s = e.offset + (start - e.pos);
  part.samplerate = rate;
  part.nch = channels;
  part.length = frames;
  part.samples = buffer_.data();
  event.file->GetSamples(&part);

  // The track's level and pan at both ends of this stretch (automation), in a straight line in between. The volume
  // automation holds the level itself, as OLAAF reads it from the AAF.
  const double volStart = automationAt(e.volEnv, start, e.vol), volEnd = automationAt(e.volEnv, end, e.vol);
  const double panStart = automationAt(e.panEnv, start, e.pan), panEnd = automationAt(e.panEnv, end, e.pan);
  for (int i = 0; i < std::min(part.samples_out, frames); i++) {
    const double share = (double)i / frames;
    const double gain = e.gain * (volStart + (volEnd - volStart) * share) * fadesAt(e, start + i / rate - e.pos);
    const double pan = std::max(-1.0, std::min(1.0, panStart + (panEnd - panStart) * share));
    StereoSample s = pickSides(e, buffer_.data() + (size_t)i * channels, channels);

    // Balance, as REAPER's default pan: the other side goes down.
    if (pan < 0) s.right *= 1.0 + pan;
    else s.left *= 1.0 - pan;

    ReaSample *out = block->samples + (size_t)(first + i) * block->nch;
    out[0] += s.left * gain;
    if (block->nch > 1) out[1] += s.right * gain;
  }
}

} // namespace olaaf
