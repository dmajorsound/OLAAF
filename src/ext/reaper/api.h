// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The part of REAPER's API that OLAAF uses. Every file that calls REAPER includes this one instead of REAPER's own
// headers. main.cpp defines REAPERAPI_IMPLEMENT first and so holds the function pointers.

#pragma once
#include <cstdint>

// Only the REAPER API functions named here are loaded (REAPERAPI_MINIMAL), which keeps the extension working with
// every REAPER version that has them.
#define REAPERAPI_MINIMAL
#define REAPERAPI_WANT_AddExtensionsMainMenu
#define REAPERAPI_WANT_ColorToNative
#define REAPERAPI_WANT_ColorFromNative
#define REAPERAPI_WANT_GR_SelectColor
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

// REAPER's headers bring in windows.h or SWELL, which define min and max as macros.
#undef min
#undef max

namespace olaaf {

// Converts a 0xRRGGBB color to the order REAPER keeps colors in on this system.
// Why (2026-11-26, commit 8184f6c): the extension asks REAPER for the system's own color order instead of writing a
// fixed byte order; the command line tool, which has no REAPER, keeps 0x01BBGGRR. Bernd confirmed on 2026-12-13 that
// the colors come out right in REAPER.
inline uint32_t toNativeColor(uint32_t rgb) {
  return (uint32_t)ColorToNative((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

// The same with the flag REAPER wants on a color of a track or marker, so that it is used at all.
inline int customColor(uint32_t rgb) { return (int)(toNativeColor(rgb) | 0x1000000); }

} // namespace olaaf
