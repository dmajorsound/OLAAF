// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Reads an AAF with libAAF and fills the OLAAF session model. libAAF does the hard work of walking the AAF's object
// tree and resolving Pro Tools, Media Composer, Resolve and Premiere specifics; this file only translates its results
// (edit units, normalized automation times, transitions) into seconds, REAPER fade shapes and the plain structs of
// model.h.

#include "aaf_reader.h"
#include "util.h"

#include <cmath>
#include <cstdarg>
#include <cstring>
#include <map>

extern "C" {
#include <libaaf.h>
#include <libaaf/ProTools.h>
}

namespace olaaf {

// Returns an AAF rational number as a double, or 0 for a missing value or a zero denominator.
static double rat(const aafRational_t *r) {
  return (r && r->denominator) ? (double)r->numerator / (double)r->denominator : 0.0;
}

// Converts a position or length in edit units (frames or samples, depending on the track) into seconds.
static double eu2s(aafPosition_t v, const aafRational_t *editRate) {
  double er = rat(editRate);
  return er > 0 ? (double)v / er : 0.0;
}

// Maps libAAF's interpolation flags to the nearest REAPER fade shape (see Fade in model.h).
static int fadeShape(uint32_t flags) {
  // Linear is exact; the other curves are approximations.
  if (flags & AAFI_INTERPOL_LINEAR) return 0;
  if (flags & AAFI_INTERPOL_POWER) return 1;
  if (flags & AAFI_INTERPOL_LOG) return 1;
  if (flags & AAFI_INTERPOL_BSPLINE) return 5;
  return 0;
}

// Guesses the kind of a linked media file from the extension in its URI.
static MediaKind kindFromUri(const std::string &uri) {
  std::string e = lower(fileExt(uri));
  if (e == "wav" || e == "bwf" || e == "wave") return MediaKind::Wav;
  if (e == "aif" || e == "aiff" || e == "aifc") return MediaKind::Aiff;
  if (e == "mxf") return MediaKind::Mxf;
  return MediaKind::Unknown;
}

// Receives libAAF's messages so that errors end up in the session's warnings instead of on the console.
struct LogSink {
  std::vector<std::string> *out;
};

// libAAF's log callback. Only errors are kept, prefixed with "AAF: ", in the warnings the sink points to.
static void logCallback(struct aafLog *log, void *ctxdata, int lib, int type, const char *srcfile, const char *srcfunc,
                        int lineno, const char *msg, void *user) {
  (void)log;
  (void)ctxdata;
  (void)lib;
  (void)srcfile;
  (void)srcfunc;
  (void)lineno;
  LogSink *s = (LogSink *)user;
  if (!s || !s->out || !msg) return;
  if (type == VERB_ERROR) s->out->push_back(std::string("AAF: ") + msg);
}

// Creates an empty reader; the libAAF context is allocated in load().
AafFile::AafFile() {}

// Releases the libAAF context and everything it read.
AafFile::~AafFile() {
  if (aafi_) aafi_release(&aafi_);
}

// Opens the AAF with libAAF and fills the session: general information, media files, video, markers, and the audio
// tracks with their clips, fades, clip gain and automation. Returns false with a readable message in `error` when
// libAAF cannot start or cannot read the file.
bool AafFile::load(const std::string &path, const ReadOptions &opt, Session *s, std::string *error) {
  static LogSink sink;
  sink.out = &s->warnings;

  aafi_ = aafi_alloc(nullptr);
  if (!aafi_) {
    if (error) *error = "Could not start the AAF reader.";
    return false;
  }
  aafi_set_debug(aafi_, VERB_ERROR, 0, nullptr, logCallback, &sink);
  int pt = 0;
  if (opt.proToolsTrueFades) pt |= AAFI_PROTOOLS_OPT_REPLACE_CLIP_FADES;
  if (opt.proToolsRemoveSAE) pt |= AAFI_PROTOOLS_OPT_REMOVE_SAMPLE_ACCURATE_EDIT;
  aafi_set_option_int(aafi_, "protools", pt);
  // Let libAAF look for linked media next to the AAF; OLAAF does its own, wider search afterwards.
  std::string dir = dirName(path);
  aafi_set_option_str(aafi_, "media_location", dir.c_str());

  if (aafi_load_file(aafi_, path.c_str())) {
    if (error) *error = "This file could not be read as AAF.";
    return false;
  }

  // General information: names, the editor that wrote the file, frame rate, sample rate and the composition's range.
  AAF_Iface *a = aafi_;
  s->aafPath = path;
  s->name = a->compositionName ? a->compositionName : baseName(path);
  if (a->aafd && a->aafd->Identification.CompanyName) s->company = a->aafd->Identification.CompanyName;
  if (a->aafd && a->aafd->Identification.ProductName) s->product = a->aafd->Identification.ProductName;
  if (a->aafd && a->aafd->Identification.ProductVersionString)
    s->version = a->aafd->Identification.ProductVersionString;
  if (a->Timecode) {
    s->fps = a->Timecode->fps ? a->Timecode->fps : 25;
    s->dropFrame = a->Timecode->drop != 0;
  }
  if (a->Audio) {
    s->sampleRate = a->Audio->samplerate ? (int)a->Audio->samplerate : 48000;
    s->bits = a->Audio->samplesize ? a->Audio->samplesize : 24;
  }
  s->start = eu2s(a->compositionStart, a->compositionStart_editRate);
  s->end = s->start + eu2s(a->compositionLength, a->compositionLength_editRate);

  // Media: one entry per audio essence (a linked file or audio embedded in the AAF). The map lets clips find their
  // media index below.
  std::map<aafiAudioEssenceFile *, int> mediaIndex;
  aafiAudioEssenceFile *ef = nullptr;
  AAFI_foreachAudioEssenceFile(a, ef) {
    Media m;
    m.name = ef->name ? ef->name : "";
    m.uniqueName = ef->unique_name ? ef->unique_name : m.name;
    m.originalUri = ef->original_file_path ? ef->original_file_path : "";
    if (ef->usable_file_path) m.foundPath = ef->usable_file_path;
    m.kind = ef->is_embedded ? MediaKind::Embedded : kindFromUri(m.originalUri);
    m.channels = ef->channels ? ef->channels : 1;
    m.sampleRate = ef->samplerate ? (int)ef->samplerate : s->sampleRate;
    m.bits = ef->samplesize ? ef->samplesize : s->bits;
    m.length = ef->length;
    // The source mob's origin becomes the BWF time reference (samples since midnight).
    m.timeReference = ef->timeReference;
    m.aafEssence = ef;
    mediaIndex[ef] = (int)s->media.size();
    s->media.push_back(m);
  }

  // Video reference: libAAF reads one video clip per video track. Positions are relative to the composition start,
  // which is added here.
  if (a->Video) {
    aafiVideoTrack *vt = nullptr;
    AAFI_foreachVideoTrack(a, vt) {
      if (!vt->timelineItems || !vt->timelineItems->data) continue;
      aafiVideoClip *vc = (aafiVideoClip *)vt->timelineItems->data;
      aafPosition_t startEU = aafi_convertUnit(a->compositionStart, a->compositionStart_editRate, vt->edit_rate);
      VideoClip v;
      v.pos = eu2s(vc->pos + startEU, vt->edit_rate);
      v.len = eu2s(vc->len, vt->edit_rate);
      v.srcOffset = eu2s(vc->essence_offset, vt->edit_rate);
      if (vc->Essence) {
        v.name = vc->Essence->name ? vc->Essence->name : "";
        v.originalUri = vc->Essence->original_file_path ? vc->Essence->original_file_path : "";
        if (vc->Essence->usable_file_path) v.foundPath = vc->Essence->usable_file_path;
      }
      if (!v.originalUri.empty()) s->video.push_back(v);
    }
  }

  // Markers with their color. AAF colors come with 8 or 16 bits per component.
  aafiMarker *mk = nullptr;
  AAFI_foreachMarker(a, mk) {
    Marker m;
    aafPosition_t startEU = aafi_convertUnit(a->compositionStart, a->compositionStart_editRate, mk->edit_rate);
    m.pos = eu2s(mk->start + startEU, mk->edit_rate);
    m.len = eu2s(mk->length, mk->edit_rate);
    m.name = mk->name ? mk->name : "";
    m.comment = mk->comment ? mk->comment : "";
    auto c8 = [](uint16_t v) { return (uint32_t)(v > 255 ? v >> 8 : v); }; // 8 or 16 bit components
    m.color = (c8(mk->RGBColor[0]) << 16) | (c8(mk->RGBColor[1]) << 8) | c8(mk->RGBColor[2]);
    s->markers.push_back(m);
  }

  // Audio tracks and their clips.
  aafiAudioTrack *tr = nullptr;
  AAFI_foreachAudioTrack(a, tr) {
    Track t;
    t.name = tr->name ? tr->name : "";

    // Trailing blanks would make otherwise equal track names differ (and break .L / .R pairing).
    while (!t.name.empty() && (t.name.back() == ' ' || t.name.back() == '\t')) t.name.pop_back();
    // Unnamed tracks (Media Composer often leaves the slot name empty) get A1, A2 ... as in the editor.
    // Why (2026-11-24, commit 0d1324b): Media Composer often leaves track names empty; naming them as the editor shows
    // them (A1, A2 ...) keeps them recognizable.
    if (t.name.empty()) {
      bool avid =
          s->product.find("Media Composer") != std::string::npos || s->company.find("Avid") != std::string::npos;
      t.name = (avid ? "A" : "Audio ") + std::to_string(tr->number);
    }

    // The track's channel format; 0 means "unknown", which is filled in from its clips at the end.
    t.channels = (tr->format >= 1 && tr->format <= 8) ? tr->format : 0;
    if (tr->gain && (tr->gain->flags & AAFI_AUDIO_GAIN_CONSTANT) && tr->gain->value)
      t.volume = rat(&tr->gain->value[0]);

    aafPosition_t startEU = aafi_convertUnit(a->compositionStart, a->compositionStart_editRate, tr->edit_rate);
    // Track automation: libAAF gives times normalized (0..1) over the track, counted from the composition start.
    double trStart = eu2s(startEU, tr->edit_rate), trLen = eu2s(tr->current_pos, tr->edit_rate);
    if (tr->pan) {
      if ((tr->pan->flags & AAFI_AUDIO_GAIN_CONSTANT) && tr->pan->value)
        t.pan = rat(&tr->pan->value[0]) * 2.0 - 1.0; // AAF 0 = left, 0.5 = center, 1 = right
      else if (tr->pan->flags & AAFI_AUDIO_GAIN_VARIABLE)
        for (unsigned i = 0; i < tr->pan->pts_cnt; i++)
          t.panEnv.push_back({trStart + rat(&tr->pan->time[i]) * trLen, rat(&tr->pan->value[i]) * 2.0 - 1.0});
    }
    if (tr->gain && (tr->gain->flags & AAFI_AUDIO_GAIN_VARIABLE))
      for (unsigned i = 0; i < tr->gain->pts_cnt; i++)
        t.volEnv.push_back({trStart + rat(&tr->gain->time[i]) * trLen, rat(&tr->gain->value[i])});

    // Walk the track's items in order. A crossfade item sets the fade-out of the clip before it and the fade-in of
    // the clip after it.
    aafiTimelineItem *it = nullptr;
    int prev = -1;
    aafiTransition *pendingXfade = nullptr;
    int maxCh = 0;

    AAFI_foreachTrackItem(tr, it) {
      aafiTransition *x = aafi_timelineItemToCrossFade(it);
      if (x) {
        if (x->flags & AAFI_TRANS_XFADE) {
          pendingXfade = x;
          if (prev >= 0) {
            t.clips[prev].fadeOut.len = eu2s(x->len, tr->edit_rate);
            t.clips[prev].fadeOut.shape = fadeShape(x->flags);
          }
        }
        continue;
      }
      aafiAudioClip *c = aafi_timelineItemToAudioClip(it);
      if (!c) continue;

      Clip k;
      k.pos = eu2s(c->pos + startEU, tr->edit_rate);
      k.len = eu2s(c->len, tr->edit_rate);
      k.srcOffset = eu2s(c->essence_offset, tr->edit_rate);
      k.mute = c->mute != 0;
      if (c->gain && (c->gain->flags & AAFI_AUDIO_GAIN_CONSTANT) && c->gain->value) k.gain = rat(&c->gain->value[0]);
      if (c->automation && (c->automation->flags & AAFI_AUDIO_GAIN_VARIABLE)) {
        for (unsigned i = 0; i < c->automation->pts_cnt; i++)
          k.gainEnv.push_back({rat(&c->automation->time[i]) * k.len, rat(&c->automation->value[i])});
      }
      if (pendingXfade) {
        k.fadeIn.len = eu2s(pendingXfade->len, tr->edit_rate);
        k.fadeIn.shape = fadeShape(pendingXfade->flags);
        pendingXfade = nullptr;
      }
      if (aafiTransition *fi = aafi_getFadeIn(c)) {
        k.fadeIn.len = eu2s(fi->len, tr->edit_rate);
        k.fadeIn.shape = fadeShape(fi->flags);
      }
      if (aafiTransition *fo = aafi_getFadeOut(c)) {
        k.fadeOut.len = eu2s(fo->len, tr->edit_rate);
        k.fadeOut.shape = fadeShape(fo->flags);
      }

      // One source per clip channel: which media file and which of its channels.
      aafiAudioEssencePointer *ep = nullptr;
      AAFI_foreachEssencePointer(c->essencePointerList, ep) {
        Source src;
        auto f = mediaIndex.find(ep->essenceFile);
        src.media = f != mediaIndex.end() ? f->second : -1;
        src.channel = (int)ep->essenceChannel;
        k.sources.push_back(src);
      }
      // A stereo (or multichannel) clip that points once at a file with that many channels means the whole file, not
      // its first channel (some editors write it so).
      if (k.sources.size() == 1 && c->channels > 1 && k.sources[0].media >= 0 &&
          s->media[(size_t)k.sources[0].media].channels == c->channels && k.sources[0].channel <= 1)
        k.sources[0].channel = 0;
      if (c->subClipName) k.name = c->subClipName;
      else if (!k.sources.empty() && k.sources[0].media >= 0) k.name = s->media[k.sources[0].media].name;

      // Remember the widest clip; it decides the channel count of a track that did not state one.
      int ch = c->channels > 0 ? c->channels : (int)k.sources.size();
      if (ch > maxCh) maxCh = ch;
      t.clips.push_back(k);
      prev = (int)t.clips.size() - 1;
    }
    if (t.channels == 0) t.channels = maxCh > 0 ? maxCh : 1;
    if (!t.clips.empty() || t.channels) s->tracks.push_back(t);
  }
  return true;
}

// Writes one embedded audio essence as a Broadcast WAV into `dir` and returns its path. libAAF chooses the file name;
// "" means the extraction failed.
std::string AafFile::extractEmbedded(const Media &m, const std::string &dir) {
  if (!aafi_ || !m.aafEssence) return "";
  char *usable = nullptr;
  aafiAudioEssenceFile *ef = (aafiAudioEssenceFile *)m.aafEssence;
  if (aafi_extractAudioEssenceFile(aafi_, ef, AAFI_EXTRACT_BWAV, dir.c_str(), 0, 0, nullptr, &usable) != 0) return "";
  std::string p = usable ? usable : (ef->usable_file_path ? ef->usable_file_path : "");
  free(usable);
  return p;
}

} // namespace olaaf
