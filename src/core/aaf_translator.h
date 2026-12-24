// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Turns what libAAF found in an opened AAF into the session model (model.h). Used by AafFile::load only.

#pragma once
#include "model.h"

#include <map>
#include <string>

extern "C" {
#include <libaaf.h>
}

namespace olaaf {

// Fills one session from one opened AAF: general information, media, video, markers and tracks, in that order, because
// the clips refer to the media.
class AafTranslator {
public:
  AafTranslator(AAF_Iface *aaf, Session &session) : aaf_(aaf), s_(session) {}

  // Translates everything. `path` is the AAF's own path, which also names a composition without a name.
  void run(const std::string &path);

private:
  // The parts of the session, one function each.
  void readGeneral(const std::string &path);
  void readMedia();
  void readVideo();
  void readMarkers();
  void readTracks();

  // The parts of one track.
  Track readTrack(aafiAudioTrack *source) const;
  std::string trackName(const aafiAudioTrack *source) const;
  void readTrackLevels(const aafiAudioTrack *source, Track &track) const;
  void readClips(aafiAudioTrack *source, Track &track) const;
  Clip readClip(aafiAudioClip *source, const aafRational_t *editRate) const;
  void readSources(aafiAudioClip *source, Clip &clip) const;

  // Returns the composition's start in the edit units of a track. libAAF counts positions from there.
  aafPosition_t startIn(aafRational_t *editRate) const;

  AAF_Iface *aaf_;
  Session &s_;
  std::map<const aafiAudioEssenceFile *, int> mediaIndex_; // libAAF's media file -> its index in the session
};

} // namespace olaaf
