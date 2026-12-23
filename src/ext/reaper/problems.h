// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Telling the user about problems: a message box or a line in REAPER's console, and an entry in the error log.

#pragma once
#include <exception>
#include <string>
#include <utility>

namespace olaaf {

// What the user reads when something failed that OLAAF did not expect: the details are in the error log, which the
// OLAAF windows show on top.
extern const char *const kUnexpected;

// Shows a problem in a message box and writes it to the error log, with what OLAAF was doing (`during`), so it can be
// sent to support later. A cancelled import is the user's own choice: it is shown, but not logged. An empty message
// shows nothing.
void showProblem(const std::string &during, const std::string &message);

// Shows a note in REAPER's console and writes it to the error log, for problems that do not stop the import. They
// are minor: the note on top counts them, but does not blink.
void consoleProblem(const std::string &during, const std::string &message);

// Logs an exception that reached one of the entry points and shows kUnexpected.
void unexpectedError(const char *during, const std::string &what);

// Runs one of OLAAF's entry points and catches any exception, which would otherwise take REAPER down. The exception
// goes to the error log with what OLAAF was doing, and the user gets a short message. Returns false when one was
// caught.
// Why (2026-12-14, PR 2): an exception that leaves an entry point would take REAPER down; catching it here turns it
// into a log entry and a short message instead.
template <class F> bool guarded(const char *during, F &&work) {
  try {
    std::forward<F>(work)();
    return true;
  } catch (const std::exception &e) { unexpectedError(during, e.what()); } catch (...) {
    unexpectedError(during, "an error of an unknown kind");
  }
  return false;
}

} // namespace olaaf
