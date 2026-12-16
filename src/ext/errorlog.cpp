// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The error log declared in errorlog.h. Three small files in the system's temp folder hold it:
//   * OLAAF-error-log.txt: one entry per line, "time<TAB>message", the newest last (at most kMaxEntries). A message
//     of an entry that is not serious starts with "(minor) "; lines from 1.0.4 have no mark and count as serious.
//   * OLAAF-error-log-seen.txt: how many of the entries have been looked at, so the note on top knows when to blink.
//   * OLAAF-busy-<process id>.txt: exists while this REAPER session is busy with a task (reading, importing). If it
//     is still there at the next start and its REAPER is gone, that session ended in the middle of the task.
// They are plain files next to the OLAAF-<process id> temp folders; the cleanup of old temp folders (util.cpp) only
// removes folders, so the log stays until the system clears its temp folder.

#include "errorlog.h"
#include "update.h"
#include "../core/audiofile.h"
#include "../core/util.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <process.h>
#else
#include <cerrno>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

namespace olaaf {

namespace fs = std::filesystem;

// ---------------------------------------------------------------- State and files

// The log keeps this many entries; older ones drop off, so the file stays small.
static const size_t kMaxEntries = 200;

// The mark in front of the message of an entry that is not serious, in the log file.
// Why (2026-12-14, PR 3): a mark in front of the message keeps the file format of 1.0.4, so older logs still load;
// their lines have no mark and count as serious.
static const char *const kMinorMark = "(minor) ";

// The entries and the seen count in memory, guarded by one mutex because entries can come from worker threads.
static std::mutex g_mu;
static std::vector<LogEntry> g_entries;
static int g_seen = 0;
static bool g_loaded = false;

// Returns the system's temp folder as UTF-8, or "" when there is none.
static std::string tempFolder() {
  std::error_code ec;
  fs::path t = fs::temp_directory_path(ec);
  if (ec || t.empty()) return "";
  return t.u8string();
}

// Returns the paths of the log file, the seen-count file and this session's busy marker.
static std::string logPath() { return joinPath(tempFolder(), "OLAAF-error-log.txt"); }
static std::string seenPath() { return joinPath(tempFolder(), "OLAAF-error-log-seen.txt"); }

// Returns this process's id, which tells two running REAPERs apart.
static unsigned long processId() {
#ifdef _WIN32
  return (unsigned long)_getpid();
#else
  return (unsigned long)getpid();
#endif
}

// Returns the busy marker's path for a process id.
static std::string busyPath(unsigned long pid) {
  return joinPath(tempFolder(), "OLAAF-busy-" + std::to_string(pid) + ".txt");
}

// Returns the current local time as "2026-12-14 08:12:03" (or with another strftime format).
static std::string nowText(const char *format = "%Y-%m-%d %H:%M:%S") {
  std::time_t t = std::time(nullptr);
  std::tm tmv{};
#ifdef _WIN32
  localtime_s(&tmv, &t);
#else
  localtime_r(&t, &tmv);
#endif
  char buf[64] = "";
  std::strftime(buf, sizeof(buf), format, &tmv);
  return buf;
}

// Reads a whole file into a string; "" when it cannot be read.
static std::string readAll(const std::string &path) {
  std::string out;
  FILE *f = openUtf8(path, "rb");
  if (!f) return out;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
  fclose(f);
  return out;
}

// Writes a string to a file, replacing it. Returns false when the file cannot be written.
static bool writeAll(const std::string &path, const std::string &text) {
  FILE *f = openUtf8(path, "wb");
  if (!f) return false;
  bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
  ok = fclose(f) == 0 && ok;
  return ok;
}

// Writes the entries and the seen count to their files. The caller holds g_mu. Writing at once keeps the log on disk
// even when REAPER goes down right after.
static void saveLocked() {
  std::string text;
  for (auto &e : g_entries) text += e.when + "\t" + (e.serious ? "" : kMinorMark) + e.what + "\n";
  writeAll(logPath(), text);
  writeAll(seenPath(), std::to_string(g_seen) + "\n");
}

// Reads the entries and the seen count from their files, once. The caller holds g_mu.
static void loadLocked() {
  if (g_loaded) return;
  g_loaded = true;
  g_entries.clear();
  std::string text = readAll(logPath());
  size_t p = 0;
  while (p < text.size()) {
    size_t e = text.find('\n', p);
    if (e == std::string::npos) e = text.size();
    std::string line = text.substr(p, e - p);
    p = e + 1;
    size_t tab = line.find('\t');
    if (tab == std::string::npos || line.empty()) continue;
    LogEntry entry{line.substr(0, tab), line.substr(tab + 1), true};
    if (entry.what.rfind(kMinorMark, 0) == 0) {
      entry.what = entry.what.substr(strlen(kMinorMark));
      entry.serious = false;
    }
    g_entries.push_back(entry);
  }
  g_seen = std::max(0, std::min((int)g_entries.size(), atoi(readAll(seenPath()).c_str())));
}

// Adds an entry and drops the oldest ones past kMaxEntries. The caller holds g_mu.
static void addLocked(const std::string &when, const std::string &what, bool serious) {
  // One line per entry: line breaks and tabs in a message become " / " and a space.
  std::string one;
  for (size_t i = 0; i < what.size(); i++) {
    char c = what[i];
    if (c == '\r') continue;
    if (c == '\n') {
      while (!one.empty() && one.back() == ' ') one.pop_back();
      if (!one.empty() && i + 1 < what.size()) one += " / ";
    } else one += c == '\t' ? ' ' : c;
  }
  while (!one.empty() && (one.back() == ' ' || one.back() == '/')) one.pop_back();
  g_entries.push_back({when, anonymizeText(one), serious});
  if (g_entries.size() > kMaxEntries) {
    size_t drop = g_entries.size() - kMaxEntries;
    g_entries.erase(g_entries.begin(), g_entries.begin() + (long)drop);
    g_seen = std::max(0, g_seen - (int)drop);
  }
}

// ---------------------------------------------------------------- Sessions that ended while busy

// Returns true when a process with this id is still running.
static bool processAlive(unsigned long pid) {
#ifdef _WIN32
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
  if (!h) return false;
  DWORD code = 0;
  bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
  CloseHandle(h);
  return alive;
#else
  return kill((pid_t)pid, 0) == 0 || errno == EPERM;
#endif
}

// Turns the busy markers of REAPER sessions that are gone into log entries, and deletes those markers. A marker of a
// REAPER that is still running (a second instance) stays.
// Why (2026-12-14, Bernd's request, PR 2): Bernd asked that crashes show up in the log too. A crash cannot write its
// own entry, so a marker file that outlives the crash is read at the next start instead.
static void collectEndedSessionsLocked() {
  std::string dir = tempFolder();
  if (dir.empty()) return;
  for (const std::string &name : listFiles(dir)) {
    if (name.rfind("OLAAF-busy-", 0) != 0) continue;
    unsigned long pid = strtoul(name.c_str() + 11, nullptr, 10);
    if (pid == processId() || (pid && processAlive(pid))) continue;
    std::string path = joinPath(dir, name);

    // The marker holds when the task started and what it was: "2026-12-14 08:12:03<TAB>reading an AAF".
    std::string text = readAll(path);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    size_t tab = text.find('\t');
    std::string when = tab == std::string::npos ? nowText() : text.substr(0, tab);
    std::string task = tab == std::string::npos ? text : text.substr(tab + 1);
    addLocked(when,
              "REAPER closed unexpectedly while OLAAF was " + (task.empty() ? "busy" : task) + ". It may have crashed.",
              true);
    removePath(path);
  }
}

// ---------------------------------------------------------------- Public functions

// Reads the log and records sessions that ended while busy (see errorlog.h).
void errorLogInit() {
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  size_t before = g_entries.size();
  collectEndedSessionsLocked();
  if (g_entries.size() != before) saveLocked();
}

// Removes this session's busy marker (see errorlog.h).
void errorLogShutdown() { removePath(busyPath(processId())); }

// Adds a stamped entry and writes the log at once (see errorlog.h).
void logError(const std::string &message, bool serious) {
  if (message.empty()) return;
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  addLocked(nowText(), message, serious);
  saveLocked();
}

// Writes or removes this session's busy marker (see errorlog.h).
void errorLogBusy(const std::string &task) {
  if (task.empty()) removePath(busyPath(processId()));
  else writeAll(busyPath(processId()), nowText() + "\t" + task + "\n");
}

// Returns a copy of the entries (see errorlog.h).
std::vector<LogEntry> errorLogEntries() {
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  return g_entries;
}

// Returns the number of entries (see errorlog.h).
int errorLogCount() {
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  return (int)g_entries.size();
}

// Returns the number of entries nobody has looked at yet (see errorlog.h).
int errorLogUnseen() {
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  return (int)g_entries.size() - g_seen;
}

// Returns the number of serious entries nobody has looked at yet (see errorlog.h). The unseen entries are the newest
// ones, after the first g_seen.
int errorLogUnseenSerious() {
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  int n = 0;
  for (size_t i = (size_t)g_seen; i < g_entries.size(); i++) n += g_entries[i].serious;
  return n;
}

// Marks all entries as looked at (see errorlog.h).
void errorLogMarkSeen() {
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  if (g_seen == (int)g_entries.size()) return;
  g_seen = (int)g_entries.size();
  saveLocked();
}

// Empties the log (see errorlog.h).
void errorLogClear() {
  std::lock_guard<std::mutex> l(g_mu);
  loadLocked();
  g_entries.clear();
  g_seen = 0;
  saveLocked();
}

// Returns the name of the system OLAAF was built for, for the log's header and the email.
static const char *systemName() {
#ifdef _WIN32
  return "Windows";
#elif defined(__APPLE__)
  return "macOS";
#else
  return "Linux";
#endif
}

// Returns the log as text, with a header (see errorlog.h).
std::string errorLogText() {
  std::vector<LogEntry> entries = errorLogEntries();
  std::string text =
      "OLAAF " OLAAF_VERSION_STRING " on " + std::string(systemName()) + " - error log, saved " + nowText() + "\n";
  text += "Personal paths are replaced: ~ is the home folder.\n\n";
  if (entries.empty()) text += "No entries.\n";
  for (auto &e : entries) text += e.when + "  " + (e.serious ? "" : kMinorMark) + e.what + "\n";
  return text;
}

// Returns a file name with today's date and time (see errorlog.h).
std::string errorLogFileName() { return "OLAAF error log " + nowText("%Y-%m-%d %H%M") + ".txt"; }

// Writes the log to a file (see errorlog.h).
bool errorLogSave(const std::string &path, std::string *error) {
  std::string text = errorLogText();
#ifdef _WIN32
  // Notepad and other Windows editors expect line breaks as CR LF.
  std::string crlf;
  for (char c : text) {
    if (c == '\n') crlf += '\r';
    crlf += c;
  }
  text = crlf;
#endif
  if (writeAll(path, text)) return true;
  if (error) *error = "The file could not be written: " + anonymizeText(path);
  return false;
}

// Encodes text for a mailto: address (RFC 6068): everything but letters, digits and -._~ becomes %XX.
static std::string mailEncode(const std::string &s) {
  static const char *hexd = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
        c == '_' || c == '~')
      out += (char)c;
    else {
      out += '%';
      out += hexd[c >> 4];
      out += hexd[c & 15];
    }
  }
  return out;
}

