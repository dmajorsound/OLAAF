// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What every OLAAF window needs from the system and what differs between Windows and SWELL (macOS and Linux): opening
// an empty window that is drawn by hand, keeping a pointer to its state, its scale and size on the screen, and painting
// without flicker. The window procedures themselves stay free of platform code.

#pragma once
#include "theme.h"

#include <functional>

namespace olaaf {

// Stores the extension's module handle, needed to create windows; called once when the extension loads.
void setModuleInstance(void *instance);

// How the user can change a window's size.
enum class WindowFrame { Fixed, Resizable, Maximizable, MaximizableAndMinimizable };

// An empty window to open. On macOS and Linux it comes from SWELL's dialog resource `resource`, on Windows from a
// template built in memory with a first size of `cx` x `cy` dialog units.
struct WindowSpec {
  int resource;
  WindowFrame frame;
  int cx, cy;
};

// Opens a window and waits until EndDialog closes it. `data` arrives as the LPARAM of WM_INITDIALOG.
void runWindow(HWND parent, const WindowSpec &spec, DLGPROC proc, void *data);

// Opens a window without waiting and returns it, or nullptr when that failed. `data` as for runWindow.
HWND createWindow(HWND parent, const WindowSpec &spec, DLGPROC proc, void *data);

// Keeps a pointer to a window's own state with the window, and returns it (nullptr until it is set).
void setWindowData(HWND hwnd, void *data);
void *windowData(HWND hwnd);

// Returns the scale of the monitor the window is on: 1 at 96 DPI. macOS scales by itself, so it is always 1 there.
double monitorScale(HWND hwnd);

// Windows: gives the window's inside `w` x `h` layout pixels at `scale` and centers it on its parent. On macOS and
// Linux the dialog resource already has the right size, so nothing happens.
void fitWindow(HWND hwnd, double w, double h, double scale);

// Answers WM_PAINT with `paint`. On Windows it draws off-screen first, so nothing flickers; SWELL does that by itself.
void paintWindow(HWND hwnd, const std::function<void(HDC dc)> &paint);

} // namespace olaaf
