// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The REAPER extension's entry point and everything that talks to REAPER's API. There are two ways in:
//   * File > Open project, or dropping an .aaf on REAPER, opens the AAF as a new REAPER project.
//   * The action "OLAAF: Import AAF into current project..." (also under Extensions > dmajorsound > OLAAF) adds the
//     AAF's tracks to the open project, with the import window open next to REAPER.
// Both read the AAF with a progress window, show the import dialog and then write the media and build the tracks.
// This file also provides the dialog's REAPER services (DialogHost), the listening preview and the settings kept in
// REAPER's extension settings.

// Comments that start with "Why (date, trigger)" record the reasons behind the code: why a feature exists, why it works
// this way and which alternative was dropped. When the code changes, these comments are updated, not deleted (Bernd's
// standing rule of 2026-12-16).
// C++ headers first: SWELL (macOS and Linux) and windows.h define min and max as macros.
#include <algorithm>
#include "../core/audiofile.h"
#include "../core/importer.h"
#include "../core/peaks.h"
#ifdef __APPLE__
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif
#include "../core/report.h"
#include "../core/track_template.h"
#include "../core/reels.h"
#include <memory>
#include "../core/util.h"
#include "progress.h"
#include "dialog.h"
#include "errorlog.h"
#include "theme.h"
#include "update.h"

#include <cmath>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#endif

// Only the REAPER API functions named here are loaded (REAPERAPI_MINIMAL), which keeps the extension working with
// every REAPER version that has them.
#define REAPERAPI_IMPLEMENT
#define REAPERAPI_MINIMAL
#define REAPERAPI_WANT_AddExtensionsMainMenu
#define REAPERAPI_WANT_ColorToNative
#define REAPERAPI_WANT_ColorFromNative
#define REAPERAPI_WANT_GR_SelectColor
#define REAPERAPI_WANT_GetUserInputs
#define REAPERAPI_WANT_GetCursorPosition
#define REAPERAPI_WANT_CountTracks
#define REAPERAPI_WANT_GetProjectPath
#define REAPERAPI_WANT_GetMainHwnd
#define REAPERAPI_WANT_GetTrack
#define REAPERAPI_WANT_GetUserFileNameForRead
#define REAPERAPI_WANT_GetThemeColor
#define REAPERAPI_WANT_EnumProjects
#define REAPERAPI_WANT_GetSetProjectInfo
#define REAPERAPI_WANT_GetAudioDeviceInfo
#define REAPERAPI_WANT_PCM_Source_CreateFromFileEx
#define REAPERAPI_WANT_PlayPreview
#define REAPERAPI_WANT_StopPreview
#define REAPERAPI_WANT_TimeMap_curFrameRate
#define REAPERAPI_WANT_InsertTrackAtIndex
#define REAPERAPI_WANT_ShowConsoleMsg
#define REAPERAPI_WANT_GetResourcePath
#define REAPERAPI_WANT_AddProjectMarker2
#define REAPERAPI_WANT_GetExtState
#define REAPERAPI_WANT_SetExtState
#define REAPERAPI_WANT_DeleteExtState
#define REAPERAPI_WANT_Main_OnCommand
#define REAPERAPI_WANT_PreventUIRefresh
#define REAPERAPI_WANT_SetMediaTrackInfo_Value
#define REAPERAPI_WANT_SetTrackStateChunk
#define REAPERAPI_WANT_ShowMessageBox
#define REAPERAPI_WANT_TrackList_AdjustWindows
#define REAPERAPI_WANT_Undo_BeginBlock2
#define REAPERAPI_WANT_Undo_EndBlock2
#define REAPERAPI_WANT_UpdateArrange
#define REAPERAPI_WANT_plugin_register
#define REAPERAPI_WANT_CountTrackMediaItems
#define REAPERAPI_WANT_GetTrackMediaItem
#define REAPERAPI_WANT_GetActiveTake
#define REAPERAPI_WANT_GetMediaItemTake_Source
#define REAPERAPI_WANT_GetMediaSourceLength
#define REAPERAPI_WANT_SetMediaItemInfo_Value
#define REAPERAPI_WANT_GetSetMediaTrackInfo_String
#define REAPERAPI_WANT_AddMediaItemToTrack
#define REAPERAPI_WANT_SetItemStateChunk
#define REAPERAPI_WANT_GetTrackEnvelopeByChunkName
#define REAPERAPI_WANT_DeleteEnvelopePointRange
#define REAPERAPI_WANT_InsertEnvelopePoint
#define REAPERAPI_WANT_Envelope_SortPoints
#define REAPERAPI_WANT_ScaleToEnvelopeMode
#define REAPERAPI_WANT_GetEnvelopeScalingMode
#define REAPERAPI_WANT_GetTrackStateChunk
#include "reaper_plugin.h"
#include "reaper_plugin_functions.h"

// REAPER's headers bring in windows.h or SWELL, which define min and max as macros again.
#undef min
#undef max

using namespace olaaf;

// The command id REAPER gave the import action; 0 until it is registered.
static int g_cmdImport = 0;

// ---------------------------------------------------------------- Problems and the error log

// What the user reads when something failed that OLAAF did not expect: the details are in the error log, which the
// OLAAF windows show on top.
static const char *const kUnexpected =
    "OLAAF ran into an unexpected problem. The details are in the error log: click \"Error log\" at the top of the "
    "OLAAF window to save it or send it to support.";

// Shows a problem in a message box and writes it to the error log, with what OLAAF was doing (`during`), so it can be
// sent to support later. A cancelled import is the user's own choice: it is shown, but not logged. An empty message
// shows nothing.
// Why (2026-12-14, Bernd's request, PR 2): Bernd asked for a log of app errors, crashes and bugs that can be exported
// and sent to support@dmajorsound.com. A cancel is the user's own choice, not a problem, so it is left out of the log.
static void showProblem(const std::string &during, const std::string &message) {
  if (message.empty()) return;
  if (message.rfind("Import cancelled.", 0) != 0) logError(during + ": " + message);
  ShowMessageBox(message.c_str(), "OLAAF", 0);
}

// Shows a note in REAPER's console and writes it to the error log, for problems that do not stop the import. They
// are minor: the note on top counts them, but does not blink.
// Why (2026-12-14, Bernd's request, PR 3): after 1.0.4 Bernd asked that the log blink only for serious problems and not
// distract from the work, so these notes are written as minor.
static void consoleProblem(const std::string &during, const std::string &message) {
  if (message.empty()) return;
  logError(during + ": " + message, false);
  ShowConsoleMsg(("OLAAF: " + message + "\n").c_str());
}

// Runs one of OLAAF's entry points and catches any exception, which would otherwise take REAPER down. The exception
// goes to the error log with what OLAAF was doing, and the user gets a short message. Returns false when one was
// caught.
// Why (2026-12-14, PR 2): an exception that leaves an entry point would take REAPER down; catching it here turns it
// into a log entry and a short message instead.
template <class F> static bool guarded(const char *during, F &&work) {
  std::string what;
  try {
    work();
    return true;
  } catch (const std::exception &e) { what = e.what(); } catch (...) {
    what = "an error of an unknown kind";
  }
  logError(std::string("Unexpected error while ") + during + ": " + what);
  ShowMessageBox(kUnexpected, "OLAAF", 0);
  return false;
}

