// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The one preview voice (see preview.h).

#include "preview.h"

#include <algorithm>
#include <memory>

#include "api.h"
#include "timeline_source.h"

namespace olaaf {
namespace preview {

// A mix that plays: REAPER's register for it, which it holds from start to end. The register carries its own lock
// (a critical section on Windows, a mutex elsewhere), because REAPER moves the position on its audio thread.
class Voice {
public:
  Voice(std::unique_ptr<TimelineSource> mix, double start, bool wholeTimeline)
      : mix_(std::move(mix)), wholeTimeline_(wholeTimeline) {
#ifdef _WIN32
    InitializeCriticalSection(&register_.cs);
#else
    pthread_mutex_init(&register_.mutex, NULL);
#endif
    register_.src = mix_.get();
    register_.m_out_chan = 0;
    register_.curpos = start;
    register_.loop = false;
    register_.volume = 1.0;
    PlayPreview(&register_);
  }

  ~Voice() {
    StopPreview(&register_);
#ifdef _WIN32
    DeleteCriticalSection(&register_.cs);
#else
    pthread_mutex_destroy(&register_.mutex);
#endif
  }

  Voice(const Voice &) = delete;
  Voice &operator=(const Voice &) = delete;

  // Returns the position in seconds.
  double position() {
#ifdef _WIN32
    EnterCriticalSection(&register_.cs);
    const double seconds = register_.curpos;
    LeaveCriticalSection(&register_.cs);
#else
    pthread_mutex_lock(&register_.mutex);
    const double seconds = register_.curpos;
    pthread_mutex_unlock(&register_.mutex);
#endif
    return seconds;
  }

  // True when the position is at the end. An event stops a millisecond early, so it never plays into silence.
  bool atEnd(double position) const {
    const double length = mix_->GetLength();
    return position >= length || (!wholeTimeline_ && length > 0 && position >= length - 0.001);
  }

private:
  std::unique_ptr<TimelineSource> mix_;
  preview_register_t register_{};
  const bool wholeTimeline_;
};

// The voice that plays; empty when stopped.
static std::unique_ptr<Voice> g_voice;

void stop() { g_voice.reset(); }

// Plays a mix in place of whatever played. Returns false if it holds nothing to hear.
static bool playMix(const std::vector<MixEvent> &events, double start, double end, bool wholeTimeline) {
  std::unique_ptr<TimelineSource> mix(new TimelineSource(events, end));
  stop();
  if (mix->empty()) return false;
  g_voice.reset(new Voice(std::move(mix), start, wholeTimeline));
  return true;
}

bool play(const std::vector<PreviewPart> &parts) {
  if (parts.empty()) return false;
  std::vector<MixEvent> events;
  for (const PreviewPart &part : parts) {
    MixEvent event;
    event.path = part.path;
    event.len = part.length;
    event.offset = part.offset;
    event.gain = part.gain;
    event.side = part.side;
    event.chan = part.chan;
    events.push_back(event);
  }
  return playMix(events, 0, parts[0].length, false);
}

bool playTimeline(const std::vector<MixEvent> &events, double start, double end) {
  return playMix(events, start, end, true);
}

double position() {
  if (!g_voice) return -1;
  const double seconds = g_voice->position();
  if (g_voice->atEnd(seconds)) {
    stop();
    return -1;
  }
  return std::max(0.0, seconds);
}

} // namespace preview
} // namespace olaaf
