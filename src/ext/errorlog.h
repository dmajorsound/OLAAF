// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The error log: problems OLAAF ran into (a file it could not read, an unexpected error, a REAPER session that ended
// while OLAAF was busy), kept in one small text file in the system's temp folder so they survive a crash. The windows
// show an "Error log" note on top while it has entries. The note blinks only for serious problems nobody has looked at
// yet (a crash, an unexpected error, an AAF that cannot be opened); smaller ones only show in its count, so they do
// not distract from the work. From there the log can be
// saved as a file or sent to dmajorsound support by email. Before the text leaves this file, the home folder and the
// login name are replaced, so the log carries no personal paths.

#pragma once
#include <string>
#include <vector>

namespace olaaf {

// One line of the log: when it happened ("2026-12-14 08:12:03", local time), what happened, and whether it was a
// serious problem (the note on top blinks for these).
// Why (2026-12-14, Bernd's request, PR 3): 1.0.4 blinked for every entry; Bernd asked that only strong problems make it
// blink so the log does not distract from the work. Hence the serious flag.
struct LogEntry {
  std::string when;
  std::string what;
  bool serious = true;
};

// The address the "Send to support" email goes to.
#define OLAAF_SUPPORT_MAIL "support@dmajorsound.com"

// Reads the log from the temp folder and looks for sessions that ended while OLAAF was busy (REAPER crashed or was
// killed): each one becomes an entry. Called once when the extension loads.
void errorLogInit();

// Marks this REAPER session as no longer busy. Called when the extension unloads.
void errorLogShutdown();

// Adds an entry, stamped with the current time. `serious` marks a problem that should catch the eye (a crash, an
// unexpected error, an AAF that cannot be opened); other entries are only counted. Safe to call from any thread.
void logError(const std::string &message, bool serious = true);

// Notes what OLAAF is doing right now, such as "reading an AAF"; an empty task means it is idle again. While a task is
// set, a small marker file exists, so a crash during the task shows up in the log at the next start.
void errorLogBusy(const std::string &task);

// Keeps OLAAF marked as busy with a task for as long as the guard lives, and marks it idle again afterwards.
struct BusyGuard {
  explicit BusyGuard(const std::string &task) { errorLogBusy(task); }
  ~BusyGuard() { errorLogBusy(""); }
  BusyGuard(const BusyGuard &) = delete;
  BusyGuard &operator=(const BusyGuard &) = delete;
};

// Returns all entries, oldest first.
std::vector<LogEntry> errorLogEntries();

// Returns how many entries are in the log, how many of them nobody has looked at yet, and how many of those unseen
// ones are serious (only these make the note blink).
int errorLogCount();
int errorLogUnseen();
int errorLogUnseenSerious();

// Marks every entry as looked at, so the note on top stops blinking.
void errorLogMarkSeen();

// Removes all entries.
void errorLogClear();

// Returns the whole log as a file would hold it: a header with OLAAF's version and the system, then one entry per
// line. Personal paths are already replaced (see anonymizeText).
std::string errorLogText();

// Returns a file name for a saved log, such as "OLAAF error log 2026-12-14 0812.txt".
std::string errorLogFileName();

// Writes the log to a file. Returns false with a reason when the file cannot be written.
bool errorLogSave(const std::string &path, std::string *error);

// Saves the log into `folder` under errorLogFileName(), shows it in the Finder or Explorer and opens a new email to
// support with the latest entries in its text, ready for the file to be attached. Returns false with a reason when
// the file cannot be written; savedPath gets the file's path.
bool errorLogSendToSupport(const std::string &folder, std::string *savedPath, std::string *error);

// Replaces the home folder with "~" and the login name inside paths with "user", so a log can be shared without
// personal details.
std::string anonymizeText(const std::string &text);

} // namespace olaaf
