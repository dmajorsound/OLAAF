// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The clipboard on every system (see clipboard.h).

#include "clipboard.h"

#include <cstring>

#ifdef __APPLE__
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

namespace olaaf {

#ifdef __APPLE__
// Writes a text into a pipe. Returns false when the other end stopped reading.
static bool writeAll(int pipeEnd, const std::string &text) {
  size_t done = 0;
  while (done < text.size()) {
    const ssize_t n = write(pipeEnd, text.data() + done, text.size() - done);
    if (n <= 0) return false;
    done += (size_t)n;
  }
  return true;
}

// Puts the text on macOS's general pasteboard with pbcopy, because SWELL's clipboard did not reach other apps. Returns
// false when that failed.
static bool copyWithPbcopy(const std::string &text) {
  int ends[2];
  if (pipe(ends) != 0) return false;
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, ends[0], 0);
  posix_spawn_file_actions_addclose(&actions, ends[1]);
  const char *tool = "/usr/bin/pbcopy";
  char *argv[] = {(char *)tool, NULL};
  pid_t pid;
  const bool started = posix_spawn(&pid, tool, &actions, NULL, argv, environ) == 0;
  posix_spawn_file_actions_destroy(&actions);
  close(ends[0]);

  const bool written = started && writeAll(ends[1], text);
  close(ends[1]); // the end of the text for pbcopy
  int status;
  if (started) waitpid(pid, &status, 0);
  return written;
}
#endif

void copyTextToClipboard(HWND hwnd, const std::string &text) {
#ifdef __APPLE__
  if (copyWithPbcopy(text)) return;
#endif
  if (!OpenClipboard(hwnd)) return;
  EmptyClipboard();
#ifdef _WIN32
  const std::wstring content = olWide(text);
  const UINT format = CF_UNICODETEXT;
#else
  const std::string &content = text;
  const UINT format = CF_TEXT;
#endif
  const size_t bytes = (content.size() + 1) * sizeof(content[0]); // with the closing zero
  if (HANDLE memory = GlobalAlloc(GMEM_MOVEABLE, (int)bytes)) {
    memcpy(GlobalLock(memory), content.c_str(), bytes);
    GlobalUnlock(memory);
    SetClipboardData(format, memory);
  }
  CloseClipboard();
}

} // namespace olaaf
