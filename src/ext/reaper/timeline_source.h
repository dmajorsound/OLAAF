// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The whole timeline as one REAPER source for listening: every event is read from its file and mixed to stereo with
// its fades and its track's level and pan. REAPER's preview plays it like a file; it has no peaks and is never saved.

#pragma once
#include <vector>

#include "../dialog.h"
#include "api.h"

namespace olaaf {

class TimelineSource : public PCM_source {
public:
  // Opens each file once, however many events use it. Files REAPER cannot read are left out; they are converted only
  // on import. `end` is the length of the timeline in seconds.
  TimelineSource(const std::vector<MixEvent> &events, double end);

  // Closes the files the source opened.
  ~TimelineSource() override;

  // True when no event could be opened, so there is nothing to hear.
  bool empty() const { return events_.empty(); }

  // Mixes the events that fall into the block REAPER asks for. REAPER calls it on its audio thread.
  void GetSamples(PCM_source_transfer_t *block) override;

  // The rest of REAPER's source interface: a fixed stereo source at 48 kHz that cannot be saved or analyzed.
  PCM_source *Duplicate() override { return nullptr; }
  bool IsAvailable() override { return true; }
  const char *GetType() override { return "OLAAFMIX"; }
  bool SetFileName(const char *) override { return false; }
  int GetNumChannels() override { return 2; }
  double GetSampleRate() override { return 48000.0; }
  double GetLength() override { return end_; }
  int PropertiesWindow(HWND) override { return -1; }
  void GetPeakInfo(PCM_source_peaktransfer_t *b) override { b->peaks_out = 0; }
  void SaveState(ProjectStateContext *) override {}
  int LoadState(const char *, ProjectStateContext *) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}

private:
  // One event and its opened file.
  struct Event {
    PCM_source *file;
    MixEvent mix;
  };

  // Adds one event's samples to the block.
  void mixEvent(const Event &event, PCM_source_transfer_t *block);

  std::vector<PCM_source *> files_;
  std::vector<Event> events_; // sorted by their position
  std::vector<ReaSample> buffer_;
  double end_;
};

} // namespace olaaf