// Returns the summary shown after an import: the AAF's name and origin, how many tracks and clips came in, what
// happened to the media, which files are missing, where the report is, and up to eight notes from the reading.
static std::string summary(const Importer &imp, const MediaReport &rep, int merged) {
  const Session &s = const_cast<Importer &>(imp).session();
  int clips = 0, tracks = 0;
  for (auto &t : s.tracks)
    if (t.import) {
      tracks++;
      clips += (int)t.clips.size();
    }
  std::string m = strprintf("%s\n%s %s\n\n%d tracks, %d clips", s.name.c_str(), s.product.c_str(), s.version.c_str(),
                            tracks, clips);
  if (merged) m += strprintf(", %d .L/.R pairs merged to stereo", merged);
  m += "\n";
  if (rep.extracted) m += strprintf("%d embedded files extracted\n", rep.extracted);
  if (rep.converted) m += strprintf("%d files converted to Broadcast WAV\n", rep.converted);
  if (rep.copied) m += strprintf("%d WAV files copied\n", rep.copied);
  if (rep.interleaved) m += strprintf("%d multichannel files combined\n", rep.interleaved);
  if (rep.missing) {
    m += strprintf("\n%d files are missing and show as offline items:\n", rep.missing);
    for (size_t i = 0; i < rep.missingNames.size() && i < 8; i++) m += "  " + rep.missingNames[i] + "\n";
    if (rep.missingNames.size() > 8) m += strprintf("  ... and %d more\n", (int)rep.missingNames.size() - 8);
  }
  if (!rep.logPath.empty()) m += "\nImport report: " + rep.logPath + "\n";
  int shown = 0;
  for (auto &w : s.warnings) {
    if (w.rfind("AAF: ", 0) == 0) continue; // parser noise
    if (!shown++) m += "\nNotes:\n";
    if (shown > 8) {
      m += "  ...\n";
      break;
    }
    m += "  " + w + "\n";
  }
  return m;
}

// ---------------------------------------------------------------- Remembered settings

// Reads and writes an on / off setting in REAPER's extension settings (section "olAAF", kept for older installs).
static bool getFlag(const char *key, bool def) {
  const char *v = GetExtState("olAAF", key);
  return (v && *v) ? v[0] == '1' : def;
}
static void setFlag(const char *key, bool v) { SetExtState("olAAF", key, v ? "1" : "0", true); }

// Returns the media folders the user located before, newest first; they are searched again on the next import.
static std::vector<std::string> loadMediaFolders() {
  std::vector<std::string> out;
  const char *v = GetExtState("olAAF", "mediaFolders");
  std::string cur;
  for (const char *p = v ? v : "";; p++) {
    if (*p == '\n' || !*p) {
      if (!cur.empty()) out.push_back(cur);
      cur.clear();
      if (!*p) break;
    } else cur += *p;
  }
  return out;
}

// Keeps the six newest media folders, without repeats, one per line.
static void saveMediaFolders(const std::vector<std::string> &folders) {
  std::vector<std::string> keep;
  for (auto &f : folders)
    if (keep.size() < 6 && std::find(keep.begin(), keep.end(), f) == keep.end()) keep.push_back(f);
  std::string v;
  for (auto &f : keep) v += (v.empty() ? "" : "\n") + f;
  SetExtState("olAAF", "mediaFolders", v.c_str(), true);
}

// Fills the import options with the choices remembered from the last import.
static void loadSettings(ImportOptions &o) {
  // Why (2026-11-23, 0.6.0, commit 508bb39): copying audio into a subfolder became a single checkbox, off by default;
  // it is not remembered, so files are only copied when asked for in this import.
  o.copyToSubdir = false; // always starts off: WAVs stay where they are unless asked for this import
  o.mergeStereo = getFlag("merge", true);
  o.fades = getFlag("fades", true);
  o.clipGain = getFlag("gain", true);
  o.clipGainToTrack = getFlag("gainToTrack", false);
  // Why (2026-11-25, 0.7.3, commit 3a0b8d7): the automation lanes start hidden on every import and the choice is no
  // longer remembered.
  o.showAutomation = false; // the automation lanes start hidden on every import (the button shows them)
  o.video = getFlag("video", true);
  o.markers = getFlag("markers", true);
  o.folders = getFlag("folders", true);
  o.subFolders = getFlag("subFolders", false);
  const char *d = GetExtState("olAAF", "dest");
  if (d && *d && getFlag("destCustom", false)) o.destDir = d;
}

// Remembers the import options for the next import. `defaultDest` is the folder OLAAF would pick by itself.
static void saveSettings(const ImportOptions &o, const std::string &defaultDest) {

  setFlag("merge", o.mergeStereo);
  setFlag("fades", o.fades);
  setFlag("gain", o.clipGain);
  setFlag("gainToTrack", o.clipGainToTrack);
  setFlag("video", o.video);
  setFlag("markers", o.markers);
  setFlag("folders", o.folders);
  setFlag("subFolders", o.subFolders);

  // remember a destination only when the user chose one (not the project folder)
  bool custom = o.destDir != defaultDest;
  setFlag("destCustom", custom);
  if (custom) SetExtState("olAAF", "dest", o.destDir.c_str(), true);
}

// Returns the value of an automation lane at the absolute time t, in a straight line between its points. Without
// automation it returns `def`.
static double envAt(const std::vector<std::pair<double, double>> *env, double t, double def) {
  if (!env || env->empty()) return def;
  if (t <= env->front().first) return env->front().second;
  if (t >= env->back().first) return env->back().second;
  auto it = std::upper_bound(env->begin(), env->end(), t,
                             [](double x, const std::pair<double, double> &p) { return x < p.first; });
  const auto &b = *it, &a = *(it - 1);
  double f = b.first > a.first ? (t - a.first) / (b.first - a.first) : 0.0;
  return a.second + (b.second - a.second) * f;
}

// The whole timeline as one REAPER source for listening: every event is read from its file and mixed to stereo with
// its fades and its track's level and pan. REAPER's preview plays it like a file; it has no peaks and is never saved.
class TimelineSource : public PCM_source {
public:
  struct Ev {
    int file;
    MixEvent e;
  };

  // Opens each file once, however many events use it. Files REAPER cannot read are left out; they are converted only
  // on import.
  TimelineSource(const std::vector<MixEvent> &events, double end) : m_end(end) {
    std::vector<std::string> paths;
    for (auto &e : events) {
      int fi = -1;
      for (size_t k = 0; k < paths.size(); k++)
        if (paths[k] == e.path) fi = (int)k;
      if (fi < 0) {
        PCM_source *src = PCM_Source_CreateFromFileEx(e.path.c_str(), true);
        if (!src) continue; // REAPER can't read it (it is converted on import)
        paths.push_back(e.path);
        m_files.push_back(src);
        fi = (int)m_files.size() - 1;
      }
      m_ev.push_back({fi, e});
    }
  }

  // Closes the files the source opened.
  ~TimelineSource() override {
    for (auto *f : m_files) delete f;
  }

  // True when no event could be opened, so there is nothing to hear.
  bool empty() const { return m_ev.empty(); }

