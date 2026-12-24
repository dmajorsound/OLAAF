// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The imports declared in import_action.h.

#include "import_action.h"

#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../errorlog.h"
#include "../window/file_dialogs.h"
#include "aaf_set.h"
#include "api.h"
#include "host.h"
#include "import_summary.h"
#include "insert_tracks.h"
#include "problems.h"
#include "settings.h"

namespace olaaf {

// The import into the open project. The window does not block REAPER (the edit cursor can be moved, the project
// scrolled), so everything the import needs lives here until the window is closed.
struct PendingImport {
  explicit PendingImport(const std::string &destDir) : aafs(destDir), host(makeHost()) { aafs.attachTo(host); }

  AafSet aafs;
  DialogHost host;
};

// Writes the media, builds the session in the open project, writes the report and shows the summary.
static void buildSession(AafSet &aafs) {
  BusyGuard busy("building the session in REAPER");
  ImportResult result;
  std::string error;
  if (!aafs.finish(&result, &error)) {
    showProblem("Building the session", error.empty() ? kUnexpected : error);
    return;
  }
  insertIntoProject(aafs.importer(), aafs.options());
  const std::string report = writeReport(aafs, result);
  if (!report.empty()) result.media.logPath = report; // the summary points to the report
  ShowMessageBox(importSummary(aafs.importer().session(), result).c_str(), "OLAAF", 0);
}

// Reads the chosen AAFs, the first one and then its reels. Returns false when the first one cannot be read; the reason
// has been shown then.
static bool readAafs(AafSet &aafs, const std::vector<std::string> &files) {
  std::string message;
  bool read;
  {
    BusyGuard busy("reading an AAF");
    read = aafs.readFirst(files[0], &message);
  }
  if (!read) {
    showProblem("Opening " + baseName(files[0]), message);
    return false;
  }
  addRecent(files[0]);
  if (files.size() < 2) return true;

  {
    BusyGuard busy("reading more AAFs");
    aafs.readMore(GetMainHwnd(), std::vector<std::string>(files.begin() + 1, files.end()), &message);
  }
  if (!message.empty()) ShowConsoleMsg(("OLAAF: " + message + "\n").c_str()); // failures are in the error log already
  return true;
}

void importIntoProject() {
  if (HWND open = openDialogHwnd()) { // one at a time: the open one comes to the front
    ShowWindow(open, SW_SHOW);
    SetForegroundWindow(open);
    return;
  }

  // The start window first: what OLAAF does, the AAFs opened before and the button to choose one.
  applyLook();
  const std::vector<std::string> files = showStartWindow(
      GetMainHwnd(), loadRecent(),
      [](HWND parent) { return pickAafs(parent, "OLAAF: choose the AAF (several reels: choose them all)"); },
      [](const char *key) { writeSetting("theme", key); });
  if (files.empty()) return;

  char project[4096] = "";
  GetProjectPath(project, sizeof(project));
  auto import = std::make_shared<PendingImport>(project[0] ? project : dirName(files[0]));
  if (!readAafs(import->aafs, files)) return;

  // The window keeps the import alive until it is closed.
  errorLogBusy("in the import window");
  const HWND window = openImportDialog(
      GetMainHwnd(), import->aafs.importer(), import->aafs.options(), import->host, [import](bool ok) mutable {
        guarded("building the session", [&]() {
          import->aafs.remember();
          if (ok) buildSession(import->aafs);
        });
        errorLogBusy("");
        import.reset();
        removeTree(sessionTempFolder()); // the import has copied what it needs into the project
      });
  if (!window) errorLogBusy(""); // one is open already (brought to the front)
}

int openAafAsProject(const char *aaf, ProjectStateContext *project) {
  BusyGuard busy("opening an AAF as a project");
  AafSet aafs(dirName(aaf));
  std::string error;
  if (!aafs.readFirst(aaf, &error)) {
    showProblem("Opening " + baseName(aaf), error);
    return -1;
  }
  DialogHost host = makeHost();
  host.projectTracks = nullptr; // a new project: no existing tracks to put the AAF on
  aafs.attachTo(host);
  const bool accepted = showImportDialog(GetMainHwnd(), aafs.importer(), aafs.options(), host);
  aafs.remember();
  if (!accepted) return -1; // closed without importing

  ImportResult result;
  if (!aafs.finish(&result, &error)) {
    showProblem("Opening " + baseName(aaf), error);
    return -1;
  }
  std::istringstream text(aafs.importer().projectRpp(aafs.options()));
  for (std::string line; std::getline(text, line);) project->AddLine("%s", line.c_str());
  ShowMessageBox(importSummary(aafs.importer().session(), result).c_str(), "OLAAF", 0);
  return 0;
}

} // namespace olaaf
