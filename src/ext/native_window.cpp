// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// Opening, scaling and painting windows on Windows and SWELL (see native_window.h).

#include "native_window.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace olaaf {

// The extension's module handle (see setModuleInstance).
static void *g_instance = nullptr;
void setModuleInstance(void *instance) { g_instance = instance; }

#ifdef _WIN32
// Windows: an empty dialog template in memory, so no resource file is needed.
struct DialogTemplate {
  DLGTEMPLATE t;
  WORD menu, cls;
  WCHAR title[8];
};

// Fills the template for one window: its frame and its first size.
static DialogTemplate dialogTemplate(const WindowSpec &spec) {
  DialogTemplate dt;
  memset(&dt, 0, sizeof(dt));
  dt.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  switch (spec.frame) {
  case WindowFrame::Fixed: dt.t.style |= DS_MODALFRAME; break;
  case WindowFrame::Resizable: dt.t.style |= WS_THICKFRAME; break;
  case WindowFrame::Maximizable: dt.t.style |= WS_THICKFRAME | WS_MAXIMIZEBOX; break;
  case WindowFrame::MaximizableAndMinimizable: dt.t.style |= WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX; break;
  }
  dt.t.cx = (short)spec.cx;
  dt.t.cy = (short)spec.cy;
  wcscpy(dt.title, L"OLAAF");
  return dt;
}
#endif

// Opens a window and waits until it is closed (see native_window.h).
void runWindow(HWND parent, const WindowSpec &spec, DLGPROC proc, void *data) {
#ifdef _WIN32
  DialogTemplate dt = dialogTemplate(spec);
  DialogBoxIndirectParam((HINSTANCE)g_instance, &dt.t, parent, proc, (LPARAM)data);
#else
  DialogBoxParam(g_instance, MAKEINTRESOURCE(spec.resource), parent, proc, (LPARAM)data);
#endif
}

// Opens a window without waiting (see native_window.h).
HWND createWindow(HWND parent, const WindowSpec &spec, DLGPROC proc, void *data) {
#ifdef _WIN32
  DialogTemplate dt = dialogTemplate(spec);
  return CreateDialogIndirectParam((HINSTANCE)g_instance, &dt.t, parent, proc, (LPARAM)data);
#else
  return CreateDialogParam(g_instance, MAKEINTRESOURCE(spec.resource), parent, proc, (LPARAM)data);
#endif
}

// The window's user data holds the pointer: a LONG_PTR on Windows, the same through GetWindowLong in SWELL.
void setWindowData(HWND hwnd, void *data) {
#ifdef _WIN32
  SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)data);
#else
  SetWindowLong(hwnd, GWL_USERDATA, (LONG_PTR)data);
#endif
}
void *windowData(HWND hwnd) {
#ifdef _WIN32
  return (void *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
#else
  return (void *)GetWindowLong(hwnd, GWL_USERDATA);
#endif
}

// Returns the monitor's scale: its DPI (Windows 10 1607 and later), else the system's DPI, over 96.
double monitorScale(HWND hwnd) {
#ifdef _WIN32
  typedef UINT(WINAPI * GetDpiForWindowFn)(HWND);
  static GetDpiForWindowFn fn = (GetDpiForWindowFn)GetProcAddress(GetModuleHandleA("user32.dll"), "GetDpiForWindow");
  UINT dpi = fn ? fn(hwnd) : 0;
  if (!dpi) {
    HDC dc = GetDC(hwnd);
    dpi = (UINT)GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(hwnd, dc);
  }
  return (dpi ? dpi : 96) / 96.0;
#else
  (void)hwnd;
  return 1.0;
#endif
}

// Sizes and centers a window on Windows (see native_window.h). Its title bar stays on the parent's monitor when the
// parent is smaller than the window.
void fitWindow(HWND hwnd, double w, double h, double scale) {
#ifdef _WIN32
  RECT want = {0, 0, (LONG)std::lround(w * scale), (LONG)std::lround(h * scale)};
  AdjustWindowRectEx(&want, (DWORD)GetWindowLongPtr(hwnd, GWL_STYLE), FALSE,
                     (DWORD)GetWindowLongPtr(hwnd, GWL_EXSTYLE));
  int pw = want.right - want.left, ph = want.bottom - want.top;
  RECT pr;
  HWND parent = GetParent(hwnd);
  if (parent && GetWindowRect(parent, &pr))
    SetWindowPos(hwnd, NULL, std::max((int)pr.left, (int)(pr.left + pr.right - pw) / 2),
                 std::max((int)pr.top, (int)(pr.top + pr.bottom - ph) / 2), pw, ph, SWP_NOZORDER);
  else SetWindowPos(hwnd, NULL, 0, 0, pw, ph, SWP_NOZORDER | SWP_NOMOVE);
#else
  (void)hwnd, (void)w, (void)h, (void)scale;
#endif
}

// Paints between BeginPaint and EndPaint, off-screen first on Windows (see native_window.h).
void paintWindow(HWND hwnd, const std::function<void(HDC dc)> &paint) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(hwnd, &ps);
#ifdef _WIN32
  RECT cr;
  GetClientRect(hwnd, &cr);
  HDC mem = CreateCompatibleDC(dc);
  HBITMAP bmp = CreateCompatibleBitmap(dc, cr.right, cr.bottom);
  HGDIOBJ old = SelectObject(mem, bmp);
  paint(mem);
  BitBlt(dc, 0, 0, cr.right, cr.bottom, mem, 0, 0, SRCCOPY);
  SelectObject(mem, old);
  DeleteObject(bmp);
  DeleteDC(mem);
#else
  paint(dc);
#endif
  EndPaint(hwnd, &ps);
}

} // namespace olaaf
