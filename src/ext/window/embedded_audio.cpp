// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Unpacking the audio inside an AAF in the background, for waveforms and listening before the import.
//
// Audio inside the AAF is unpacked on a worker thread, one AAF at a time, so the waveforms and listening work
// before the import. The window takes the unpacked files on its timer (embedPoll).

#include "embedded_audio.h"

#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../dialog.h"
#include "layout.h"
#include "state.h"

namespace olaaf {

// Starts unpacking the next AAF in the queue on a worker thread, unless one is already being unpacked.
static void embedStartNext(State *st) {
  if (st->embedJob || st->embedQueue.empty()) return;
  auto next = st->embedQueue.front();
  st->embedQueue.erase(st->embedQueue.begin());
  std::unique_ptr<State::EmbedJob> j(new State::EmbedJob);
  j->imp = next.first;
  j->dir = next.second;
  const Session &s = j->imp->session();
  for (size_t i = 0; i < s.media.size(); i++)
    if (s.media[i].kind == MediaKind::Embedded && s.media[i].foundPath.empty()) j->media.push_back((int)i);
  State::EmbedJob *jp = j.get();
  j->th = std::thread([jp]() {
    for (int mi : jp->media) {
      if (jp->stop) break;
      std::string p = jp->imp->extractEmbeddedPreview(mi, jp->dir);
      {
        std::lock_guard<std::mutex> l(jp->mu);
        jp->ready.push_back({mi, p});
      }
      jp->done++;
    }
    jp->finished = true;
  });
  st->embedJob = std::move(j);
  if (st->hwnd) SetTimer(st->hwnd, kPeakTimer, 150, NULL);
}

// The window's side, on its timer: unpacked files go into the session, and a finished AAF gets its waveforms.
void embedPoll(State *st) {
  State::EmbedJob *j = st->embedJob.get();
  if (!j) return;
  std::vector<std::pair<int, std::string>> got;
  {
    std::lock_guard<std::mutex> l(j->mu);
    got.swap(j->ready);
  }
  Session &s = j->imp->session();
  for (auto &g : got)
    if (!g.second.empty() && g.first >= 0 && g.first < (int)s.media.size())
      s.media[(size_t)g.first].foundPath = g.second;
  if (!got.empty()) st->mediaRev++;
  if (!j->finished) return;
  { // (the thread may have added its last file after the swap above)
    std::lock_guard<std::mutex> l(j->mu);
    for (auto &g : j->ready)
      if (!g.second.empty() && g.first >= 0 && g.first < (int)s.media.size())
        s.media[(size_t)g.first].foundPath = g.second;
    j->ready.clear();
  }
  if (j->th.joinable()) j->th.join();
  if (!j->stop) j->imp->saveEmbeddedCache(j->dir);
  bool shown = j->imp == st->imp;
  st->embedJob.reset();
  if (shown) {
    st->peaks.start(st->imp->session());
    st->peakSeen = -1;
  }
  embedStartNext(st);
}

// Stops unpacking (one AAF, or all with nullptr) and waits for the file being unpacked.
void embedCancel(State *st, Importer *imp) {
  for (size_t i = st->embedQueue.size(); i-- > 0;)
    if (!imp || st->embedQueue[i].first == imp) st->embedQueue.erase(st->embedQueue.begin() + (long)i);
  if (st->embedJob && (!imp || st->embedJob->imp == imp)) {
    st->embedJob->stop = true;
    if (st->embedJob->th.joinable()) st->embedJob->th.join();
    st->embedJob->finished = true;
    embedPoll(st); // what is unpacked so far is kept (the import copies it)
  }
  if (imp) st->embedAsked.erase(imp);
}

// When the shown AAF has audio inside: uses an earlier unpacking, or asks (once per AAF).
// Why (2026-11-25, 0.7.8, commit 07c5c8e): OLAAF asks once per AAF whether to unpack its audio for waveforms and
// listening, or to show the events only.
void embedCheck(State *st) {
  if (!st->host || !st->host->embeddedDir || st->embedAsked.count(st->imp)) return;
  if (st->imp->embeddedCount() == 0) return;
  st->embedAsked.insert(st->imp);
  st->mediaRev++;
  if (st->imp->loadEmbeddedCache(st->host->embeddedDir(st->imp->session().aafPath))) {
    st->peaks.start(st->imp->session());
    st->peakSeen = -1;
    return;
  }
  st->embedAsk = true;
}

// The answer to that question: unpack now in the background, or show the items only and unpack on import.
void embedAnswer(State *st, bool load) {
  st->embedAsk = false;
  if (load && st->host && st->host->embeddedDir) {
    st->embedQueue.push_back({st->imp, st->host->embeddedDir(st->imp->session().aafPath)});
    embedStartNext(st);
    st->tip = "Unpacking the AAF's audio in the background: waveforms and listening follow when it is done.";
  } else st->tip = "Items only: the AAF's audio is unpacked on import.";
}

} // namespace olaaf
