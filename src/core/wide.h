// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Text for the Windows API. OLAAF keeps every text and path as UTF-8; Windows needs them as UTF-16. Elsewhere this
// file is empty.

#pragma once

#ifdef _WIN32
#include <windows.h>

#include <string>

namespace olaaf {

// Converts UTF-8 to UTF-16.
inline std::wstring olWide(const std::string &text) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, NULL, 0);
  if (n <= 1) return std::wstring();
  std::wstring wide((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wide[0], n);
  wide.pop_back(); // the closing zero
  return wide;
}

// Converts UTF-16 to UTF-8.
inline std::string olNarrow(const wchar_t *wide) {
  const int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
  if (n <= 1) return std::string();
  std::string text((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide, -1, &text[0], n, NULL, NULL);
  text.pop_back(); // the closing zero
  return text;
}

} // namespace olaaf
#endif
