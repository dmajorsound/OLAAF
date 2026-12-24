// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The bridge to libAAF: AafFile opens an AAF, turns its tracks, clips, fades, automation, media,
// video and markers into the session model (model.h), and later writes embedded audio out of it.

#pragma once
#include "model.h"

struct AAF_Iface; // libAAF's reader context, declared here so that libaaf.h stays out of this header.

namespace olaaf {

// Options passed on to libAAF's Pro Tools handling.
struct ReadOptions {
  bool proToolsTrueFades = true; // Turn Pro Tools' rendered fade clips into real fades.
  bool proToolsRemoveSAE = true; // Drop Pro Tools' "sample accurate edit" micro clips.
};

// One opened AAF. The libAAF context stays alive as long as this object, because embedded media is
// extracted from it after loading.
class AafFile {
public:
  AafFile() = default;
  ~AafFile();
  AafFile(const AafFile &) = delete;
  AafFile &operator=(const AafFile &) = delete;

  // Parses the AAF at `path` into `out`. Returns false and sets `error` on failure.
  bool load(const std::string &path, const ReadOptions &opt, Session *out, std::string *error);

  // Writes an embedded essence as a WAV file into `dir`. Returns the written path, or "" on failure.
  std::string extractEmbedded(const Media &m, const std::string &dir);

private:
  ::AAF_Iface *aafi_ = nullptr;
};

} // namespace olaaf
