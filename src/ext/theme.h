// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Colors shared by the dialog and the progress window, taken from the REAPER theme, plus the UTF-8 text helpers every
// window of OLAAF uses to draw and set text.

#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include "../../third_party/reaper-sdk/WDL/swell/swell.h"
#endif
#undef min
#undef max

#include <string>

namespace olaaf {

// Text in OLAAF is UTF-8. Windows needs it as UTF-16 (the plain DrawText / SetWindowText take the ANSI code page and
// turn "–", "·", "▾" into garbage); macOS / Linux (SWELL) take UTF-8 directly.
// Why (2026-11-22, bug, commit 9605c30): drawing UTF-8 with the narrow Windows calls garbled dashes, dots, arrows and
// the minus sign.
#ifdef _WIN32
// Converts UTF-8 to UTF-16 for the Windows API.
inline std::wstring olWide(const char *s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  std::wstring w(n > 0 ? (size_t)n : 1, L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
  if (!w.empty() && w.back() == L'\0') w.pop_back();
  return w;
}

// Converts UTF-16 from the Windows API to UTF-8.
inline std::string olNarrow(const wchar_t *w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
  std::string s(n > 0 ? (size_t)n : 1, '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, NULL, NULL);
  s.pop_back(); // the closing zero
  return s;
}

// Draws UTF-8 text with DrawText's formatting flags.
inline int olDrawText(HDC dc, const char *s, RECT *rc, UINT fmt) {
  std::wstring w = olWide(s);
  return DrawTextW(dc, w.c_str(), (int)w.size(), rc, fmt);
}

// Sets and reads the text of a window or edit field as UTF-8.
inline void olSetText(HWND h, const char *s) { SetWindowTextW(h, olWide(s).c_str()); }
inline std::string olGetText(HWND h) {
  wchar_t buf[1024] = {0};
  GetWindowTextW(h, buf, 1024);
  return olNarrow(buf);
}
#else
// SWELL takes UTF-8 directly: the same helpers are thin wrappers.
inline int olDrawText(HDC dc, const char *s, RECT *rc, UINT fmt) { return DrawText(dc, s, -1, rc, fmt); }
inline void olSetText(HWND h, const char *s) { SetWindowText(h, s); }
inline std::string olGetText(HWND h) {
  char buf[4096] = {0};
  GetWindowText(h, buf, sizeof(buf));
  return buf;
}
#endif

// The colors every OLAAF window draws with: window face, lane panel, lines, soft fills, track headers, muted text,
// text, the selection blue in three strengths, red, green, scrollbar thumb, empty check boxes and switched-off
// elements.
struct Theme {
  COLORREF face, panel, line, soft, track, mute, ink, blue, blueSoft, blueLine, red, green, thumb, empty, off;
};

// The colors follow REAPER's current theme: get(key) returns REAPER's color for a theme key (GetThemeColor) or -1.
// Missing keys fall back to REAPER 7's default theme.
void setThemeFromReaper(int (*get)(const char *key));

// Sets the look chosen in the footer: 0 System (REAPER's theme colors), 1 Dark, 2 Light.
void setThemeMode(int mode);

// Returns the look chosen in the footer.
int themeMode();

// For tests: false = a light theme, true = REAPER 7's default theme.
void setDarkTheme(bool dark);

// True when the background is dark (text and tints follow it).
bool darkTheme();

// Returns the current colors (REAPER 7's default theme until one is set).
const Theme &theme();

} // namespace olaaf
