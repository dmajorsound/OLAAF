// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Building a popup menu entry by entry, with UTF-8 text on every system.

#include "popup_menu.h"

#include <algorithm>
#include <string>
#include <vector>

#include "../theme.h"

namespace olaaf {

// Adds an entry (UTF-8 text) to the end of a popup menu, grayed out when not enabled.
void menuAdd(HMENU m, int id, const std::string &text, bool enabled) {
  int pos = GetMenuItemCount(m);
#ifdef _WIN32
  int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, NULL, 0);
  std::vector<wchar_t> w((size_t)std::max(1, n));
  MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, w.data(), n);
  InsertMenuW(m, (UINT)pos, MF_BYPOSITION | MF_STRING | (enabled ? 0 : MF_GRAYED), (UINT_PTR)id, w.data());
#else
  InsertMenu(m, pos, MF_BYPOSITION | MF_STRING | (enabled ? 0 : MF_GRAYED), (UINT_PTR)id, text.c_str());
  if (!enabled) EnableMenuItem(m, id, MF_BYCOMMAND | MF_GRAYED);
#endif
}

} // namespace olaaf