// Opens a mailto: address with the system's email program. Only addresses to OLAAF_SUPPORT_MAIL are opened, and no
// shell is involved, so nothing else can be started from here.
static void openMail(const std::string &url) {
  if (url.rfind("mailto:" OLAAF_SUPPORT_MAIL "?", 0) != 0) return;
#ifdef _WIN32
  int n = MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, NULL, 0);
  std::vector<wchar_t> w((size_t)n);
  MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, w.data(), n);
  ShellExecuteW(NULL, L"open", w.data(), NULL, NULL, SW_SHOWNORMAL);
#else
#ifdef __APPLE__
  const char *tool = "/usr/bin/open";
#else
  const char *tool = "xdg-open";
#endif
  pid_t pid;
  char *argv[] = {(char *)tool, (char *)url.c_str(), NULL};
  if (posix_spawnp(&pid, tool, NULL, NULL, argv, environ) == 0) {
    std::thread([pid]() {
      int st;
      waitpid(pid, &st, 0);
    }).detach();
  }
#endif
}

// Saves the log, shows the file and opens an email to support (see errorlog.h).
bool errorLogSendToSupport(const std::string &folder, std::string *savedPath, std::string *error) {
  std::string name = errorLogFileName();
  std::string path = uniquePath(joinPath(folder, name));
  if (!errorLogSave(path, error)) return false;
  if (savedPath) *savedPath = path;
  revealInFileBrowser(path);

  // The email's text: who sends what, then the newest entries, so support sees the problem even when the file is not
  // attached. Windows passes mailto: addresses through a command line of limited length, so the text stays shorter
  // there.
  // Why (2026-12-14, PR 2): a mailto: link cannot attach a file. So the file is saved and shown in the Finder or
  // Explorer, ready to be attached by hand, and the newest entries go into the email's text as well.
#ifdef _WIN32
  const size_t maxLatest = 700;
#else
  const size_t maxLatest = 3000;
#endif
  std::vector<LogEntry> entries = errorLogEntries();
  std::string latest;
  for (size_t i = entries.size(); i-- > 0;) {
    std::string line = entries[i].when + "  " + entries[i].what + "\n";
    if (latest.size() + line.size() > maxLatest) break;
    latest = line + latest;
  }
  std::string body = "Hello dmajorsound support,\n\n"
                     "OLAAF " OLAAF_VERSION_STRING " on " +
                     std::string(systemName()) +
                     " ran into a problem. The full error log is attached: " + baseName(path) +
                     "\n\nWhat I was doing:\n\n\nLatest entries:\n" + latest;
  std::string subject = "OLAAF " OLAAF_VERSION_STRING " error log";
  openMail("mailto:" OLAAF_SUPPORT_MAIL "?subject=" + mailEncode(subject) + "&body=" + mailEncode(body));
  return true;
}

