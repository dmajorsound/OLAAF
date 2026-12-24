// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Opens an AAF with libAAF, lets AafTranslator fill the session from it, and writes embedded audio out of it.

#include "aaf_reader.h"
#include "aaf_translator.h"
#include "util.h"

#include <cstdlib>

extern "C" {
#include <libaaf/ProTools.h>
}

namespace olaaf {

// libAAF's log callback. `user` is the session's list of warnings: errors end up there, prefixed with "AAF: ", instead
// of on the console.
static void logCallback(struct aafLog *, void *, int, int type, const char *, const char *, int, const char *msg,
                        void *user) {
  if (type == VERB_ERROR && msg && user) ((std::vector<std::string> *)user)->push_back(std::string("AAF: ") + msg);
}

// Releases the libAAF context and everything it read.
AafFile::~AafFile() {
  if (aafi_) aafi_release(&aafi_);
}

// Opens the AAF with libAAF and fills the session. Returns false with a readable message in `error` when libAAF
// cannot start or cannot read the file. The session must outlive this object, because later errors go there too.
bool AafFile::load(const std::string &path, const ReadOptions &opt, Session *s, std::string *error) {
  aafi_ = aafi_alloc(nullptr);
  if (!aafi_) {
    if (error) *error = "Could not start the AAF reader.";
    return false;
  }
  aafi_set_debug(aafi_, VERB_ERROR, 0, nullptr, logCallback, &s->warnings);

  int proTools = 0;
  if (opt.proToolsTrueFades) proTools |= AAFI_PROTOOLS_OPT_REPLACE_CLIP_FADES;
  if (opt.proToolsRemoveSAE) proTools |= AAFI_PROTOOLS_OPT_REMOVE_SAMPLE_ACCURATE_EDIT;
  aafi_set_option_int(aafi_, "protools", proTools);
  // Let libAAF look for linked media next to the AAF; OLAAF does its own, wider search afterwards.
  aafi_set_option_str(aafi_, "media_location", dirName(path).c_str());

  if (aafi_load_file(aafi_, path.c_str())) {
    if (error) *error = "This file could not be read as AAF.";
    return false;
  }
  AafTranslator(aafi_, *s).run(path);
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
