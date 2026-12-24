// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The waveform overviews of the import dialog: a background thread reads every linked or unpacked PCM file once (WAV,
// AIFF, MXF).

#pragma once
#include "peak_overview.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace olaaf {

// The waveform overviews of all media of the dialog's session, read in the background and also kept on disk so that
// the next import of the same files is quick.
class PeakCache {
public:
  ~PeakCache() { stop(); }

  // Starts reading all found media of the session in the background.
  void start(const Session &s);

  // Same, but on the calling thread (tests).
  void runNow(const Session &s);

  // Stops the background reading and waits for it.
  void stop();

  // Bumps every time another file is ready: repaint when it changes.
  int version() const { return version_.load(); }

  // True while files are still being read.
  bool busy() const { return busy_.load(); }

  // Files read so far and files to read (for "Creating waveforms").
  int done() const { return done_.load(); }
  int total() const { return total_.load(); }

  // Returns why the waveform of this media can't be shown ("" if it can, or isn't read yet).
  std::string why(int media) const;

  // Returns how many found files gave no waveform.
  int failed() const;

  // Shows a made-up progress, for the layout tests.
  void fakeProgress(int done, int total) {
    busy_ = true;
    done_ = done;
    total_ = total;
  }

  // Returns the overview of a media file, or nullptr when it has none (yet).
  std::shared_ptr<const PeakOverview> overview(int media) const;

private:
  // One file to read. An empty path means nothing to read.
  struct Job {
    std::string path;
    MediaKind kind = MediaKind::Unknown;
  };

  static std::vector<Job> jobsFor(const Session &s);

  // Fills peaks_ and why_ with what was read before.
  void prefill(const std::vector<Job> &jobs);

  // Reads all jobs, on the background thread.
  void run(std::vector<Job> jobs);

  mutable std::mutex mu_;
  std::vector<std::shared_ptr<const PeakOverview>> peaks_;
  std::vector<std::string> why_; // why a found file gives no waveform ("" = fine or not read yet)

  // Every file read in this dialog, by path: switching reel tabs doesn't read them again.
  std::map<std::string, std::shared_ptr<const PeakOverview>> byPath_;
  std::map<std::string, std::string> whyByPath_;

  std::thread th_;
  std::atomic<bool> stop_{false}, busy_{false};
  std::atomic<int> version_{0}, done_{0}, total_{0};
};

} // namespace olaaf
