// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Waveform overviews for the import dialog. A background thread reads every linked PCM file once (WAV, AIFF, MXF) and
// keeps the absolute peak per block of 256 frames, plus a coarser level (x 64) for zoomed-out views. PcmReader reads
// short stretches of samples for the stereo meter.

#pragma once
#include "audiofile.h"

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace olaaf {

struct Session;

// Reads short stretches of a PCM file (WAV, AIFF, MXF) as floats, for the stereo meter.
class PcmReader {
public:
  PcmReader() = default;
  PcmReader(const PcmReader &) = delete;
  PcmReader &operator=(const PcmReader &) = delete;
  ~PcmReader() { close(); }

  // Opens a file (the same file again is a no-op). False if it isn't a readable PCM file.
  bool open(const std::string &path);

  // Closes the file.
  void close();
  bool isOpen() const { return file_.isOpen(); }
  int channels() const { return channels_; }
  int rate() const { return rate_; }

  // Reads n frames of one channel (0-based) from `time` seconds into out, with silence outside the file.
  void read(double time, int channel, int n, std::vector<float> &out);

private:
  PcmFile file_;
  std::string path_;
  int channels_ = 0, rate_ = 0, bits_ = 0;
  bool float_ = false, big_ = false, aiff8_ = false;
  int64_t frames_ = 0;
  std::vector<unsigned char> buf_;
};

// The waveform overviews of all media of the dialog's session, read in the background and also kept on disk so that
// the next import of the same files is quick.
class PeakCache {
public:
  // Sets where waveforms are kept between imports (a folder in the session's temp folder); "" keeps them only in
  // memory.
  static void setDiskFolder(const std::string &dir);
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

  // Returns the highest absolute level (0..1) of one channel (0-based) of a media file between two source times in
  // seconds, or -1 if this file has no overview (yet).
  float peak(int media, int channel, double t0, double t1) const;

  // Returns the channel count of a media file's overview, 0 if it has none.
  int channels(int media) const;

private:
  // One file to read: its path and how to read it.
  struct Job {
    std::string path;
    int kind = 0; // 0 wav, 1 aiff, 2 mxf
  };

  // The overview of one file: one byte (0..255) per block and channel, at two resolutions.
  struct Peaks {
    int channels = 0, rate = 0;
    std::vector<unsigned char> fine, coarse; // interleaved per channel
    size_t blocks = 0, coarseBlocks = 0;
  };

  // Internal steps: reading all jobs, the disk cache, scanning one file, and the job list for a session.
  void run(std::vector<Job> jobs);
  static std::shared_ptr<Peaks> loadDisk(const std::string &path);
  static void saveDisk(const std::string &path, const Peaks &p);
  static std::shared_ptr<Peaks> scan(const Job &j, const std::atomic<bool> &stop, std::string *why);
  std::vector<Job> jobsFor(const Session &s);

  mutable std::mutex mu_;
  std::vector<std::shared_ptr<Peaks>> peaks_;
  std::vector<std::string> why_; // why a found file gives no waveform ("" = fine or not read yet)

  // Every file read in this dialog, by path: switching reel tabs doesn't read them again.
  std::map<std::string, std::shared_ptr<Peaks>> byPath_;
  std::map<std::string, std::string> whyByPath_;
  void prefill(const std::vector<Job> &jobs); // peaks_ / why_ from what was read before
  std::thread th_;
  std::atomic<bool> stop_{false}, busy_{false};
  std::atomic<int> version_{0}, done_{0}, total_{0};
};

} // namespace olaaf
