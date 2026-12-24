// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The messages declared in problems.h.

#include "problems.h"

#include "../errorlog.h"
#include "api.h"

namespace olaaf {

const char *const kUnexpected =
    "OLAAF ran into an unexpected problem. The details are in the error log: click \"Error log\" at the top of the "
    "OLAAF window to save it or send it to support.";

// Why (2026-12-14, Bernd's request, PR 2): Bernd asked for a log of app errors, crashes and bugs that can be exported
// and sent to support@dmajorsound.com. A cancel is the user's own choice, not a problem, so it is left out of the log.
void showProblem(const std::string &during, const std::string &message) {
  if (message.empty()) return;
  if (message.rfind("Import cancelled.", 0) != 0) logError(during + ": " + message);
  ShowMessageBox(message.c_str(), "OLAAF", 0);
}

// Why (2026-12-14, Bernd's request, PR 3): after 1.0.4 Bernd asked that the log blink only for serious problems and not
// distract from the work, so these notes are written as minor.
void consoleProblem(const std::string &during, const std::string &message) {
  if (message.empty()) return;
  logError(during + ": " + message, false);
  ShowConsoleMsg(("OLAAF: " + message + "\n").c_str());
}

void unexpectedError(const char *during, const std::string &what) {
  logError(std::string("Unexpected error while ") + during + ": " + what);
  ShowMessageBox(kUnexpected, "OLAAF", 0);
}

} // namespace olaaf
