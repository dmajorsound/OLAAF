// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The helpers declared in util.h, plus the small model helpers (Session::firstClip and the timecode conversions)
// declared in model.h. All file system access goes through std::filesystem with UTF-8 paths, so names with umlauts
// and other non-ASCII characters work on Windows too.

#include <cstdlib>
#include <vector>
#include "util.h"
#include "model.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <chrono>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

// A short name for std::filesystem, used throughout this file.
namespace fs = std::filesystem;

namespace olaaf {

// Turns a UTF-8 string into a file system path. Windows needs the explicit UTF-8 conversion; elsewhere paths are
// UTF-8 already.
static fs::path P(const std::string &s) {
#if defined(_WIN32)
  return fs::u8path(s);
#else
  return fs::path(s);
#endif
}

// Turns a file system path back into a UTF-8 string (the counterpart of P).
static std::string S(const fs::path &p) {
#if defined(_WIN32)
  return p.u8string();
#else
  return p.string();
#endif
}

// Lower-cases ASCII letters. Bytes of UTF-8 sequences are left as they are.
std::string lower(std::string s) {
  for (auto &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

// Returns the text after the last dot of the file name, or "" when the name has no dot.
std::string fileExt(const std::string &path) {
  std::string b = baseName(path);
  size_t d = b.rfind('.');
  return d == std::string::npos ? "" : b.substr(d + 1);
}

// Returns everything after the last slash or backslash.
std::string baseName(const std::string &path) {
  size_t s = path.find_last_of("/\\");
  return s == std::string::npos ? path : path.substr(s + 1);
}

// Returns the file name without its extension.
std::string stemName(const std::string &path) {
  std::string b = baseName(path);
  size_t d = b.rfind('.');
  return d == std::string::npos ? b : b.substr(0, d);
}

// Returns everything before the last slash or backslash, or "." for a bare file name.
std::string dirName(const std::string &path) {
  size_t s = path.find_last_of("/\\");
  return s == std::string::npos ? "." : path.substr(0, s);
}

// Joins a folder and a name. No separator is added when the folder already ends with one.
std::string joinPath(const std::string &a, const std::string &b) {
  if (a.empty()) return b;
  char last = a.back();
  if (last == '/' || last == '\\') return a + b;
#if defined(_WIN32)
  return a + "\\" + b;
#else
  return a + "/" + b;
#endif
}

// True for an existing regular file; folders and errors count as "not there".
bool fileExists(const std::string &path) {
  std::error_code ec;
  return !path.empty() && fs::is_regular_file(P(path), ec);
}

// Reads a file's size and last write time. The time is only compared with earlier stamps of the same file, so its
// unit does not matter.
bool fileStamp(const std::string &path, uint64_t *size, int64_t *changed) {
  std::error_code ec;
  auto sz = fs::file_size(P(path), ec);
  if (ec) return false;
  auto t = fs::last_write_time(P(path), ec);
  if (ec) return false;
  *size = (uint64_t)sz;
  *changed = (int64_t)t.time_since_epoch().count();
  return true;
}

// Renames a file or folder. Returns false on any error instead of throwing.
bool renamePath(const std::string &from, const std::string &to) {
  std::error_code ec;
  fs::rename(P(from), P(to), ec);
  return !ec;
}

// Deletes a single file or empty folder, ignoring errors (a file that is already gone is fine).
void removePath(const std::string &path) {
  std::error_code ec;
  fs::remove(P(path), ec);
}

// Keeps a cache folder below a size limit: collects the files with their age and size, then deletes the oldest ones
// until the rest fits.
void trimFolder(const std::string &dir, uint64_t maxBytes) {
  std::error_code ec;
  std::vector<std::pair<fs::file_time_type, std::pair<fs::path, uint64_t>>> files;
  uint64_t total = 0;
  for (fs::directory_iterator it(P(dir), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    if (!it->is_regular_file(e2)) continue;
    uint64_t sz = (uint64_t)it->file_size(e2);
    if (e2) continue;
    files.push_back({it->last_write_time(e2), {it->path(), sz}});
    total += sz;
  }
  if (total <= maxBytes) return;
  std::sort(files.begin(), files.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  for (auto &f : files) {
    if (total <= maxBytes) break;
    std::error_code e3;
    if (fs::remove(f.second.first, e3)) total -= f.second.second;
  }
}

// Like trimFolder, for a folder whose entries are folders. A folder's age is the newest change of any file inside it,
// so a folder that is still in use is kept.
void trimSubfolders(const std::string &dir, uint64_t maxBytes) {
  std::error_code ec;
  std::vector<std::pair<fs::file_time_type, std::pair<fs::path, uint64_t>>> dirs;
  uint64_t total = 0;
  for (fs::directory_iterator it(P(dir), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    if (!it->is_directory(e2)) continue;
    uint64_t sz = 0;
    fs::file_time_type newest = it->last_write_time(e2);
    for (fs::recursive_directory_iterator f(it->path(), e2), fe; !e2 && f != fe; f.increment(e2)) {
      std::error_code e3;
      if (!f->is_regular_file(e3)) continue;
      sz += (uint64_t)f->file_size(e3);
      auto t = f->last_write_time(e3);
      if (!e3 && t > newest) newest = t;
    }
    dirs.push_back({newest, {it->path(), sz}});
    total += sz;
  }
  if (total <= maxBytes) return;
  std::sort(dirs.begin(), dirs.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  for (auto &d : dirs) {
    if (total <= maxBytes) break;
    std::error_code e4;
    fs::remove_all(d.second.first, e4);
    if (!e4) total -= d.second.second;
  }
}

// Returns "<system temp>/OLAAF-<process id>". The process id keeps two running REAPERs apart; "" when the system has
// no temp folder.
// Why (2026-12-09, 1.0.3, commit 302f448): waveforms and unpacked audio used to stay in REAPER's resource folder; now
// they live only in the system temp folder and are removed after the import or Cancel.
std::string sessionTempFolder() {
  std::error_code ec;
  fs::path t = fs::temp_directory_path(ec);
  if (ec || t.empty()) return "";
#ifdef _WIN32
  unsigned long pid = (unsigned long)_getpid();
#else
  unsigned long pid = (unsigned long)getpid();
#endif
  return (t / ("OLAAF-" + std::to_string(pid))).u8string();
}

// Deletes the OLAAF-* folders in the system temp folder whose newest file is more than a day old. A folder in use by
// a running REAPER is written to all the time and stays.
// Why (2026-12-09, 1.0.3, commit 302f448): a crash leaves its temp folder behind; after a day it is removed at the next
// start.
void cleanOldTempFolders() {
  std::error_code ec;
  fs::path t = fs::temp_directory_path(ec);
  if (ec || t.empty()) return;
  auto now = fs::file_time_type::clock::now();
  for (fs::directory_iterator it(t, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    std::string n = it->path().filename().u8string();
    if (n.rfind("OLAAF-", 0) != 0 || !it->is_directory(e2)) continue;
    fs::file_time_type newest = it->last_write_time(e2);
    for (fs::recursive_directory_iterator f(it->path(), e2), fe; !e2 && f != fe; f.increment(e2)) {
      std::error_code e3;
      auto w = f->last_write_time(e3);
      if (!e3 && w > newest) newest = w;
    }
    if (now - newest > std::chrono::hours(24)) fs::remove_all(it->path(), e2);
  }
}

// Deletes a folder with everything in it. An empty path counts as done. Returns false if the folder is still there
// afterwards.
bool removeTree(const std::string &dir) {
  if (dir.empty()) return true;
  std::error_code ec;
  fs::remove_all(P(dir), ec);
  return !fs::exists(P(dir), ec);
}

// Returns the names of the regular files directly in a folder, in no particular order.
std::vector<std::string> listFiles(const std::string &dir) {
  std::vector<std::string> out;
  std::error_code ec;
  for (fs::directory_iterator it(P(dir), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    if (it->is_regular_file(e2)) out.push_back(it->path().filename().u8string());
  }
  return out;
}

// Creates a folder with all missing parents and confirms it exists.
bool makeDirs(const std::string &path) {
  std::error_code ec;
  fs::create_directories(P(path), ec);
  return fs::is_directory(P(path), ec);
}

// Copies a file over an existing one. Returns false on any error.
bool copyFile(const std::string &from, const std::string &to) {
  std::error_code ec;
  fs::copy_file(P(from), P(to), fs::copy_options::overwrite_existing, ec);
  return !ec;
}

// Replaces the characters that are not allowed in file names on Windows or macOS with "_". Trailing spaces and dots
// go too (Windows drops them silently), and an empty result becomes "audio".
std::string safeFileName(const std::string &name) {
  std::string o;
  for (char c : name) {
    if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' ||
        (unsigned char)c < 32)
      o += '_';
    else o += c;
  }
  while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
  return o.empty() ? "audio" : o;
}

// Finds a path that does not exist yet by adding -1, -2 ... before the extension, so an existing file is never
// overwritten.
std::string uniquePath(const std::string &path) {
  if (!fileExists(path)) return path;
  std::string d = dirName(path), st = stemName(path), e = fileExt(path);
  for (int i = 1; i < 100000; i++) {
    std::string p = joinPath(d, st + "-" + std::to_string(i) + (e.empty() ? "" : "." + e));
    if (!fileExists(p)) return p;
  }
  return path;
}

// Returns the value of one hexadecimal digit, or -1 for any other character.
static int hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Turns a file URI as written in AAF files into a local path: removes "file://" and the host part, decodes %20 and
// the other percent escapes, and on Windows removes the slash before the drive letter.
std::string uriToPath(const std::string &uri) {
  std::string u = uri;
  if (lower(u.substr(0, 7)) == "file://") {
    u = u.substr(7);
    // Drop the host part ("localhost/..." or an empty host before "/...").
    if (!u.empty() && u[0] != '/') {
      size_t s = u.find('/');
      u = s == std::string::npos ? "" : u.substr(s);
    }
  }
  std::string o;
  for (size_t i = 0; i < u.size(); i++) {
    if (u[i] == '%' && i + 2 < u.size() && hexv(u[i + 1]) >= 0 && hexv(u[i + 2]) >= 0) {
      o += (char)(hexv(u[i + 1]) * 16 + hexv(u[i + 2]));
      i += 2;
    } else o += u[i];
  }
#if defined(_WIN32)
  // "/E:/Projects/x.wav" -> "E:/Projects/x.wav"
  if (o.size() > 2 && o[0] == '/' && o[2] == ':') o = o.substr(1);
#endif
  return o;
}

// Walks a folder tree once and lists every file as (lower-case name, full path). Folders that cannot be read are
// skipped, deeper levels than maxDepth are not entered, and the walk stops after maxFiles entries because a whole
// disk is not a media folder.
void indexFolder(const std::string &dir, int maxDepth, std::vector<std::pair<std::string, std::string>> *out,
                 size_t maxFiles) {
  std::error_code ec;
  if (dir.empty() || !fs::is_directory(P(dir), ec)) return;
  fs::recursive_directory_iterator it(P(dir), fs::directory_options::skip_permission_denied, ec), end;
  size_t seen = 0;
  for (; it != end && !ec; it.increment(ec)) {
    if (++seen > maxFiles) break; // a whole disk is not a media folder
    if (it.depth() > maxDepth) {
      it.disable_recursion_pending();
      continue;
    }
    if (it->is_regular_file(ec)) out->push_back({lower(S(it->path().filename())), S(it->path())});
  }
}

// printf-style formatting into a std::string. Longer results are cut at 4095 characters, which is plenty for names,
// paths and report lines.
std::string strprintf(const char *fmt, ...) {
  char buf[4096];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  return buf;
}

// ---- Model helpers (declared in model.h) ----

// Returns the position of the earliest clip on any track, or the composition start when there are no clips.
double Session::firstClip() const {
  double f = 0;
  bool any = false;
  for (auto &t : tracks)
    for (auto &c : t.clips)
      if (!any || c.pos < f) {
        f = c.pos;
        any = true;
      }
  return any ? f : start;
}

// Formats seconds as timecode "HH:MM:SS:FF" (with a leading "-" for negative times). A tiny epsilon keeps exact frame
// positions from rounding down to the previous frame.
std::string formatTC(double seconds, double fps) {
  bool neg = seconds < 0;
  if (neg) seconds = -seconds;
  int ifps = (int)std::lround(fps);
  long long frames = (long long)std::floor(seconds * fps + 1e-6);
  int ff = (int)(frames % ifps);
  long long tot = frames / ifps;
  return strprintf("%s%02lld:%02lld:%02lld:%02d", neg ? "-" : "", tot / 3600, (tot / 60) % 60, tot % 60, ff);
}

// Parses typed timecode into seconds. It accepts "10:00:00:00", "10;00;00;00", "10.00.00.00" and plain digits
// ("10000000", or "1000" = 00:00:10:00). Fields are filled from the right (frames, seconds, minutes, hours) like a
// timecode keypad. Returns false for anything that is not a valid timecode at this frame rate.
bool parseTC(const std::string &s, double fps, double *seconds) {
  // Remove spaces and an optional sign first.
  std::string t;
  for (char c : s)
    if (c != ' ' && c != '\t') t += c;
  bool neg = !t.empty() && t[0] == '-';
  if (!t.empty() && (t[0] == '-' || t[0] == '+')) t.erase(0, 1);
  if (t.empty()) return false;

  // Split into digit groups at ":", ";" or ".".
  std::vector<std::string> groups(1);
  for (char c : t) {
    if (c >= '0' && c <= '9') groups.back() += c;
    else if (c == ':' || c == ';' || c == '.') groups.emplace_back();
    else return false;
  }
  int v[4] = {0, 0, 0, 0}; // frames, seconds, minutes, hours

  // Plain digits: pad to eight on the left and read them as HHMMSSFF. Separated groups: the last group is the frames.
  if (groups.size() == 1) {
    std::string d = groups[0];
    if (d.size() > 8) return false;
    d = std::string(8 - d.size(), '0') + d;
    for (int i = 0; i < 4; i++) v[3 - i] = atoi(d.substr((size_t)i * 2, 2).c_str());
  } else {
    if (groups.size() > 4) return false;
    for (size_t i = 0; i < groups.size(); i++) {
      const std::string &g = groups[groups.size() - 1 - i];
      if (g.size() > 3) return false;
      v[i] = g.empty() ? 0 : atoi(g.c_str());
    }
  }

  // Reject seconds or minutes above 59 and frame numbers the frame rate does not have.
  if (v[1] > 59 || v[2] > 59 || v[0] >= (int)std::ceil(fps)) return false;
  double sec = v[3] * 3600.0 + v[2] * 60.0 + v[1] + v[0] / fps;
  *seconds = neg ? -sec : sec;
  return true;
}

} // namespace olaaf