// Replaces `from` with `to` everywhere in `s`.
static void replaceAll(std::string &s, const std::string &from, const std::string &to) {
  if (from.empty()) return;
  for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size())) s.replace(p, from.size(), to);
}

// Returns true for characters that can be part of a path's folder or file name.
static bool pathChar(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
         c == '-' || c == '/' || c == '\\' || (unsigned char)c >= 0x80;
}

// Replaces `from` with `to` where it is a whole path on its own or the start of one: not inside a longer path such as
// "/mnt/share/root/...", and followed by a slash or the end of the path.
static void replacePathStart(std::string &s, const std::string &from, const std::string &to) {
  if (from.empty()) return;
  for (size_t p = s.find(from); p != std::string::npos;) {
    size_t e = p + from.size();
    bool startOk = p == 0 || !pathChar(s[p - 1]);
    bool endOk = e >= s.size() || s[e] == '/' || s[e] == '\\' || !pathChar(s[e]);
    if (startOk && endOk) {
      s.replace(p, from.size(), to);
      p = s.find(from, p + to.size());
    } else p = s.find(from, p + 1);
  }
}

// Replaces personal details in paths (see errorlog.h).
// Why (2026-12-14, PR 2): the log is meant to be sent to support, so it must not carry the user's home folder or login
// name.
std::string anonymizeText(const std::string &text) {
  std::string s = text;

  // The home folder becomes "~", written with either kind of slash (Windows paths can hold both).
#ifdef _WIN32
  const char *home = getenv("USERPROFILE");
  const char *user = getenv("USERNAME");
#else
  const char *home = getenv("HOME");
  const char *user = getenv("USER");
#endif
  if (home && strlen(home) > 3) {
    std::string h = home;
    while (h.size() > 1 && (h.back() == '/' || h.back() == '\\')) h.pop_back();
    std::string fwd = h, back = h;
    std::replace(fwd.begin(), fwd.end(), '\\', '/');
    std::replace(back.begin(), back.end(), '/', '\\');
    replacePathStart(s, back, "~");
    replacePathStart(s, fwd, "~");
  }

  // The login name as a folder name anywhere else (another drive, a network share) becomes "user". Only whole folder
  // names are replaced, so a word in a message that happens to match stays.
  if (user && strlen(user) >= 2) {
    std::string u = user;
    for (const char *sep : {"/", "\\"}) {
      for (const char *end : {"/", "\\"}) replaceAll(s, sep + u + end, std::string(sep) + "user" + end);
    }
  }
  return s;
}

} // namespace olaaf
