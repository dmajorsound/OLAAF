// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Translates libAAF's results into the session model. libAAF does the hard work of walking the AAF's object tree and
// resolving Pro Tools, Media Composer, Resolve and Premiere specifics; this file only turns edit units, normalized
// automation times and transitions into seconds, REAPER fade shapes and the plain structs of model.h.

#include "aaf_translator.h"
#include "envelope.h"
#include "util.h"

#include <algorithm>
#include <utility>

namespace olaaf {

// ---- Conversions ----

// Returns an AAF rational number as a double, or 0 for a missing value or a zero denominator.
static double toDouble(const aafRational_t *r) {
  return (r && r->denominator) ? (double)r->numerator / (double)r->denominator : 0.0;
}

// Converts a position or length in edit units (frames or samples, depending on the track) into seconds.
static double toSeconds(aafPosition_t units, const aafRational_t *editRate) {
  const double rate = toDouble(editRate);
  return rate > 0 ? (double)units / rate : 0.0;
}

// Returns a C string as a std::string, "" for a missing one.
static std::string text(const char *s) { return s ? s : ""; }

// Maps libAAF's interpolation flags to the nearest REAPER fade shape (see Fade in model.h). Linear is exact; the other
// curves are approximations.
static int fadeShape(uint32_t flags) {
  if (flags & AAFI_INTERPOL_LINEAR) return 0;
  if (flags & (AAFI_INTERPOL_POWER | AAFI_INTERPOL_LOG)) return 1;
  if (flags & AAFI_INTERPOL_BSPLINE) return 5;
  return 0;
}

// Turns a libAAF fade or crossfade into the fade of one clip end. A missing transition leaves the fade as it is.
static void readFade(const aafiTransition *transition, const aafRational_t *editRate, Fade &fade) {
  if (!transition) return;
  fade.len = toSeconds(transition->len, editRate);
  fade.shape = fadeShape(transition->flags);
}

// True when a gain or pan is one fixed value.
static bool isConstant(const aafiAudioGain *gain) {
  return gain && (gain->flags & AAFI_AUDIO_GAIN_CONSTANT) && gain->value;
}

// True when a gain or pan is automated.
static bool isAutomated(const aafiAudioGain *gain) { return gain && (gain->flags & AAFI_AUDIO_GAIN_VARIABLE); }

// Turns automation into an envelope. libAAF gives the times normalized (0..1) over `length` seconds from `start`.
static Envelope toEnvelope(const aafiAudioGain *gain, double start, double length) {
  Envelope envelope;
  envelope.reserve(gain->pts_cnt);
  for (unsigned i = 0; i < gain->pts_cnt; i++)
    envelope.push_back({start + toDouble(&gain->time[i]) * length, toDouble(&gain->value[i])});
  return envelope;
}

// Converts an AAF pan (0 = left, 0.5 = center, 1 = right) into REAPER's -1..1.
static double toPan(double aafPan) { return aafPan * 2.0 - 1.0; }

// Guesses the kind of a linked media file from the extension in its URI.
static MediaKind kindFromUri(const std::string &uri) {
  const std::string ext = lower(fileExt(uri));
  if (ext == "wav" || ext == "bwf" || ext == "wave") return MediaKind::Wav;
  if (ext == "aif" || ext == "aiff" || ext == "aifc") return MediaKind::Aiff;
  if (ext == "mxf") return MediaKind::Mxf;
  return MediaKind::Unknown;
}

// ---- The session ----

void AafTranslator::run(const std::string &path) {
  readGeneral(path);
  readMedia();
  readVideo();
  readMarkers();
  readTracks();
}

aafPosition_t AafTranslator::startIn(aafRational_t *editRate) const {
  return aafi_convertUnit(aaf_->compositionStart, aaf_->compositionStart_editRate, editRate);
}

// Reads the names, the editor that wrote the file, frame rate, sample rate and the composition's range.
void AafTranslator::readGeneral(const std::string &path) {
  s_.aafPath = path;
  s_.name = aaf_->compositionName ? aaf_->compositionName : baseName(path);
  if (aaf_->aafd) {
    const auto &writer = aaf_->aafd->Identification;
    s_.company = text(writer.CompanyName);
    s_.product = text(writer.ProductName);
    s_.version = text(writer.ProductVersionString);
  }
  if (aaf_->Timecode) {
    s_.fps = aaf_->Timecode->fps ? aaf_->Timecode->fps : 25;
    s_.dropFrame = aaf_->Timecode->drop != 0;
  }
  if (aaf_->Audio) {
    s_.sampleRate = aaf_->Audio->samplerate ? (int)aaf_->Audio->samplerate : 48000;
    s_.bits = aaf_->Audio->samplesize ? aaf_->Audio->samplesize : 24;
  }
  s_.start = toSeconds(aaf_->compositionStart, aaf_->compositionStart_editRate);
  s_.end = s_.start + toSeconds(aaf_->compositionLength, aaf_->compositionLength_editRate);
}

// Reads one entry per audio essence (a linked file or audio embedded in the AAF).
void AafTranslator::readMedia() {
  aafiAudioEssenceFile *file = nullptr;
  AAFI_foreachAudioEssenceFile(aaf_, file) {
    Media m;
    m.name = text(file->name);
    m.originalUri = text(file->original_file_path);
    m.foundPath = text(file->usable_file_path);
    m.kind = file->is_embedded ? MediaKind::Embedded : kindFromUri(m.originalUri);
    m.channels = file->channels ? file->channels : 1;
    m.sampleRate = file->samplerate ? (int)file->samplerate : s_.sampleRate;
    m.bits = file->samplesize ? file->samplesize : s_.bits;
    m.length = file->length;
    // The source mob's origin becomes the BWF time reference (samples since midnight).
    m.timeReference = file->timeReference;
    m.aafEssence = file;
    mediaIndex_[file] = (int)s_.media.size();
    s_.media.push_back(std::move(m));
  }
}

// Reads the video reference: libAAF finds one video clip per video track. A clip without a file is left out.
void AafTranslator::readVideo() {
  if (!aaf_->Video) return;
  aafiVideoTrack *track = nullptr;
  AAFI_foreachVideoTrack(aaf_, track) {
    if (!track->timelineItems || !track->timelineItems->data) continue;
    const aafiVideoClip *clip = (const aafiVideoClip *)track->timelineItems->data;
    if (!clip->Essence) continue;
    VideoClip v;
    v.pos = toSeconds(clip->pos + startIn(track->edit_rate), track->edit_rate);
    v.len = toSeconds(clip->len, track->edit_rate);
    v.srcOffset = toSeconds(clip->essence_offset, track->edit_rate);
    v.name = text(clip->Essence->name);
    v.originalUri = text(clip->Essence->original_file_path);
    v.foundPath = text(clip->Essence->usable_file_path);
    if (!v.originalUri.empty()) s_.video.push_back(std::move(v));
  }
}

// Reads the markers with their color.
void AafTranslator::readMarkers() {
  // AAF colors come with 8 or 16 bits per component.
  auto to8Bit = [](uint16_t v) { return (uint32_t)(v > 255 ? v >> 8 : v); };

  aafiMarker *marker = nullptr;
  AAFI_foreachMarker(aaf_, marker) {
    Marker m;
    m.pos = toSeconds(marker->start + startIn(marker->edit_rate), marker->edit_rate);
    m.len = toSeconds(marker->length, marker->edit_rate);
    m.name = text(marker->name);
    m.comment = text(marker->comment);
    const uint16_t *rgb = marker->RGBColor;
    m.color = (to8Bit(rgb[0]) << 16) | (to8Bit(rgb[1]) << 8) | to8Bit(rgb[2]);
    s_.markers.push_back(std::move(m));
  }
}

// Reads the audio tracks with their clips.
void AafTranslator::readTracks() {
  aafiAudioTrack *track = nullptr;
  AAFI_foreachAudioTrack(aaf_, track) s_.tracks.push_back(readTrack(track));
}

// ---- One track ----

Track AafTranslator::readTrack(aafiAudioTrack *source) const {
  Track t;
  t.name = trackName(source);
  t.channels = (source->format >= 1 && source->format <= 8) ? source->format : 0; // 0: its clips decide
  readTrackLevels(source, t);
  readClips(source, t);
  return t;
}

// Returns a track's name without trailing blanks, which would make otherwise equal names differ (and break .L / .R
// pairing). Unnamed tracks get a name with their number.
std::string AafTranslator::trackName(const aafiAudioTrack *source) const {
  std::string name = text(source->name);
  while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
  if (!name.empty()) return name;

  // Why (2026-11-24, commit 0d1324b): Media Composer often leaves track names empty; naming them as the editor shows
  // them (A1, A2 ...) keeps them recognizable.
  const bool avid =
      s_.product.find("Media Composer") != std::string::npos || s_.company.find("Avid") != std::string::npos;
  return (avid ? "A" : "Audio ") + std::to_string(source->number);
}

// Reads a track's fader and pan, each either fixed or automated over the length of the track.
void AafTranslator::readTrackLevels(const aafiAudioTrack *source, Track &track) const {
  const double start = toSeconds(startIn(source->edit_rate), source->edit_rate);
  const double length = toSeconds(source->current_pos, source->edit_rate);

  if (isConstant(source->gain)) track.volume = toDouble(&source->gain->value[0]);
  if (isAutomated(source->gain)) track.volEnv = toEnvelope(source->gain, start, length);

  if (isConstant(source->pan)) {
    track.pan = toPan(toDouble(&source->pan->value[0]));
  } else if (isAutomated(source->pan)) {
    track.panEnv = toEnvelope(source->pan, start, length);
    for (GainPoint &p : track.panEnv) p.gain = toPan(p.gain);
  }
}

// Walks a track's items in order. A crossfade between two clips is the fade-out of the one before it and the fade-in
// of the one after it.
void AafTranslator::readClips(aafiAudioTrack *source, Track &track) const {
  const aafPosition_t start = startIn(source->edit_rate);
  const aafiTransition *crossfade = nullptr; // still waiting for the clip after it
  int widest = 0;

  aafiTimelineItem *item = nullptr;
  AAFI_foreachTrackItem(source, item) {
    if (const aafiTransition *transition = aafi_timelineItemToCrossFade(item)) {
      if (!(transition->flags & AAFI_TRANS_XFADE)) continue;
      crossfade = transition;
      if (!track.clips.empty()) readFade(crossfade, source->edit_rate, track.clips.back().fadeOut);
      continue;
    }
    aafiAudioClip *audio = aafi_timelineItemToAudioClip(item);
    if (!audio) continue;

    Clip clip = readClip(audio, source->edit_rate);
    clip.pos = toSeconds(audio->pos + start, source->edit_rate);
    // The clip's own fades win over the crossfade before it.
    readFade(crossfade, source->edit_rate, clip.fadeIn);
    crossfade = nullptr;
    readFade(aafi_getFadeIn(audio), source->edit_rate, clip.fadeIn);
    readFade(aafi_getFadeOut(audio), source->edit_rate, clip.fadeOut);

    widest = std::max(widest, audio->channels > 0 ? (int)audio->channels : (int)clip.sources.size());
    track.clips.push_back(std::move(clip));
  }

  // The widest clip decides the channel count of a track that did not state one.
  if (track.channels == 0) track.channels = std::max(widest, 1);
}

// Reads one clip without its position and fades, which depend on its neighbors.
Clip AafTranslator::readClip(aafiAudioClip *source, const aafRational_t *editRate) const {
  Clip clip;
  clip.len = toSeconds(source->len, editRate);
  clip.srcOffset = toSeconds(source->essence_offset, editRate);
  clip.mute = source->mute != 0;
  if (isConstant(source->gain)) clip.gain = toDouble(&source->gain->value[0]);
  if (isAutomated(source->automation)) clip.gainEnv = toEnvelope(source->automation, 0, clip.len);

  readSources(source, clip);
  if (source->subClipName) clip.name = source->subClipName;
  else if (!clip.sources.empty() && clip.sources[0].media >= 0)
    clip.name = s_.media[(size_t)clip.sources[0].media].name;
  return clip;
}

// Reads one source per clip channel: which media file and which of its channels.
void AafTranslator::readSources(aafiAudioClip *source, Clip &clip) const {
  aafiAudioEssencePointer *pointer = nullptr;
  AAFI_foreachEssencePointer(source->essencePointerList, pointer) {
    const auto found = mediaIndex_.find(pointer->essenceFile);
    Source src;
    src.media = found != mediaIndex_.end() ? found->second : -1;
    src.channel = (int)pointer->essenceChannel;
    clip.sources.push_back(src);
  }

  // A stereo (or multichannel) clip that points once at a file with that many channels means the whole file, not its
  // first channel (some editors write it so).
  if (clip.sources.size() != 1 || source->channels <= 1) return;
  Source &only = clip.sources[0];
  if (only.media >= 0 && only.channel <= 1 && s_.media[(size_t)only.media].channels == source->channels)
    only.channel = 0;
}

} // namespace olaaf