  // The rest of REAPER's source interface: a fixed stereo source at 48 kHz that cannot be saved or analyzed.
  PCM_source *Duplicate() override { return nullptr; }
  bool IsAvailable() override { return true; }
  const char *GetType() override { return "OLAAFMIX"; }
  bool SetFileName(const char *) override { return false; }
  int GetNumChannels() override { return 2; }
  double GetSampleRate() override { return 48000.0; }
  double GetLength() override { return m_end; }
  int PropertiesWindow(HWND) override { return -1; }
  void GetPeakInfo(PCM_source_peaktransfer_t *b) override { b->peaks_out = 0; }
  void SaveState(ProjectStateContext *) override {}
  int LoadState(const char *, ProjectStateContext *) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}

  // Mixes the events that fall into the block REAPER asks for. Each event's samples are read from its file in one go
  // and then placed with its gain, fades, channel choice and pan.
  void GetSamples(PCM_source_transfer_t *b) override {
    int nch = b->nch, len = b->length;
    double sr = b->samplerate, t0 = b->time_s;
    if (nch <= 0 || len <= 0 || sr <= 0) return;
    for (int i = 0; i < nch * len; i++) b->samples[i] = 0;
    double t1 = t0 + len / sr;
    for (auto &ev : m_ev) {
      const MixEvent &e = ev.e;
      if (e.pos >= t1 || e.pos + e.len <= t0) continue;
      int a = std::max(0, (int)std::ceil((e.pos - t0) * sr));
      int z = std::min(len, (int)std::floor((e.pos + e.len - t0) * sr));
      if (z <= a) continue;
      PCM_source *src = m_files[(size_t)ev.file];
      int cn = std::max(1, std::min(8, src->GetNumChannels()));
      m_buf.resize((size_t)(z - a) * cn);
      PCM_source_transfer_t tr{};
      tr.time_s = e.offset + (t0 + a / sr - e.pos);
      tr.samplerate = sr;
      tr.nch = cn;
      tr.length = z - a;
      tr.samples = m_buf.data();
      src->GetSamples(&tr);

      // The track's level and pan at both ends of this stretch (automation), in a straight line in between.
      double ta = t0 + a / sr, tz = t0 + z / sr;

      // The volume automation holds the level itself, as OLAAF reads it from the AAF.
      double va = envAt(e.volEnv.get(), ta, e.vol), vz = envAt(e.volEnv.get(), tz, e.vol);
      double pa = envAt(e.panEnv.get(), ta, e.pan), pz = envAt(e.panEnv.get(), tz, e.pan);
      for (int f = 0; f < tr.samples_out && f < z - a; f++) {
        double t = t0 + (a + f) / sr - e.pos; // into the event
        double k = z > a ? (double)f / (double)(z - a) : 0.0;
        double g = e.gain * (va + (vz - va) * k);
        double pan = std::max(-1.0, std::min(1.0, pa + (pz - pa) * k));
        if (e.fadeIn > 0 && t < e.fadeIn) g *= t / e.fadeIn;
        if (e.fadeOut > 0 && e.len - t < e.fadeOut) g *= std::max(0.0, (e.len - t) / e.fadeOut);
        const ReaSample *in = m_buf.data() + (size_t)f * cn;

        // One channel of the file, as the AAF says (channel 2 of a stereo file is its right side).
        double one = e.chan >= 0 && e.chan < cn ? in[e.chan] : in[0];
        bool single = e.chan >= 0 && e.chan < cn;
        double l, r;
        if (e.side == 1) l = one, r = 0;
        else if (e.side == 2) l = 0, r = one;
        else if (single || cn == 1) l = r = one;
        else if (e.side == 3 && cn >= 2) l = in[1], r = in[0]; // left and right exchanged
        else l = in[0], r = in[1];
        if (pan < 0) r *= 1.0 + pan; // balance, as REAPER's default pan: the other side goes down
        else if (pan > 0) l *= 1.0 - pan;
        ReaSample *out = b->samples + (size_t)(a + f) * nch;
        out[0] += l * g;
        if (nch > 1) out[1] += r * g;
      }
    }
    b->samples_out = len;
  }

private:
  std::vector<PCM_source *> m_files;
  std::vector<Ev> m_ev;
  std::vector<ReaSample> m_buf;
  double m_end;
};

// ---------------------------------------------------------------- Listening (REAPER's preview)
//
// Listening to one event or to the whole timeline through REAPER's preview. An event's parts (one file, or the two
// files of an L / R pair) are mixed into one source, so a single preview voice is enough; it stops at the end of the
// event.
namespace preview {
// One preview voice: REAPER's register and whether it is playing.
struct Voice {
  preview_register_t reg{};
  bool on = false;
};

// Where the event started and how long it is, to stop it at its end; g_timeline is true while the whole timeline
// plays.
static Voice g_voice[2];
static double g_start = 0, g_len = 0;
static bool g_timeline = false; // pos() reports the timeline position

// REAPER's preview register carries its own lock: a critical section on Windows, a mutex elsewhere.
static void lockInit(preview_register_t &r) {
#ifdef _WIN32
  InitializeCriticalSection(&r.cs);
#else
  pthread_mutex_init(&r.mutex, NULL);
#endif
}
static void lockFree(preview_register_t &r) {
#ifdef _WIN32
  DeleteCriticalSection(&r.cs);
#else
  pthread_mutex_destroy(&r.mutex);
#endif
}

// Stops whatever plays and frees its source.
static void stop() {
  for (auto &v : g_voice) {
    if (!v.on) continue;
    StopPreview(&v.reg);
    delete v.reg.src;
    lockFree(v.reg);
    v.reg = preview_register_t();
    v.on = false;
  }
}

// Plays a mix from `start` seconds, in place of whatever played. Takes ownership of `mix`; returns false if it holds
// nothing to hear.
static bool playMix(TimelineSource *mix, double start, bool timeline) {
  stop();
  if (mix->empty()) {
    delete mix;
    return false;
  }
  Voice &v = g_voice[0];
  lockInit(v.reg);
  v.reg.src = mix;
  v.reg.m_out_chan = 0;
  v.reg.curpos = start;
  v.reg.loop = false;
  v.reg.volume = 1.0;
  v.on = true;
  g_timeline = timeline;
  PlayPreview(&v.reg);
  return true;
}

// Plays one event: its parts (one file, or the two files of an L / R pair) as a little mix from 0.
static bool play(const std::vector<PreviewPart> &parts) {
  if (parts.empty()) return false;
  std::vector<MixEvent> evs;
  for (auto &p : parts) {
    MixEvent e;
    e.path = p.path;
    e.pos = 0;
    e.len = p.length;
    e.offset = p.offset;
    e.gain = p.gain;
    e.side = p.side;
    e.chan = p.chan;
    evs.push_back(e);
  }
  g_start = 0;
  g_len = parts[0].length;
  return playMix(new TimelineSource(evs, parts[0].length), 0, false);
}

// Returns the seconds played, or -1 when stopped. At the end of the event (or of the timeline) it stops by itself.
// While the timeline plays, it returns the timeline position.
static double pos() {
  if (!g_voice[0].on) return -1;
  preview_register_t &r = g_voice[0].reg;
#ifdef _WIN32
  EnterCriticalSection(&r.cs);
  double c = r.curpos;
  LeaveCriticalSection(&r.cs);
#else
  pthread_mutex_lock(&r.mutex);
  double c = r.curpos;
  pthread_mutex_unlock(&r.mutex);
#endif
  if (g_timeline) {
    if (r.src && c >= r.src->GetLength()) {
      stop();
      return -1;
    }
    return c;
  }
  double played = c - g_start;
  bool done = played >= g_len;
  if (r.src) {
    double srcLen = r.src->GetLength();
    if (srcLen > 0 && c >= srcLen - 0.001) done = true;
  }
  if (done) {
    stop();
    return -1;
  }
  return std::max(0.0, played);
}

// Plays the whole timeline, every event mixed, from `start` to `end` in timeline seconds.
static bool playTimeline(const std::vector<MixEvent> &events, double start, double end) {
  return playMix(new TimelineSource(events, end), start, true);
}
} // namespace preview

// Returns the sample rate the REAPER project runs at: its own, or the audio device's; 0 when unknown.
static double projectSampleRate() {
  if (GetSetProjectInfo(nullptr, "PROJECT_SRATE_USE", 0, false) >= 0.5)
    return GetSetProjectInfo(nullptr, "PROJECT_SRATE", 0, false);
  char buf[64] = "";
  if (GetAudioDeviceInfo("SRATE", buf, sizeof(buf))) return atof(buf);
  return 0.0;
}

// Writes a readable report of the import next to the REAPER project, or into the audio folder while the project is
// not saved yet. Returns its path.
static std::string writeReport(Importer &imp, const ImportOptions &opt, const MediaReport &rep, int merged) {
  char rpp[4096] = "";
  EnumProjects(-1, rpp, sizeof(rpp));
  bool drop = false;
  double pf = TimeMap_curFrameRate(nullptr, &drop);
  return writeImportReport(imp.session(), opt, rep, merged, pf, projectSampleRate(), rpp, OLAAF_VERSION_STRING);
}

