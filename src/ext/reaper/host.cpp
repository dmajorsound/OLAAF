// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The services declared in host.h.

#include "host.h"

#include <cstdlib>

#include "../../core/peaks.h"
#include "../../core/util.h"
#include "../clipboard.h"
#include "../system_open.h"
#include "../update.h"
#include "api.h"
#include "choices_store.h"
#include "preview.h"
#include "settings.h"

namespace olaaf {

double projectSampleRate() {
  if (GetSetProjectInfo(nullptr, "PROJECT_SRATE_USE", 0, false) >= 0.5)
    return GetSetProjectInfo(nullptr, "PROJECT_SRATE", 0, false);
  char rate[64] = "";
  return GetAudioDeviceInfo("SRATE", rate, sizeof(rate)) ? atof(rate) : 0.0;
}

// Picks a color with REAPER's own chooser. Returns false on Cancel.
static bool pickColor(HWND parent, uint32_t *rgb) {
  int color = (int)toNativeColor(*rgb);
  if (!GR_SelectColor(parent, &color)) return false;
  int r = 0, g = 0, b = 0;
  ColorFromNative(color, &r, &g, &b);
  *rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
  return true;
}

// Picks a file with REAPER's own chooser. Returns false on Cancel.
static bool pickFile(const char *title, std::string *path) {
  char file[4096] = "";
  if (!GetUserFileNameForRead(file, title, "")) return false;
  *path = file;
  return true;
}

// Returns the tracks of the open project as pairs of GUID and name. A track without a name is "Track 3".
static std::vector<std::pair<std::string, std::string>> projectTracks() {
  std::vector<std::pair<std::string, std::string>> tracks;
  const int count = CountTracks(nullptr);
  for (int i = 0; i < count; i++) {
    MediaTrack *track = GetTrack(nullptr, i);
    char guid[64] = "", name[512] = "";
    if (!track || !GetSetMediaTrackInfo_String(track, "GUID", guid, false)) continue;
    GetSetMediaTrackInfo_String(track, "P_NAME", name, false);
    tracks.push_back({guid, name[0] ? std::string(name) : strprintf("Track %d", i + 1)});
  }
  return tracks;
}

DialogHost makeHost() {
  DialogHost h;
  h.pickColor = pickColor;
  h.pickFile = pickFile;
  h.editCursor = GetCursorPosition;
  h.projectFps = [](bool *drop) { return TimeMap_curFrameRate(nullptr, drop); };
  h.projectSrate = projectSampleRate;
  h.playPreview = preview::play;
  h.stopPreview = preview::stop;
  h.previewPos = preview::position;
  h.playTimeline = preview::playTimeline;
  h.openUrl = openWebPage;
  h.revealFile = revealInFileBrowser;
  h.copyText = copyTextToClipboard;

  h.projectTracks = projectTracks;

  // Waveforms and embedded audio unpacked for the dialog go only into this REAPER session's temp folder and are
  // deleted after the import (or when the window closes without one). Nothing goes into REAPER's own folders.
  PeakCache::setDiskFolder(joinPath(sessionTempFolder(), "peaks"));
  h.embeddedDir = [](const std::string &aafPath) {
    return joinPath(joinPath(sessionTempFolder(), "embedded"), embeddedCacheName(aafPath));
  };

  // The choices per AAF and the small settings live in REAPER's extension settings (reaper-extstate.ini).
  h.loadChoices = loadChoicesSetting;
  h.saveChoices = saveChoicesSetting;
  h.getSetting = readSetting;
  h.setSetting = writeSetting;
  return h;
}

} // namespace olaaf
