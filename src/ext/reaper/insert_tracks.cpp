// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The tracks, items, envelopes and markers of an import, put into the open project (see insert_tracks.h).

#include "insert_tracks.h"

#include <map>
#include <memory>
#include <string>

#include "../../core/track_template.h"
#include "api.h"
#include "problems.h"

namespace olaaf {

// Adds an envelope to a track that has none: its block goes into the track's state chunk, before the items.
static void addEnvelope(MediaTrack *track, const std::string &block) {
  const int size = 8 << 20;
  std::unique_ptr<char[]> buffer(new char[size]); // not filled with zeros: most tracks need only a little of it
  buffer[0] = 0;
  if (!GetTrackStateChunk(track, buffer.get(), size, false)) return;
  std::string chunk = buffer.get();
  size_t at = chunk.find("\n<ITEM");
  if (at == std::string::npos) at = chunk.rfind("\n>");
  if (at == std::string::npos) return;
  chunk.insert(at + 1, block);
  SetTrackStateChunk(track, chunk.c_str(), false);
}

// Replaces what an existing track's volume or pan envelope has over the AAF's time range; outside it the track's own
// points stay. A track without such an envelope gets one.
static void overwriteEnvelope(MediaTrack *track, const char *chunkName, const std::vector<GainPoint> &points,
                              const std::string &block, const TrackChunk &range) {
  if (points.empty()) return;
  TrackEnvelope *envelope = GetTrackEnvelopeByChunkName(track, chunkName);
  if (!envelope) {
    addEnvelope(track, block);
    return;
  }
  DeleteEnvelopePointRange(envelope, range.rangeStart - 0.001, range.rangeEnd + 0.001);
  const bool pan = &points == &range.panEnv; // only volume has a fader scale
  const int mode = GetEnvelopeScalingMode(envelope);
  bool noSort = true;
  for (const GainPoint &p : points)
    InsertEnvelopePoint(envelope, p.time, pan ? p.gain : ScaleToEnvelopeMode(mode, p.gain), 0, 0, false, &noSort);
  Envelope_SortPoints(envelope);
}

// Puts a track's items and envelopes on an existing track ("match tracks").
static void fillExistingTrack(MediaTrack *track, const TrackChunk &chunk) {
  overwriteEnvelope(track, "<VOLENV2", chunk.volEnv, chunk.volEnvChunk, chunk);
  overwriteEnvelope(track, "<PANENV2", chunk.panEnv, chunk.panEnvChunk, chunk);
  for (const std::string &text : chunk.items)
    if (MediaItem *item = AddMediaItemToTrack(track)) SetItemStateChunk(item, text.c_str(), false);
}

// Makes every item on a track as long as its file, for a picture chosen by hand.
static void fitItemsToFiles(MediaTrack *track) {
  for (int i = 0; i < CountTrackMediaItems(track); i++) {
    MediaItem *item = GetTrackMediaItem(track, i);
    MediaItem_Take *take = item ? GetActiveTake(item) : nullptr;
    PCM_source *source = take ? GetMediaItemTake_Source(take) : nullptr;
    bool inBeats = false;
    const double length = source ? GetMediaSourceLength(source, &inBeats) : 0.0;
    if (length > 0 && !inBeats) SetMediaItemInfo_Value(item, "D_LENGTH", length);
  }
}

// Inserts a new track at an index. Its color and folder structure are set through the API, so they are right on every
// platform.
static void insertTrack(int index, const TrackChunk &chunk) {
  InsertTrackAtIndex(index, false);
  MediaTrack *track = GetTrack(nullptr, index);
  if (!track) return;
  SetTrackStateChunk(track, chunk.text.c_str(), false);
  if (chunk.color) SetMediaTrackInfo_Value(track, "I_CUSTOMCOLOR", customColor(chunk.color));
  SetMediaTrackInfo_Value(track, "I_FOLDERDEPTH", chunk.folderDepth);
  if (chunk.videoFromFile) fitItemsToFiles(track);
}

// Returns the project's tracks by their GUID.
static std::map<std::string, MediaTrack *> tracksByGuid() {
  std::map<std::string, MediaTrack *> tracks;
  const int count = CountTracks(nullptr);
  for (int i = 0; i < count; i++) {
    MediaTrack *track = GetTrack(nullptr, i);
    char guid[64] = "";
    if (track && GetSetMediaTrackInfo_String(track, "GUID", guid, false)) tracks.emplace(guid, track);
  }
  return tracks;
}

// Returns the tracks to build: the AAF's, inside the track template's stems and routing when one is chosen.
static std::vector<TrackChunk> chunksToBuild(Importer &importer, const ImportOptions &opt, int existingTracks) {
  std::vector<TrackChunk> chunks = importer.trackChunks(opt);
  if (opt.trackTemplate.empty()) return chunks;
  std::vector<TemplateTrack> stems;
  std::string error;
  if (!readTrackTemplate(opt.trackTemplate, &stems, &error)) {
    consoleProblem("Track template", error + " The AAF is imported without it.");
    return chunks;
  }
  return applyTrackTemplate(chunks, stems, opt.folders ? importer.session().folders : std::vector<Folder>(),
                            existingTracks);
}

// Adds the AAF's markers and regions.
static void insertMarkers(const std::vector<Marker> &markers, double offset) {
  for (const Marker &m : markers) {
    const std::string &name = m.name.empty() ? m.comment : m.name;
    AddProjectMarker2(nullptr, m.len > 0, m.pos + offset, m.pos + m.len + offset, name.c_str(), -1,
                      m.color ? customColor(m.color) : 0);
  }
}

void insertIntoProject(Importer &importer, const ImportOptions &opt) {
  Undo_BeginBlock2(nullptr);
  PreventUIRefresh(1);
  const std::map<std::string, MediaTrack *> existing = tracksByGuid();
  const int firstNew = CountTracks(nullptr);
  int added = 0;
  for (const TrackChunk &chunk : chunksToBuild(importer, opt, firstNew)) {
    // A matched track that is gone (deleted while the window was open) becomes a new track after all.
    const auto match = existing.find(chunk.targetGuid);
    if (match != existing.end()) fillExistingTrack(match->second, chunk);
    else insertTrack(firstNew + added++, chunk);
  }
  if (opt.markers) insertMarkers(importer.session().markers, opt.tcOffset);
  PreventUIRefresh(-1);
  TrackList_AdjustWindows(false);

  // Build the waveforms right away instead of when the items are first drawn.
  Main_OnCommand(40047, 0); // Peaks: Build any missing peaks
  UpdateArrange();
  Undo_EndBlock2(nullptr, "OLAAF: Import AAF", -1);
}

} // namespace olaaf