// Puts text on the clipboard, for the event's path in the dialog's right-click menu.
static void copyTextToClipboard(HWND hwnd, const std::string &text) {
#ifdef __APPLE__
  // macOS: pbcopy puts it on the general pasteboard as text, because SWELL's clipboard did not reach other apps. If
  // that fails, the SWELL clipboard below is used.
  int fd[2];
  if (pipe(fd) == 0) {
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fd[0], 0);
    posix_spawn_file_actions_addclose(&fa, fd[1]);
    const char *tool = "/usr/bin/pbcopy";
    char *argv[] = {(char *)tool, NULL};
    pid_t pid;
    bool ok = posix_spawn(&pid, tool, &fa, NULL, argv, environ) == 0;
    posix_spawn_file_actions_destroy(&fa);
    close(fd[0]);
    if (ok) {
      size_t off = 0;
      while (off < text.size()) {
        ssize_t w = write(fd[1], text.data() + off, text.size() - off);
        if (w <= 0) break;
        off += (size_t)w;
      }
      close(fd[1]);
      int stt;
      waitpid(pid, &stt, 0);
      if (off == text.size()) return;
    } else close(fd[1]);
  }
#endif
  if (!OpenClipboard(hwnd)) return;
  EmptyClipboard();
#ifdef _WIN32
  int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, NULL, 0);
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)n * sizeof(wchar_t));
  if (h) {
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, (wchar_t *)GlobalLock(h), n);
    GlobalUnlock(h);
    SetClipboardData(CF_UNICODETEXT, h);
  }
#else
  HANDLE h = GlobalAlloc(GMEM_MOVEABLE, (int)text.size() + 1);
  if (h) {
    memcpy(GlobalLock(h), text.c_str(), text.size() + 1);
    GlobalUnlock(h);
    SetClipboardData(CF_TEXT, h);
  }
#endif
  CloseClipboard();
}

// ---------------------------------------------------------------- Choices per AAF in REAPER's settings
//
// The choices made for each AAF are kept in REAPER's extension settings, section "olAAF.choices". "index" lists the
// AAFs, newest first (the last 40 are kept); each AAF's text is stored escaped (an ini value cannot hold line breaks,
// tabs or spaces at its edges) in parts of 3000 characters.
// Why (2026-12-09, 1.0.3, commit 302f448): nothing of OLAAF is to stay in REAPER's own folders, so the choices moved
// from files in <resource>/OLAAF into REAPER's extension settings. The section keeps the internal name olAAF: since
// 0.5.2 (2026-11-23) only the visible name is OLAAF, the internal ids stayed.
static const char *kChoicesSec = "olAAF.choices";
static const size_t kChoicesKeep = 40, kChoicesPart = 3000;

// Escapes the backslash, line breaks, tabs and spaces so the text fits in an ini value.
static std::string choicesEscape(const std::string &t) {
  std::string o;
  for (char c : t) {
    if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c == ' ') o += "\\s";
    else o += c;
  }
  return o;
}

// Undoes choicesEscape.
static std::string choicesUnescape(const std::string &t) {
  std::string o;
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i] != '\\' || i + 1 >= t.size()) {
      o += t[i];
      continue;
    }
    char n = t[++i];
    o += n == 'n' ? '\n' : n == 'r' ? '\r' : n == 't' ? '\t' : n == 's' ? ' ' : n;
  }
  return o;
}

// Returns the AAFs that have choices stored, newest first.
static std::vector<std::string> choicesIndex() {
  std::vector<std::string> v;
  const char *idx = GetExtState(kChoicesSec, "index");
  std::string all = idx ? idx : "";
  size_t a = 0;
  while (a < all.size()) {
    size_t e = all.find(',', a);
    if (e == std::string::npos) e = all.size();
    if (e > a) v.push_back(all.substr(a, e - a));
    a = e + 1;
  }
  return v;
}

// Deletes the stored parts of one AAF's choices.
static void choicesForget(const std::string &key) {
  const char *n = GetExtState(kChoicesSec, (key + ".n").c_str());
  int parts = n ? atoi(n) : 0;
  for (int i = 0; i < parts; i++) DeleteExtState(kChoicesSec, strprintf("%s.%d", key.c_str(), i).c_str(), true);
  DeleteExtState(kChoicesSec, (key + ".n").c_str(), true);
}

// Returns the choices stored for an AAF, or an empty string. `name` is the file name from choicesFileName; its part
// before the dot is the key.
static std::string loadChoicesSetting(const std::string &name) {
  std::string key = name.substr(0, name.find('.'));
  const char *n = GetExtState(kChoicesSec, (key + ".n").c_str());
  int parts = n ? atoi(n) : 0;
  std::string esc;
  for (int i = 0; i < parts; i++) {
    const char *v = GetExtState(kChoicesSec, strprintf("%s.%d", key.c_str(), i).c_str());
    if (!v) return "";
    esc += v;
  }
  return choicesUnescape(esc);
}

// Stores the choices for an AAF in parts, moves it to the front of the index and forgets the oldest beyond 40.
static void saveChoicesSetting(const std::string &name, const std::string &text) {
  std::string key = name.substr(0, name.find('.'));
  choicesForget(key);
  std::string esc = choicesEscape(text);
  int parts = 0;
  for (size_t a = 0; a < esc.size(); a += kChoicesPart, parts++) {
    size_t len = std::min(kChoicesPart, esc.size() - a);
    if (len > 1 && esc[a + len - 1] == '\\') len--; // never split an escape
    SetExtState(kChoicesSec, strprintf("%s.%d", key.c_str(), parts).c_str(), esc.substr(a, len).c_str(), true);
    a -= kChoicesPart - len;
  }
  SetExtState(kChoicesSec, (key + ".n").c_str(), std::to_string(parts).c_str(), true);
  std::vector<std::string> idx = choicesIndex(), keep{key};
  for (auto &k : idx)
    if (k != key) {
      if (keep.size() < kChoicesKeep) keep.push_back(k);
      else choicesForget(k);
    }
  std::string all;
  for (auto &k : keep) all += (all.empty() ? "" : ",") + k;
  SetExtState(kChoicesSec, "index", all.c_str(), true);
}

// OLAAF up to 1.0.2 kept peaks, unpacked audio and choices in <REAPER resource folder>/OLAAF. The choices move into
// the settings, then the folder is deleted, so nothing of OLAAF stays in REAPER's own folders.
// Why (2026-12-09, 1.0.3, commit 302f448): choices made with older versions are not lost when the old folder goes.
static void moveOldOlaafFolder() {
  std::string old = joinPath(GetResourcePath(), "OLAAF");
  if (!fileExists(old)) return;
  std::string dir = joinPath(old, "choices");
  for (auto &f : listFiles(dir)) {
    if (lower(fileExt(f)) != "txt") continue;
    std::string text;
    if (FILE *fp = openUtf8(joinPath(dir, f), "rb")) {
      char buf[65536];
      size_t n;
      while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) text.append(buf, n);
      fclose(fp);
    }
    if (!text.empty() && loadChoicesSetting(f).empty()) saveChoicesSetting(f, text);
  }
  removeTree(old);
}

