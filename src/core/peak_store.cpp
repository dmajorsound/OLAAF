// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Waveform overviews on disk (see peak_overview.h): one small file per media file, named by a hash of its path. A saved
// overview is used only while the media file has the same size and date as when it was read.

#include "peak_overview.h"
#include "util.h"

#include <cstdio>
#include <cstring>
#include <mutex>

namespace olaaf {

static std::string g_diskDir;
static std::mutex g_diskMu;

// Sets the folder for saved waveforms and trims it to the newest 2 GB.
void setPeakFolder(const std::string &dir) {
  {
    std::lock_guard<std::mutex> l(g_diskMu);
    g_diskDir = dir;
  }
  if (!dir.empty()) trimFolder(dir, 2000ull << 20); // keeps the newest 2 GB
}

// The first bytes of every waveform file, with a format version.
static const char kPeakMagic[8] = {'O', 'L', 'P', 'K', '0', '0', '0', '1'};

// Returns the waveform file for a media path, or "" when waveforms are not kept on disk.
static std::string diskName(const std::string &path) {
  std::lock_guard<std::mutex> l(g_diskMu);
  if (g_diskDir.empty()) return "";
  return joinPath(g_diskDir, strprintf("%016llx.olpk", (unsigned long long)textHash(path)));
}

// Loads a saved waveform. Returns nullptr when there is none, when it belongs to another file with the same hash,
// when the media file changed since (size or date), or when the file is damaged.
std::shared_ptr<PeakOverview> loadPeaks(const std::string &path) {
  std::string name = diskName(path);
  uint64_t size = 0;
  int64_t changed = 0;
  if (name.empty() || !fileStamp(path, &size, &changed)) return nullptr;
  FILE *f = openUtf8(name, "rb");
  if (!f) return nullptr;
  auto p = std::make_shared<PeakOverview>();
  bool ok = false;
  do {
    char magic[8];
    uint64_t sz, fineN, coarseN, blocks, cblocks;
    int64_t ch;
    int32_t channels, rate;
    uint32_t plen;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, kPeakMagic, 8)) break;
    if (fread(&plen, 4, 1, f) != 1 || plen > 65536) break;
    std::string stored(plen, '\0');
    if (plen && fread(&stored[0], 1, plen, f) != plen) break;
    if (stored != path) break; // another file with the same hash
    if (fread(&sz, 8, 1, f) != 1 || fread(&ch, 8, 1, f) != 1 || sz != size || ch != changed) break;
    if (fread(&channels, 4, 1, f) != 1 || fread(&rate, 4, 1, f) != 1) break;
    if (fread(&blocks, 8, 1, f) != 1 || fread(&cblocks, 8, 1, f) != 1) break;
    if (fread(&fineN, 8, 1, f) != 1 || fread(&coarseN, 8, 1, f) != 1) break;
    if (channels <= 0 || channels > 64 || fineN != blocks * (uint64_t)channels ||
        coarseN != cblocks * (uint64_t)channels || fineN > (1ull << 32))
      break;
    p->channels = channels;
    p->rate = rate;
    p->blocks = (size_t)blocks;
    p->coarseBlocks = (size_t)cblocks;
    p->fine.resize((size_t)fineN);
    p->coarse.resize((size_t)coarseN);
    if (fineN && fread(p->fine.data(), 1, (size_t)fineN, f) != fineN) break;
    if (coarseN && fread(p->coarse.data(), 1, (size_t)coarseN, f) != coarseN) break;
    ok = true;
  } while (false);
  fclose(f);
  return ok ? p : nullptr;
}

// Saves a waveform: written to a ".part" file first and renamed when complete, so a crash cannot leave a half-written
// waveform behind.
void savePeaks(const std::string &path, const PeakOverview &p) {
  std::string name = diskName(path);
  uint64_t size = 0;
  int64_t changed = 0;
  if (name.empty() || !fileStamp(path, &size, &changed)) return;
  makeDirs(dirName(name));
  std::string tmp = name + ".part";
  FILE *f = openUtf8(tmp, "wb");
  if (!f) return;
  uint32_t plen = (uint32_t)path.size();
  int32_t channels = p.channels, rate = p.rate;
  uint64_t blocks = p.blocks, cblocks = p.coarseBlocks, fineN = p.fine.size(), coarseN = p.coarse.size();
  bool ok = fwrite(kPeakMagic, 1, 8, f) == 8 && fwrite(&plen, 4, 1, f) == 1 &&
            (!plen || fwrite(path.data(), 1, plen, f) == plen) && fwrite(&size, 8, 1, f) == 1 &&
            fwrite(&changed, 8, 1, f) == 1 && fwrite(&channels, 4, 1, f) == 1 && fwrite(&rate, 4, 1, f) == 1 &&
            fwrite(&blocks, 8, 1, f) == 1 && fwrite(&cblocks, 8, 1, f) == 1 && fwrite(&fineN, 8, 1, f) == 1 &&
            fwrite(&coarseN, 8, 1, f) == 1 && (!fineN || fwrite(p.fine.data(), 1, fineN, f) == fineN) &&
            (!coarseN || fwrite(p.coarse.data(), 1, coarseN, f) == coarseN);
  fclose(f);
  if (ok) ok = renamePath(tmp, name);
  if (!ok) removePath(tmp);
}

} // namespace olaaf
