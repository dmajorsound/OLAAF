// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The system calls declared in system_open.h: ShellExecute on Windows, "open" on macOS and "xdg-open" on Linux.

#include "system_open.h"

#ifdef _WIN32
#include "../core/wide.h"

#include <shellapi.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <thread>
#include <vector>
extern char **environ;
#endif

namespace olaaf {

#ifdef _WIN32

void openWithSystem(const std::string &target) {
  ShellExecuteW(NULL, L"open", olWide(target).c_str(), NULL, NULL, SW_SHOWNORMAL);
}

void revealInFileBrowser(const std::string &path) {
  if (path.empty()) return;
  std::string argument = "/select,\"";
  for (char c : path) argument += c == '/' ? '\\' : c; // Explorer only knows backslashes
  argument += "\"";
  ShellExecuteW(NULL, L"open", L"explorer.exe", olWide(argument).c_str(), NULL, SW_SHOWNORMAL);
}

#else

// Starts the system's opener with the arguments. A thread waits for its end, so no finished process is left behind.
static void startOpener(std::vector<std::string> arguments) {
#ifdef __APPLE__
  arguments.insert(arguments.begin(), "/usr/bin/open");
#else
  arguments.insert(arguments.begin(), "xdg-open");
#endif
  std::vector<char *> argv;
  for (std::string &argument : arguments) argv.push_back(&argument[0]);
  argv.push_back(nullptr);

  pid_t pid;
  if (posix_spawnp(&pid, argv[0], NULL, NULL, argv.data(), environ) != 0) return;
  std::thread([pid]() {
    int status;
    waitpid(pid, &status, 0);
  }).detach();
}

void openWithSystem(const std::string &target) { startOpener({target}); }

void revealInFileBrowser(const std::string &path) {
  if (path.empty()) return;
#ifdef __APPLE__
  startOpener({"-R", path});
#else
  const size_t slash = path.find_last_of('/');
  startOpener({slash == std::string::npos ? std::string() : path.substr(0, slash)});
#endif
}

#endif

} // namespace olaaf