// Fills in the REAPER services the dialog needs (see DialogHost in dialog.h).
static DialogHost makeHost() {
  DialogHost h;
  h.askText = [](const char *title, const char *caption, std::string *value) {
    char buf[4096];
    snprintf(buf, sizeof(buf), "%s", value->c_str());
    std::string cap = std::string(caption) + ",extrawidth=260,separator=\x1f";
    if (!GetUserInputs(title, 1, cap.c_str(), buf, sizeof(buf))) return false;
    *value = buf;
    return true;
  };
  h.pickColor = [](HWND parent, uint32_t *rgb) {
    int c = ColorToNative((*rgb >> 16) & 255, (*rgb >> 8) & 255, *rgb & 255);
    if (!GR_SelectColor(parent, &c)) return false;
    int r = 0, g = 0, b = 0;
    ColorFromNative(c, &r, &g, &b);
    *rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    return true;
  };
  h.pickFile = [](const char *title, std::string *path) {
    char fn[4096] = {0};
    if (!GetUserFileNameForRead(fn, title, "")) return false;
    *path = fn;
    return true;
  };
  h.editCursor = []() { return GetCursorPosition(); };
  h.projectFps = [](bool *drop) { return TimeMap_curFrameRate(nullptr, drop); };
  h.projectSrate = []() { return projectSampleRate(); };
  h.playPreview = [](const std::vector<PreviewPart> &p) { return preview::play(p); };
  h.stopPreview = []() { preview::stop(); };
  h.previewPos = []() { return preview::pos(); };
  h.playTimeline = [](const std::vector<MixEvent> &e, double a, double b) { return preview::playTimeline(e, a, b); };
  h.updateState = [](std::string *tag, std::string *url) { return updateCheckState(tag, url); };
  h.openUrl = [](const std::string &url) { openWebPage(url); };
  h.revealFile = [](const std::string &path) { revealInFileBrowser(path); };
  h.copyText = [](HWND hwnd, const std::string &text) { copyTextToClipboard(hwnd, text); };

  // Waveforms and embedded audio unpacked for the dialog go only into this REAPER session's temp folder and are
  // deleted after the import (or when the window closes without one). Nothing goes into REAPER's own folders.
  PeakCache::setDiskFolder(joinPath(sessionTempFolder(), "peaks"));
  h.embeddedDir = [](const std::string &aafPath) {
    return joinPath(joinPath(sessionTempFolder(), "embedded"), embeddedCacheName(aafPath));
  };

  // The choices per AAF live in REAPER's extension settings (reaper-extstate.ini).
  h.loadChoices = [](const std::string &name) { return loadChoicesSetting(name); };
  h.saveChoices = [](const std::string &name, const std::string &text) { saveChoicesSetting(name, text); };
  h.getSetting = [](const char *key) {
    const char *v = GetExtState("olAAF", key);
    return std::string(v ? v : "");
  };
  h.setSetting = [](const char *key, const std::string &v) { SetExtState("olAAF", key, v.c_str(), true); };
  h.projectTracks = []() {
    std::vector<std::pair<std::string, std::string>> out;
    int n = CountTracks(nullptr);
    for (int i = 0; i < n; i++) {
      MediaTrack *tr = GetTrack(nullptr, i);
      char guid[64] = {0}, name[512] = {0};
      if (!tr || !GetSetMediaTrackInfo_String(tr, "GUID", guid, false)) continue;
      GetSetMediaTrackInfo_String(tr, "P_NAME", name, false);
      out.push_back({guid, name[0] ? std::string(name) : strprintf("Track %d", i + 1)});
    }
    return out;
  };
  return h;
}

