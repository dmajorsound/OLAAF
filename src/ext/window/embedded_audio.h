// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Unpacking the audio inside an AAF in the background, for waveforms and listening before the import.
//
// Audio inside the AAF is unpacked on a worker thread, one AAF at a time, so the waveforms and listening work
// before the import. The window takes the unpacked files on its timer (embedPoll).

#pragma once
#include "../dialog.h"
#include "state.h"

namespace olaaf {

// The window's side, on its timer: unpacked files go into the session, and a finished AAF gets its waveforms.
void embedPoll(State *st);

// Stops unpacking (one AAF, or all with nullptr) and waits for the file being unpacked.
void embedCancel(State *st, Importer *imp);

// When the shown AAF has audio inside: uses an earlier unpacking, or asks (once per AAF).
void embedCheck(State *st);

// The answer to that question: unpack now in the background, or show the items only and unpack on import.
void embedAnswer(State *st, bool load);

} // namespace olaaf
