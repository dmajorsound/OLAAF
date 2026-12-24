// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The system's own dialogs for choosing AAFs or a folder and for saving a text file.

#include "file_dialogs.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../theme.h"

#ifdef _WIN32
#include <shlobj.h>
#include <commdlg.h>
#undef min
#undef max
#endif

namespace olaaf {

// Asks for AAFs, several at once. Both choosers answer GetOpenFileName style: one path, or the folder followed by the
// names, each closed with a zero, and an empty one at the end.
std::vector<std::string> pickAafs(HWND parent, const char *title) {
  std::vector<std::string> parts;
#ifdef _WIN32
  const std::wstring wtitle = olWide(title);
  std::vector<wchar_t> answer(65536, 0);
  OPENFILENAMEW ofn;
  memset(&ofn, 0, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = parent;
  ofn.lpstrFilter = L"AAF files (*.aaf)\0*.aaf\0All files\0*.*\0\0";
  ofn.lpstrFile = answer.data();
  ofn.nMaxFile = (DWORD)answer.size();
  ofn.lpstrTitle = wtitle.c_str();
  ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
  if (!GetOpenFileNameW(&ofn)) return {};
  for (const wchar_t *part = answer.data(); *part; part += wcslen(part) + 1) parts.push_back(olNarrow(part));
#else
  (void)parent;
  char *answer = BrowseForFiles(title, NULL, NULL, true, "AAF files (*.aaf)\0*.aaf\0\0");
  if (!answer) return {};
  for (const char *part = answer; *part; part += strlen(part) + 1) parts.push_back(part);
  free(answer);
#endif
  if (parts.size() < 2) return parts;
  std::vector<std::string> files;
  for (size_t i = 1; i < parts.size(); i++) files.push_back(joinPath(parts[0], parts[i]));
  return files;
}

// Shows the system's folder chooser (SWELL's on macOS and Linux, the shell's on Windows). Returns false on Cancel.
// `start` is where it opens; Windows' chooser ignores it.
bool pickFolder(HWND parent, const char *title, const std::string &start, std::string *out) {
#ifdef _WIN32
  (void)start;
  const std::wstring wtitle = olWide(title);
  BROWSEINFOW bi;
  memset(&bi, 0, sizeof(bi));
  bi.hwndOwner = parent;
  bi.lpszTitle = wtitle.c_str();
  bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
  PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
  if (!pidl) return false;
  wchar_t wpath[MAX_PATH * 4];
  bool ok = SHGetPathFromIDListW(pidl, wpath) != 0;
  CoTaskMemFree(pidl);
  if (!ok) return false;
  *out = olNarrow(wpath);
  return true;
#else
  (void)parent;
  char buf[4096] = {0};
  if (!BrowseForDirectory(title, start.empty() ? NULL : start.c_str(), buf, sizeof(buf)) || !buf[0]) return false;
  *out = buf;
  return true;
#endif
}

// Shows the system's save dialog for a text file, opening in `dir` with `name` filled in. Returns false on Cancel.
bool pickSaveFile(HWND parent, const char *title, const std::string &dir, const std::string &name, std::string *out) {
#ifdef _WIN32
  // The dialog works with wide strings: the title, the start folder and the name go in, the chosen path comes out.
  const std::wstring wtitle = olWide(title), wdir = olWide(dir.c_str()), wname = olWide(name.c_str());
  wchar_t file[MAX_PATH * 4] = L"";
  wcsncpy(file, wname.c_str(), MAX_PATH * 4 - 1);
  OPENFILENAMEW ofn;
  memset(&ofn, 0, sizeof(ofn));
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = parent;
  ofn.lpstrFilter = L"Text files (*.txt)\0*.txt\0\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH * 4;
  ofn.lpstrInitialDir = dir.empty() ? NULL : wdir.c_str();
  ofn.lpstrTitle = wtitle.c_str();
  ofn.lpstrDefExt = L"txt";
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetSaveFileNameW(&ofn)) return false;
  *out = olNarrow(file);
  return true;
#else
  (void)parent;
  char buf[4096] = {0};
  if (!BrowseForSaveFile(title, dir.empty() ? NULL : dir.c_str(), name.c_str(), "Text files (*.txt)\0*.txt\0\0", buf,
                         sizeof(buf)) ||
      !buf[0])
    return false;
  *out = buf;
  if (lower(fileExt(*out)) != "txt") *out += ".txt";
  return true;
#endif
}

} // namespace olaaf