// Converts a 0xRRGGBB color to the order REAPER keeps colors in on this system (ColorToNative), for the project file.
// Why (2026-11-26, commit 8184f6c): the extension asks REAPER for the system's own color order instead of writing a
// fixed byte order; the command line tool, which has no REAPER, keeps 0x01BBGGRR. Bernd confirmed on 2026-12-13 that
// the colors come out right in REAPER.
static uint32_t toNativeColor(uint32_t rgb) {
  return (uint32_t)ColorToNative((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

// Sets up what every window needs before it opens: the download folder for updates, the update check (started once
// per session) and the look chosen with a click on the OLAAF logo (system follows REAPER's colors, or dark or light).
static void applyLook() {
  // Where a newer OLAAF is downloaded to: the folder chosen once, the Downloads folder until then.
  if (const char *d = GetExtState("olAAF", "updateDir")) setUpdateFolder(d);
  setUpdateFolderSaver([](const std::string &dir) { SetExtState("olAAF", "updateDir", dir.c_str(), true); });
  updateCheckStart(); // is there a newer OLAAF? (once per session, in the background)
  const char *v = GetExtState("olAAF", "theme");
  setThemeMode(v && !strcmp(v, "light") ? 2 : v && !strcmp(v, "dark") ? 1 : 0);
  setThemeFromReaper([](const char *key) { return GetThemeColor(key, 0); });
}

// Returns the AAFs opened before, newest first, for the start window.
static std::vector<std::string> loadRecent() {
  std::vector<std::string> out;
  const char *r = GetExtState("olAAF", "recent");
  if (!r) return out;
  std::string all = r;
  size_t a = 0;
  while (a < all.size()) {
    size_t b = all.find('\n', a);
    if (b == std::string::npos) b = all.size();
    if (b > a) out.push_back(all.substr(a, b - a));
    a = b + 1;
  }
  return out;
}

// Puts an AAF at the front of the recent list (without a second entry for it) and keeps the six newest.
static void addRecent(const std::string &path) {
  std::vector<std::string> r = loadRecent();
  r.erase(std::remove_if(r.begin(), r.end(), [&](const std::string &p) { return lower(p) == lower(path); }), r.end());
  r.insert(r.begin(), path);
  if (r.size() > 6) r.resize(6);
  std::string all;
  for (auto &p : r) all += p + "\n";
  SetExtState("olAAF", "recent", all.c_str(), true);
}

// An import has three steps: read the AAF (on a worker thread, with the progress window), show the dialog, then write
// the media.
//
// Step 1: reads the AAF and finds its media with the progress window, then applies the remembered settings.
// `defaultDest` receives the audio folder OLAAF picks by itself. Returns false with `err` set when the AAF cannot be
// read or the user cancelled.
static bool loadForImport(const std::string &aaf, ImportOptions &opt, Importer &imp, std::string &err,
                          std::string &defaultDest) {
  opt.toNative = toNativeColor; // colors in the project file in this system's order
  applyLook();
  { // the folder sort rules (edited in the dialog)
    const char *r = GetExtState("olAAF", "rules");
    setSortRules(r && *r ? sortRulesFromText(r) : std::vector<SortRule>());
  }
  { // the track template added on import (chosen in the dialog)
    const char *t = GetExtState("olAAF", "template");
    opt.trackTemplate = t ? t : "";
  }
  bool cancelled = false;
  {
    // The remembered media folders, newest first: the first folder that has a file wins.
    auto remembered = loadMediaFolders();
    opt.searchFolders.insert(opt.searchFolders.end(), remembered.begin(), remembered.end());
  }
  bool ok = runWithProgress(
      GetMainHwnd(),
      [&](const Progress &progress) {
        progress(0.0, "Reading " + baseName(aaf));
        if (!imp.load(aaf, opt, &err)) return false;
        progress(0.6, "Looking for linked media");
        imp.locateMedia(opt);
        imp.setMergeStereo(opt.mergeStereo);
        return true;
      },
      &cancelled);
  if (!ok || cancelled) {
    if (cancelled) err = "Import cancelled.";
    else if (err.empty()) err = kUnexpected; // the worker caught an exception and logged it
    return false;
  }
  defaultDest = opt.destDir;
  loadSettings(opt);
  imp.setMergeStereo(opt.mergeStereo);
  return true;
}

// Step 3, after the dialog: writes the media with the progress window and counts the merged stereo pairs.
static bool finishImport(Importer &imp, ImportOptions &opt, MediaReport &rep, int &merged, std::string &err) {
  merged = 0;
  for (auto &t : imp.session().tracks) merged += !t.mergedFrom.empty();
  bool cancelled = false;
  bool ok = runWithProgress(
      GetMainHwnd(),
      [&](const Progress &progress) {
        if (!imp.prepareMedia(opt, &rep, progress)) return false;
        progress(1.0, "Building your Reaper session");
        return true;
      },
      &cancelled);
  if (cancelled) {
    err = "Import cancelled. Files that were already written stay in the audio folder.";
    return false;
  }
  return ok;
}

// ---------------------------------------------------------------- Reels (several AAFs in one import)

// The AAFs of one import. The first one is the AAF the window opened with and is owned by the caller; the others are
// read later and owned here.
struct ReelSet {
  Importer *first = nullptr;
  ImportOptions *firstOpt = nullptr;
  std::vector<std::unique_ptr<Importer>> imps;
  std::vector<std::unique_ptr<ImportOptions>> opts;
  bool firstOff = false; // the first AAF's tab was closed: it is not imported (it stays loaded underneath)
  int count() const { return 1 + (int)imps.size(); }
  Importer &imp(int i) { return i == 0 ? *first : *imps[(size_t)i - 1]; }
  ImportOptions &opt(int i) { return i == 0 ? *firstOpt : *opts[(size_t)i - 1]; }
};

// Asks for AAFs with the system's file dialog, several at once. Both dialogs answer GetOpenFileName style: one path,
// or the folder followed by the names. `first` picks the title for the start window.
static std::vector<std::string> pickAafs(HWND parent, bool first = false) {
  std::vector<std::string> out;
#ifdef _WIN32
  std::vector<wchar_t> buf(65536, 0);
  OPENFILENAMEW ofn;
  memset(&ofn, 0, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = parent;
  ofn.lpstrFilter = L"AAF files (*.aaf)\0*.aaf\0All files\0*.*\0\0";
  ofn.lpstrFile = buf.data();
  ofn.nMaxFile = (DWORD)buf.size();
  ofn.lpstrTitle =
      first ? L"OLAAF: choose the AAF (several reels: choose them all)" : L"OLAAF: add reels (choose one or more AAFs)";
  ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
  if (!GetOpenFileNameW(&ofn)) return out;
  auto utf8 = [](const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    std::string r((size_t)std::max(0, n - 1), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &r[0], n, NULL, NULL);
    return r;
  };
  std::vector<std::string> parts;
  for (const wchar_t *p = buf.data(); *p; p += wcslen(p) + 1) parts.push_back(utf8(p));
#else
  (void)parent;
  char *res = BrowseForFiles(first ? "OLAAF: choose the AAF (several reels: choose them all)"
                                   : "OLAAF: add reels (choose one or more AAFs)",
                             NULL, NULL, true, "AAF files (*.aaf)\0*.aaf\0\0");
  if (!res) return out;
  std::vector<std::string> parts;
  for (const char *p = res; *p; p += strlen(p) + 1) parts.push_back(p);
  free(res);
#endif
  if (parts.size() == 1) out.push_back(parts[0]);
  else
    for (size_t i = 1; i < parts.size(); i++) out.push_back(joinPath(parts[0], parts[i]));
  return out;
}

// Reads more AAFs into the import, each with the progress window, with the same options as the first. AAFs already in
// the import are skipped. Returns how many were added; `message` says what was skipped or failed.
static int loadReelFiles(ReelSet *rs, HWND parent, const std::vector<std::string> &files, std::string *message) {
  int added = 0;
  std::vector<std::string> skipped, failed;
  for (auto &f : files) {
    bool dup = false;
    for (int i = 0; i < rs->count(); i++) dup |= lower(rs->imp(i).session().aafPath) == lower(f);
    if (dup) {
      skipped.push_back(baseName(f));
      continue;
    }
    std::unique_ptr<Importer> imp(new Importer);
    std::unique_ptr<ImportOptions> opt(new ImportOptions(*rs->firstOpt)); // the same options, the same offset
    std::string err;
    bool cancelled = false;
    bool ok = runWithProgress(
        parent,
        [&](const Progress &progress) {
          progress(0.0, "Reading " + baseName(f));
          if (!imp->load(f, *opt, &err)) return false;
          progress(0.6, "Looking for linked media");
          imp->locateMedia(*opt);
          imp->setMergeStereo(opt->mergeStereo);
          return true;
        },
        &cancelled);
    if (cancelled) break;
    if (!ok) {
      failed.push_back(baseName(f) + (err.empty() ? std::string() : ": " + err));
      logError("Adding " + baseName(f) + ": " + (err.empty() ? std::string("unexpected error") : err),
               false); // minor: the other AAFs of the import still work
      continue;
    }
    rs->imps.push_back(std::move(imp));
    rs->opts.push_back(std::move(opt));
    added++;
  }
  message->clear();
  if (!skipped.empty())
    *message += "Already in this import: " + skipped[0] + (skipped.size() > 1 ? " and more." : ".") + " ";
  if (!failed.empty()) *message += "Not added: " + failed[0] + (failed.size() > 1 ? " (and more)." : ".");
  return added;
}

// Connects the dialog's reel functions to a reel set.
static void attachReels(DialogHost &h, ReelSet *rs) {
  h.reelCount = [rs]() { return rs->count(); };
  h.reelAt = [rs](int i, Importer **imp, ImportOptions **opt) {
    if (i < 0 || i >= rs->count()) return false;
    *imp = &rs->imp(i);
    *opt = &rs->opt(i);
    return true;
  };
  h.reelHidden = [rs](int i) { return i == 0 && rs->firstOff; };
  h.removeReel = [rs](int i) {
    if (i == 0) { // the first AAF holds the window's own data: it is only left out
      rs->firstOff = true;
      return;
    }
    if (i < 1 || i >= rs->count()) return;
    rs->imps.erase(rs->imps.begin() + (i - 1));
    rs->opts.erase(rs->opts.begin() + (i - 1));
  };
  h.addReels = [rs](HWND parent, std::string *message) { return loadReelFiles(rs, parent, pickAafs(parent), message); };
}

// After the dialog: writes every reel's media, then puts all of them into one session on the first reel, each at its
// place relative to the first AAF's start. The reports are added up.
static bool finishReels(ReelSet &rs, MediaReport &rep, int &merged, std::string &err) {
  rep = MediaReport();
  merged = 0;
  std::vector<Session> sessions;
  std::vector<double> shift;
  bool combine = rs.count() > 1 || rs.firstOff;
  for (int i = 0; i < rs.count(); i++) {
    if (i == 0 && rs.firstOff) continue; // its tab was closed
    MediaReport r;
    int m = 0;
    if (!finishImport(rs.imp(i), rs.opt(i), r, m, err)) return false;
    rep.found += r.found;
    rep.missing += r.missing;
    rep.copied += r.copied;
    rep.converted += r.converted;
    rep.extracted += r.extracted;
    rep.interleaved += r.interleaved;
    rep.missingNames.insert(rep.missingNames.end(), r.missingNames.begin(), r.missingNames.end());
    if (rep.logPath.empty()) rep.logPath = r.logPath;
    merged += m;
    if (combine) {
      sessions.push_back(rs.imp(i).session());

      // relative to the first AAF's start: the project is built with its offset
      shift.push_back(rs.opt(i).tcOffset - rs.opt(0).tcOffset);
    }
  }
  if (combine && !sessions.empty()) {
    // combineReels shifts its first reel too, so the offsets stay right without the first AAF
    rs.first->adoptSession(combineReels(sessions, shift, rs.opt(0).reelsShareTracks));
  }
  return true;
}

// All three steps with a modal dialog, for File > Open project: REAPER waits for the result.
static bool runImport(const std::string &aaf, ImportOptions &opt, Importer &imp, MediaReport &rep, int &merged,
                      std::string &err) {
  std::string defaultDest;
  if (!loadForImport(aaf, opt, imp, err, defaultDest)) return false;
  DialogHost host = makeHost();
  host.projectTracks = nullptr; // a new project: no existing tracks to put the AAF on
  ReelSet rs;
  rs.first = &imp;
  rs.firstOpt = &opt;
  attachReels(host, &rs);
  bool accepted = showImportDialog(GetMainHwnd(), imp, opt, host);
  saveSettings(opt, defaultDest);
  saveMediaFolders(opt.searchFolders); // Locate puts its folder first
  if (!accepted) {
    err.clear(); // closed without importing
    return false;
  }
  return finishReels(rs, rep, merged, err);
}

// "Overwrite envelopes": the AAF's volume or pan automation replaces what the existing track has over the AAF's time
// range; outside it the track's own points stay. A track without such an envelope gets one.
static void overwriteOne(MediaTrack *tr, const char *chunkName, const std::vector<GainPoint> &pts,
                         const std::string &block, double t0, double t1, bool pan) {
  if (pts.empty()) return;
  TrackEnvelope *env = GetTrackEnvelopeByChunkName(tr, chunkName);
  if (env) {
    DeleteEnvelopePointRange(env, t0 - 0.001, t1 + 0.001);
    int mode = GetEnvelopeScalingMode(env);
    bool noSort = true;
    for (auto &p : pts)
      InsertEnvelopePoint(env, p.time, pan ? p.gain : ScaleToEnvelopeMode(mode, p.gain), 0, 0, false, &noSort);
    Envelope_SortPoints(env);
    return;
  }

  // No such envelope yet: put the block into the track's state chunk, before its items.
  std::vector<char> buf(8 << 20);
  if (!GetTrackStateChunk(tr, buf.data(), (int)buf.size(), false)) return;
  std::string c = buf.data();
  size_t at = c.find("\n<ITEM");
  if (at == std::string::npos) at = c.rfind("\n>");
  if (at == std::string::npos) return;
  c.insert(at + 1, block);
  SetTrackStateChunk(tr, c.c_str(), false);
}

// Overwrites both the volume and the pan automation of an existing track.
static void overwriteEnvelopes(MediaTrack *tr, const TrackChunk &tc) {
  overwriteOne(tr, "<VOLENV2", tc.volEnv, tc.volEnvChunk, tc.rangeStart, tc.rangeEnd, false);
  overwriteOne(tr, "<PANENV2", tc.panEnv, tc.panEnvChunk, tc.rangeStart, tc.rangeEnd, true);
}

// Builds the import in the open project as one undo step: new tracks after the existing ones (inside the track
// template's stems if one is chosen), items on existing tracks where the user matched them, then the markers.
// Afterwards it writes the report and shows the summary.
static void insertTracks(Importer &imp, ImportOptions &opt, const MediaReport &rep, int merged) {
  Undo_BeginBlock2(nullptr);
  PreventUIRefresh(1);
  int base = CountTracks(nullptr);
  auto chunks = imp.trackChunks(opt);
  if (!opt.trackTemplate.empty()) { // stems and routing from the template, the AAF tracks inside them
    std::vector<TemplateTrack> tpl;
    std::string err;
    if (readTrackTemplate(opt.trackTemplate, &tpl, &err))
      chunks = applyTrackTemplate(chunks, tpl, opt.folders ? imp.session().folders : std::vector<Folder>(), base);
    else consoleProblem("Track template", err + " The AAF is imported without it.");
  }
  int added = 0;
  for (size_t i = 0; i < chunks.size(); i++) {
    if (!chunks[i].targetGuid.empty()) { // onto an existing track ("match tracks"): only the items
      MediaTrack *dst = nullptr;
      for (int k = 0; k < CountTracks(nullptr) && !dst; k++) {
        MediaTrack *tr = GetTrack(nullptr, k);
        char guid[64] = {0};
        if (tr && GetSetMediaTrackInfo_String(tr, "GUID", guid, false) && chunks[i].targetGuid == guid) dst = tr;
      }
      if (dst) {
        overwriteEnvelopes(dst, chunks[i]);
        for (auto &it : chunks[i].items) {
          MediaItem *mi = AddMediaItemToTrack(dst);
          if (mi) SetItemStateChunk(mi, it.c_str(), false);
        }
        continue;
      }

      // the track is gone (deleted while the window was open): a new track after all
    }
    InsertTrackAtIndex(base + added, false);
    MediaTrack *tr = GetTrack(nullptr, base + added);
    added++;
    if (!tr) continue;
    SetTrackStateChunk(tr, chunks[i].text.c_str(), false);

    // color and folder structure through the API, so they are right on every platform
    uint32_t c = chunks[i].color;
    if (c)
      SetMediaTrackInfo_Value(tr, "I_CUSTOMCOLOR",
                              (double)(ColorToNative((c >> 16) & 255, (c >> 8) & 255, c & 255) | 0x1000000));
    SetMediaTrackInfo_Value(tr, "I_FOLDERDEPTH", (double)chunks[i].folderDepth);
    if (chunks[i].videoFromFile) // a picture chosen by hand: the item as long as the file
      for (int k = 0; k < CountTrackMediaItems(tr); k++) {
        MediaItem *it = GetTrackMediaItem(tr, k);
        MediaItem_Take *tk = it ? GetActiveTake(it) : nullptr;
        PCM_source *src = tk ? GetMediaItemTake_Source(tk) : nullptr;
        bool qn = false;
        double len = src ? GetMediaSourceLength(src, &qn) : 0.0;
        if (len > 0 && !qn) SetMediaItemInfo_Value(it, "D_LENGTH", len);
      }
  }
  if (opt.markers)
    for (auto &m : imp.session().markers) {
      uint32_t c = m.color;
      int col = c ? (ColorToNative((c >> 16) & 255, (c >> 8) & 255, c & 255) | 0x1000000) : 0;
      std::string name = m.name.empty() ? m.comment : m.name;
      AddProjectMarker2(nullptr, m.len > 0, m.pos + opt.tcOffset, m.pos + m.len + opt.tcOffset, name.c_str(), -1, col);
    }
  PreventUIRefresh(-1);
  TrackList_AdjustWindows(false);

  // Build the waveforms right away instead of when the items are first drawn.
  Main_OnCommand(40047, 0); // Peaks: Build any missing peaks
  UpdateArrange();
  Undo_EndBlock2(nullptr, "OLAAF: Import AAF", -1);

  MediaReport r2 = rep;
  std::string report = writeReport(imp, opt, rep, merged);
  if (!report.empty()) r2.logPath = report; // the summary points to the report
  ShowMessageBox(summary(imp, r2, merged).c_str(), "OLAAF", 0);
}

// The import into the open project. The window does not block REAPER (the edit cursor can be moved, the project
// scrolled), so everything the import needs lives here until the window is closed with Build session.
struct PendingImport {
  ImportOptions opt;
  Importer imp;
  DialogHost host;
  std::string defaultDest;
  ReelSet reels;
};

// The action "Import AAF into current project": the start window, then the AAFs are read and the import window opens
// next to REAPER. The import runs when the window is closed with Build session; the temp folder is cleaned up either
// way.
static void importIntoProject() {
  if (HWND open = openDialogHwnd()) { // one at a time: the open one comes to the front
    ShowWindow(open, SW_SHOW);
    SetForegroundWindow(open);
    return;
  }

  // The start window first: what OLAAF does, the AAFs opened before and the button to choose one.
  applyLook();
  std::vector<std::string> files = showStartWindow(
      GetMainHwnd(), loadRecent(), [](HWND parent) { return pickAafs(parent, true); },
      [](const char *key) { SetExtState("olAAF", "theme", key, true); });
  if (files.empty()) return;
  const std::string fn = files[0];

  PendingImport *p = new PendingImport;
  char proj[4096] = {0};
  GetProjectPath(proj, sizeof(proj));
  p->opt.destDir = proj[0] ? proj : dirName(fn);
  p->host = makeHost();
  std::string err;
  bool loaded;
  {
    BusyGuard busy("reading an AAF");
    loaded = loadForImport(fn, p->opt, p->imp, err, p->defaultDest);
  }
  if (!loaded) {
    showProblem("Opening " + baseName(fn), err);
    delete p;
    return;
  }
  addRecent(fn);
  p->reels.first = &p->imp;
  p->reels.firstOpt = &p->opt;
  attachReels(p->host, &p->reels);
  if (files.size() > 1) { // several chosen at once: the others are reels of the same import
    std::string msg;
    {
      BusyGuard busy("reading more AAFs");
      loadReelFiles(&p->reels, GetMainHwnd(), std::vector<std::string>(files.begin() + 1, files.end()), &msg);
    }
    if (!msg.empty()) ShowConsoleMsg(("OLAAF: " + msg + "\n").c_str()); // failures are in the error log already
  }
  errorLogBusy("in the import window");
  HWND h = openImportDialog(GetMainHwnd(), p->imp, p->opt, p->host, [p](bool accepted) {
    guarded("building the session", [&]() {
      saveSettings(p->opt, p->defaultDest);
      saveMediaFolders(p->opt.searchFolders);
      if (accepted) {
        BusyGuard busy("building the session in REAPER");
        MediaReport rep;
        int merged = 0;
        std::string e;
        if (finishReels(p->reels, rep, merged, e)) insertTracks(p->imp, p->opt, rep, merged);
        else showProblem("Building the session", e.empty() ? std::string(kUnexpected) : e);
      }
    });
    errorLogBusy("");
    delete p;
    removeTree(sessionTempFolder()); // the import has copied what it needs into the project
  });
  if (!h) { // one is open already (brought to the front)
    errorLogBusy("");
    delete p;
  }
}

// REAPER's action hook: runs the import action and leaves every other command to REAPER.
static bool onAction(KbdSectionInfo *sec, int command, int val, int val2, int relmode, HWND hwnd) {
  (void)sec;
  (void)val;
  (void)val2;
  (void)relmode;
  (void)hwnd;
  if (command == g_cmdImport && g_cmdImport) {
    guarded("importing an AAF", importIntoProject);
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- Extensions menu

// All dmajorsound REAPER extensions share one submenu: Extensions > dmajorsound > <tool> > <items>.
// Whichever loads first makes "dmajorsound"; the others find it by its name and add their own
// submenu, so it never shows twice. Every tool uses this same helper.
// Why (2026-12-09, 1.0.2, commit 2f47823): the import action moved from the top of the Extensions menu into a shared
// dmajorsound submenu, so it shows once however many dmajorsound tools are installed.
static HMENU findOrAddSubmenu(HMENU parent, const char *name) {
  int n = GetMenuItemCount(parent);
  for (int i = 0; i < n; i++) {
    char buf[256] = "";
    MENUITEMINFO mi;
    memset(&mi, 0, sizeof(mi));
    mi.cbSize = sizeof(mi);
    mi.fMask = MIIM_TYPE | MIIM_SUBMENU;
    mi.dwTypeData = buf;
    mi.cch = sizeof(buf);
    if (GetMenuItemInfo(parent, i, TRUE, &mi) && mi.hSubMenu && !strcmp(buf, name)) return mi.hSubMenu;
  }
  HMENU sub = CreatePopupMenu();
  MENUITEMINFO mi;
  memset(&mi, 0, sizeof(mi));
  mi.cbSize = sizeof(mi);
  mi.fMask = MIIM_TYPE | MIIM_SUBMENU;
  mi.fType = MFT_STRING;
  mi.hSubMenu = sub;
  mi.dwTypeData = (char *)name;
  InsertMenuItem(parent, 0, TRUE, &mi); // on top: the extensions' own entries come before third-party submenus
  return sub;
}

// Adds "Import AAF..." to Extensions > dmajorsound > OLAAF when REAPER builds its Extensions menu.
static void menuHook(const char *menuId, void *menu, int flag) {
  if (flag != 0 || !menu || !g_cmdImport || strcmp(menuId, "Main extensions")) return;
  HMENU tool = findOrAddSubmenu(findOrAddSubmenu((HMENU)menu, "dmajorsound"), "OLAAF");
  MENUITEMINFO mi;
  memset(&mi, 0, sizeof(mi));
  mi.cbSize = sizeof(mi);
  mi.fMask = MIIM_TYPE | MIIM_ID;
  mi.fType = MFT_STRING;
  mi.wID = (UINT)g_cmdImport;
  mi.dwTypeData = (char *)"Import AAF...";
  InsertMenuItem(tool, GetMenuItemCount(tool), TRUE, &mi);
}

// ---------------------------------------------------------------- Project import (an .aaf opened as a project)

// Tells REAPER which files OLAAF opens as projects: those ending in .aaf.
static bool wantProjectFile(const char *fn) { return fn && lower(fileExt(fn)) == "aaf"; }

// Lists the file types for REAPER's Open project dialog: just AAF.
static const char *enumFileExtensions(int i, char **desc) {
  if (i == 0) {
    if (desc) *desc = (char *)"AAF projects (OLAAF)";
    return "AAF";
  }
  if (desc) *desc = nullptr;
  return nullptr;
}

// Opens an AAF as a new REAPER project: runs the import with the modal dialog, then hands REAPER the project text
// line by line. The audio goes next to the AAF unless the dialog says otherwise. Returns 0 on success and -1 when the
// import failed or was closed.
static int loadProjectUnguarded(const char *fn, ProjectStateContext *ctx) {
  BusyGuard busy("opening an AAF as a project");
  ImportOptions opt;
  opt.toNative = toNativeColor;
  opt.destDir = dirName(fn);
  Importer imp;
  MediaReport rep;
  int merged = 0;
  std::string err;
  if (!runImport(fn, opt, imp, rep, merged, err)) {
    showProblem("Opening " + baseName(fn), err);
    return -1;
  }
  std::string rpp = imp.projectRpp(opt);
  size_t p = 0;
  while (p < rpp.size()) {
    size_t e = rpp.find('\n', p);
    if (e == std::string::npos) e = rpp.size();
    std::string line = rpp.substr(p, e - p);
    ctx->AddLine("%s", line.c_str());
    p = e + 1;
  }
  ShowMessageBox(summary(imp, rep, merged).c_str(), "OLAAF", 0);
  return 0;
}

// REAPER's project import hook: the import above, with any exception caught and logged (see guarded). Returns 0 on
// success and -1 when the import failed or was closed.
static int loadProject(const char *fn, ProjectStateContext *ctx) {
  int result = -1;
  guarded("opening an AAF as a project", [&]() { result = loadProjectUnguarded(fn, ctx); });
  return result;
}

// The project import registration for REAPER.
static project_import_register_t g_projImport = {wantProjectFile, enumFileExtensions, loadProject};

// ---------------------------------------------------------------- Entry

// The keyboard hook: keys go to the import dialog first while it is open (see dialogTranslateKey).
// Why (2026-11-23, commit 24de691): keys reach the import window through REAPER's accelerator hook: without it M (mute)
// did not work in the window on Windows.
static int translateAccel(MSG *msg, accelerator_register_t *) { return olaaf::dialogTranslateKey(msg); }
static accelerator_register_t g_accel = {translateAccel, true, nullptr};

// REAPER calls this when it loads the extension (with `rec`) and when it quits (without). Loading checks the API,
// cleans up what older versions and earlier sessions left behind, and registers the action, the project import, the
// menu and the keyboard hook. Quitting deletes the session's temp folder and unregisters everything.
extern "C" REAPER_PLUGIN_DLL_EXPORT int REAPER_PLUGIN_ENTRYPOINT(REAPER_PLUGIN_HINSTANCE hInstance,
                                                                 reaper_plugin_info_t *rec) {
  if (!rec) {
    errorLogShutdown(); // REAPER quits normally: not a crash
    removeTree(sessionTempFolder());
    plugin_register("-hookcommand2", (void *)onAction);
    plugin_register("-projectimport", &g_projImport);
    plugin_register("-hookcustommenu", (void *)menuHook);
    plugin_register("-accelerator", &g_accel);
    return 0;
  }
  if (rec->caller_version != REAPER_PLUGIN_VERSION || !rec->GetFunc) return 0;
  if (REAPERAPI_LoadAPI(rec->GetFunc) != 0) return 0;
  moveOldOlaafFolder();
  cleanOldTempFolders();
  errorLogInit(); // also notes a REAPER session that ended while OLAAF was busy
  progressSetInstance((void *)hInstance);
  dialogSetInstance((void *)hInstance);

  // Why (2026-12-09, 1.0.2, commit 2f47823): the action's name in the action list stayed the same when the menu
  // moved.
  static custom_action_register_t act = {0, "DMAJORSOUND_OLAAF_IMPORT", "OLAAF: Import AAF into current project...",
                                         nullptr};
  g_cmdImport = plugin_register("custom_action", &act);
  plugin_register("hookcommand2", (void *)onAction);
  plugin_register("projectimport", &g_projImport);
  AddExtensionsMainMenu();
  plugin_register("hookcustommenu", (void *)menuHook);
  plugin_register("accelerator", &g_accel);
  return 1;
}
