// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reading the waveform overviews of a session in the background (see peaks.h). They are shared between reel tabs, and
// saved on disk so that reading the same media again costs nothing.

#include "peaks.h"

#include <utility>

namespace olaaf {

// Makes one job per media entry of the session (same order, so job i is media i). Media without a file on disk gets
// an empty job.
std::vector<PeakCache::Job> PeakCache::jobsFor(const Session &s) {
  std::vector<Job> jobs;
  for (const Media &m : s.media) {
    Job j;
    if (!m.foundPath.empty() && m.kind != MediaKind::Unknown) { // embedded audio has a file once it was unpacked
      j.path = m.foundPath;
      // The file found decides how it is read (a located file can differ from what the AAF named).
      j.kind = mediaKindOf(m.foundPath);
      if (j.kind == MediaKind::Unknown) j.kind = m.kind;
    }
    jobs.push_back(std::move(j));
  }
  return jobs;
}

// Starts reading the session's media on a background thread. What was read before is used at once.
void PeakCache::start(const Session &s) {
  stop();
  auto jobs = jobsFor(s);
  prefill(jobs);
  stop_ = false;
  busy_ = true;
  th_ = std::thread([this, jobs]() { run(jobs); });
}

// Reads the session's media on the calling thread (for tests).
void PeakCache::runNow(const Session &s) {
  stop();
  auto jobs = jobsFor(s);
  prefill(jobs);
  stop_ = false;
  run(jobs);
}

// Fills the per-media results with everything read before in this dialog (another reel tab, or an earlier showing).
void PeakCache::prefill(const std::vector<Job> &jobs) {
  std::lock_guard<std::mutex> l(mu_);
  peaks_.assign(jobs.size(), nullptr);
  why_.assign(jobs.size(), std::string());
  for (size_t i = 0; i < jobs.size(); i++) {
    if (jobs[i].path.empty()) continue;
    auto p = byPath_.find(jobs[i].path);
    if (p != byPath_.end()) peaks_[i] = p->second;
    auto w = whyByPath_.find(jobs[i].path);
    if (w != whyByPath_.end()) why_[i] = w->second;
  }
}

// Asks the reader thread to stop and waits for it.
void PeakCache::stop() {
  stop_ = true;
  if (th_.joinable()) th_.join();
  busy_ = false;
}

// Reads all jobs that have no result yet: from another media entry with the same file, from disk, or by scanning the
// file. Each finished file bumps the version so that the dialog repaints.
void PeakCache::run(std::vector<Job> jobs) {
  busy_ = true;
  int n = 0;
  {
    std::lock_guard<std::mutex> l(mu_); // only the files not read before count
    for (size_t i = 0; i < jobs.size(); i++)
      if (!jobs[i].path.empty() && !peaks_[i] && why_[i].empty()) n++;
  }
  total_ = n;
  done_ = 0;
  // The same file can feed several media entries: it is read once.
  for (size_t i = 0; i < jobs.size() && !stop_; i++) {
    if (jobs[i].path.empty()) continue;
    {
      std::lock_guard<std::mutex> l(mu_);
      if (peaks_[i] || !why_[i].empty()) continue; // read before (another reel, or the last time this one was shown)
    }
    std::shared_ptr<const PeakOverview> p;
    for (size_t k = 0; k < i; k++)
      if (jobs[k].path == jobs[i].path) {
        std::lock_guard<std::mutex> l(mu_);
        p = peaks_[k];
        break;
      }
    std::string why;
    if (!p) p = loadPeaks(jobs[i].path); // read in an earlier import
    if (!p) {
      p = scanPeaks(jobs[i].path, jobs[i].kind, stop_, &why);
      if (p && !stop_) savePeaks(jobs[i].path, *p);
    }
    if (!p && !stop_) {
      std::lock_guard<std::mutex> l(mu_);
      if (i < why_.size()) why_[i] = why.empty() ? "the file can't be read" : why;
      whyByPath_[jobs[i].path] = why_[i];
    }
    done_++;
    if (!p) continue;
    {
      std::lock_guard<std::mutex> l(mu_);
      peaks_[i] = p;
      byPath_[jobs[i].path] = p;
    }
    version_++;
  }
  busy_ = false;
  version_++;
}

// Returns why a media file gives no waveform ("" when it does or isn't read yet).
std::string PeakCache::why(int media) const {
  std::lock_guard<std::mutex> l(mu_);
  return media >= 0 && media < (int)why_.size() ? why_[(size_t)media] : std::string();
}

// Counts the files that gave no waveform.
int PeakCache::failed() const {
  std::lock_guard<std::mutex> l(mu_);
  int n = 0;
  for (auto &w : why_) n += !w.empty();
  return n;
}

// Returns the overview of a media file, or nullptr.
std::shared_ptr<const PeakOverview> PeakCache::overview(int media) const {
  std::lock_guard<std::mutex> l(mu_);
  return media >= 0 && media < (int)peaks_.size() ? peaks_[(size_t)media] : nullptr;
}

} // namespace olaaf
