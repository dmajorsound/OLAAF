// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The progress window (see progress.h). The work runs on its own thread while the window animates on REAPER's thread;
// the two share only the fraction, the current step's text and the cancel flag, guarded by a mutex. The window is
// drawn by hand like the import dialog, so it looks the same on macOS and Windows.

// C++ headers before SWELL / windows.h (they define min and max).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "progress.h"
#include "errorlog.h"
#include "native_window.h"
#include "update.h"
#include "theme.h"
#include "logo.h"
#include "fonts.h"

// macOS and Linux: SWELL builds the (empty) dialog from this resource; everything in it is drawn by hand.
#define IDD_OLAAF_PROGRESS 4711
#ifndef _WIN32
#include "../../third_party/reaper-sdk/WDL/swell/swell-dlggen.h"
#ifndef SWELL_DLG_WS_DEFAULT_SCALING
#define SWELL_DLG_WS_DEFAULT_SCALING 0
#endif
// SWELL's resource macros are not C++ statements, so clang-format leaves this block as it is.
// clang-format off
SWELL_DEFINE_DIALOG_RESOURCE_BEGIN(IDD_OLAAF_PROGRESS, SWELL_DLG_WS_FLIPPED | SWELL_DLG_WS_NOAUTOSIZE | SWELL_DLG_WS_OPAQUE,
                                   "OLAAF", 560, 340, 1.0)
BEGIN
END
SWELL_DEFINE_DIALOG_RESOURCE_END(IDD_OLAAF_PROGRESS)
// clang-format on
#endif

// windows.h and SWELL define min and max as macros, which would break std::min / std::max.
#undef min
#undef max

namespace olaaf {

namespace {

// The colors come from the shared theme (theme.h), like in the other dmajorsound tools; the meter colors are fixed.
#define kFace (theme().face)
#define kPanel (theme().panel)
#define kLine (theme().line)
#define kMute (theme().mute)
#define kInk (theme().ink)
#define kBlue (theme().blue)
const COLORREF kWhite = RGB(0xff, 0xff, 0xff);
const COLORREF kGreen = RGB(0x1D, 0x9E, 0x75);
const COLORREF kAmber = RGB(0xE8, 0xA0, 0x20);
const COLORREF kRed = RGB(0xe2, 0x3b, 0x2e);

// What the worker thread and the window share. The mutex guards fraction, detail, done and result; cancel is atomic.
struct Shared {
  std::mutex m;
  std::condition_variable cv;
  double fraction = 0.0;
  std::string detail = "Reading the AAF";
  bool done = false;
  bool result = false;
  std::atomic<bool> cancel{false};
};

// The window's own state: start time for the animation, where the Cancel button is, the screen scale and the fonts.
struct Ui {
  Shared *sh = nullptr;
  std::chrono::steady_clock::time_point t0;
  RECT cancelRc{};
  double scale = 1.0;
  HFONT fTitle = nullptr, fTag = nullptr, fLine = nullptr, fSmall = nullptr, fBtn = nullptr;
};

// The fun lines for one kind of step, chosen by how the step's text starts.
struct FunLines {
  const char *step;
  std::vector<const char *> lines;
};

// Returns one of the fun lines for what the worker is doing right now, changing every 2.2 seconds.
const char *funLine(const std::string &detail, double t) {
  static const std::vector<const char *> copy = {"Copying the audio...", "Moving the files into place..."};
  static const std::vector<const char *> finish = {"Counting fades...", "Building your Reaper session..."};
  static const std::vector<FunLines> steps = {
      {"Extracting", {"Unpacking the embedded audio...", "Freeing the audio from the AAF..."}},
      {"Converting", {"Converting MXF to Broadcast WAV...", "Repacking the audio, bit for bit..."}},
      {"Copying", copy},
      {"Linking", copy},
      {"Combining", {"Teaching the L to meet the R...", "Building stereo files..."}},
      {"Done", finish},
      {"Building", finish},
      {"", {"Reading the AAF...", "Lining up the timecode...", "Finding every clip..."}}}; // anything else
  const auto step = std::find_if(steps.begin(), steps.end(),
                                 [&](const FunLines &s) { return detail.compare(0, strlen(s.step), s.step) == 0; });
  return step->lines[(size_t)(t / 2.2) % step->lines.size()];
}

// Creates the UI font (Mulish, embedded) at a pixel size, scaled for the screen.
HFONT makeFont(double px, bool bold, double scale) {
  const char *face = uiFontFace(false); // Mulish, embedded
  return CreateFont(-(int)std::lround(px * scale), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, face);
}

// Fills a rectangle with one color.
void fill(HDC dc, int l, int t, int r, int b, COLORREF c) {
  RECT rc = {l, t, r, b};
  HBRUSH br = CreateSolidBrush(c);
  FillRect(dc, &rc, br);
  DeleteObject(br);
}

// Draws a rectangle with a 1 px border.
void frame(HDC dc, int l, int t, int r, int b, COLORREF line, COLORREF inside) {
  fill(dc, l, t, r, b, line);
  fill(dc, l + 1, t + 1, r - 1, b - 1, inside);
}

// Draws one line of text in a box, vertically centered, cut with "..." when it is too long.
void text(HDC dc, HFONT f, COLORREF c, const std::string &s, int l, int t, int r, int b, int align) {
  HGDIOBJ old = SelectObject(dc, f);
  SetTextColor(dc, c);
  SetBkMode(dc, TRANSPARENT);
  RECT rc = {l, t, r, b};
  olDrawText(dc, s.c_str(), &rc, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
  SelectObject(dc, old);
}

// Draws the progress window. Lengths are in layout pixels, scaled for the screen.
class ProgressPainter {
public:
  ProgressPainter(HWND hwnd, HDC dc, Ui *ui) : dc_(dc), ui_(ui) {
    RECT client;
    GetClientRect(hwnd, &client);
    width_ = client.right;
    height_ = client.bottom;
    left_ = S(16);
    right_ = width_ - S(16);
  }

  void paint();

private:
  // The parts of the window from top to bottom.
  void header();
  void meterBars(double t);
  void bar(double fraction);
  void cancelButton();

  int S(double v) const { return (int)std::lround(v * ui_->scale); }

  HDC dc_;
  Ui *ui_;
  int width_, height_, left_, right_; // the window, and the edges of its content
};

// Draws the whole window for this moment of the animation.
void ProgressPainter::paint() {
  double fraction;
  std::string detail;
  {
    std::lock_guard<std::mutex> lk(ui_->sh->m);
    fraction = ui_->sh->fraction;
    detail = ui_->sh->detail;
  }
  const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - ui_->t0).count();

  fill(dc_, 0, 0, width_, height_, kFace);
  header();
  frame(dc_, left_, S(58), right_, S(250), kLine, kPanel);
  meterBars(t);

  // The fun line in capitals, the progress, and what is really happening.
  std::string line = funLine(detail, t);
  for (char &c : line) c = (char)toupper((unsigned char)c);
  text(dc_, ui_->fLine, kMute, line, left_ + S(16), S(154), right_ - S(16), S(172), DT_CENTER);
  bar(fraction);
  text(dc_, ui_->fSmall, kMute, detail, left_ + S(16), S(204), right_ - S(16), S(222), DT_CENTER);

  cancelButton();
  fill(dc_, left_, S(302), right_, S(303), kLine);
  text(dc_, ui_->fTag, kMute, "V " OLAAF_VERSION_STRING " developed with AI assistance", left_, S(306), right_, S(324),
       DT_LEFT);
}

// The symbol, the name with what it does, the tag line and the dmajorsound logo.
void ProgressPainter::header() {
  fill(dc_, S(16), S(18), S(42), S(44), kBlue);
  fill(dc_, S(22), S(24), S(31), S(27), kWhite);
  fill(dc_, S(26), S(29), S(37), S(32), kWhite);
  fill(dc_, S(22), S(34), S(29), S(37), kWhite);
  text(dc_, ui_->fTitle, kInk, "OLAAF", S(52), S(16), S(400), S(34), DT_LEFT);

  // Measure the name to put the rest behind it; a useless answer falls back to its usual width.
  HGDIOBJ old = SelectObject(dc_, ui_->fTitle);
  RECT m = {0, 0, 4000, 100};
  olDrawText(dc_, "OLAAF", &m, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc_, old);
  int nameW = m.right - m.left;
  if (nameW < S(20) || nameW > S(200)) nameW = S(46);
  text(dc_, ui_->fLine, kMute, "\xe2\x80\x93 AAF Import for Reaper", S(52) + nameW + S(6), S(16), S(520), S(34),
       DT_LEFT);

  text(dc_, ui_->fTag, kMute, "Do you wanna build a Reaper Session?", S(52), S(33), S(400), S(46), DT_LEFT);
  drawDmajorLogo(dc_, right_, S(31), S(26), kInk, kMute, ui_->fTag);
}

// The bouncing meter bars, with the same motion as the loader of the other dmajorsound tools (1 s ease-in-out,
// staggered).
void ProgressPainter::meterBars(double t) {
  static const double delays[7] = {0, -0.85, -0.55, -0.3, -0.7, -0.15, -0.45};
  const int barW = S(8), gap = S(5), barH = S(54), bottom = S(86) + barH;
  int l = (width_ - (7 * barW + 6 * gap)) / 2;
  for (double delay : delays) {
    const double phase = std::fmod(t - delay, 1.0);             // the delays are negative, so this is 0..1
    const double x = phase < 0.5 ? phase * 2 : (1 - phase) * 2; // up and down again
    const double level = 0.15 + 0.85 * x * x * (3 - 2 * x);     // eased
    const int h = (int)std::lround(barH * level), r = l + barW;
    const int greenT = bottom - (int)std::lround(h * 0.62), amberT = bottom - (int)std::lround(h * 0.84);
    fill(dc_, l, greenT, r, bottom, kGreen);
    fill(dc_, l, amberT, r, greenT, kAmber);
    fill(dc_, l, bottom - h, r, amberT, kRed);
    l = r + gap;
  }
}

// The progress bar with its percentage.
void ProgressPainter::bar(double fraction) {
  const int l = left_ + S(24), r = right_ - S(24) - S(48), t = S(184), b = S(193);
  frame(dc_, l, t, r, b, kLine, kFace);
  const int fillR = l + 1 + (int)std::lround((r - l - 2) * std::max(0.0, std::min(1.0, fraction)));
  if (fillR > l + 1) fill(dc_, l + 1, t + 1, fillR, b - 1, kBlue);
  const std::string percent = std::to_string((int)std::floor(fraction * 100.0 + 0.5)) + "%";
  text(dc_, ui_->fSmall, kInk, percent, r + S(6), t - S(4), right_ - S(24), b + S(4), DT_RIGHT);
}

// The Cancel button, which reads "Stopping..." once it was clicked.
void ProgressPainter::cancelButton() {
  const RECT rc = {right_ - S(84), S(260), right_, S(290)};
  ui_->cancelRc = rc;
  frame(dc_, rc.left, rc.top, rc.right, rc.bottom, kLine, kPanel);
  text(dc_, ui_->fBtn, kInk, ui_->sh->cancel.load() ? "Stopping..." : "Cancel", rc.left, rc.top, rc.right, rc.bottom,
       DT_CENTER);
}

// The window's message handler: sets up size and fonts, repaints 25 times a second until the work is done, and turns
// a click on Cancel, Esc or closing the window into a cancel request.
INT_PTR CALLBACK dlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  Ui *ui = (Ui *)windowData(hwnd);
  switch (msg) {
  case WM_INITDIALOG: {
    ui = (Ui *)lp;
    setWindowData(hwnd, ui);
    ui->scale = monitorScale(hwnd);
    fitWindow(hwnd, 560, 340, ui->scale);
    SetWindowText(hwnd, "OLAAF");
    ui->fTitle = makeFont(16, true, ui->scale);
    ui->fTag = makeFont(10, false, ui->scale);
    ui->fLine = makeFont(13, true, ui->scale);
    ui->fSmall = makeFont(11.5, false, ui->scale);
    ui->fBtn = makeFont(12.5, false, ui->scale);
    SetTimer(hwnd, 1, 40, NULL);
    return 0;
  }
  case WM_TIMER: {
    bool done;
    {
      std::lock_guard<std::mutex> lk(ui->sh->m);
      done = ui->sh->done;
    }
    if (done) {
      KillTimer(hwnd, 1);
      EndDialog(hwnd, 1);
      return 0;
    }
    InvalidateRect(hwnd, NULL, FALSE);
    return 0;
  }
  case WM_ERASEBKGND: return 1;
  case WM_PAINT: paintWindow(hwnd, [&](HDC dc) { ProgressPainter(hwnd, dc, ui).paint(); }); return 0;
  case WM_LBUTTONUP: {
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    if (PtInRect(&ui->cancelRc, p)) ui->sh->cancel = true;
    return 0;
  }
  case WM_COMMAND:
    if (LOWORD(wp) == IDCANCEL) ui->sh->cancel = true; // Esc.
    return 0;
  case WM_CLOSE:
    ui->sh->cancel = true; // The window closes once the worker has stopped.
    return 0;
  case WM_DESTROY:
    if (ui) {
      DeleteObject(ui->fTitle);
      DeleteObject(ui->fTag);
      DeleteObject(ui->fLine);
      DeleteObject(ui->fSmall);
      DeleteObject(ui->fBtn);
    }
    return 0;
  }
  return 0;
}

} // namespace

// Starts `work` on a worker thread and waits for it. The progress window only opens when the work takes longer than
// 400 ms; it closes itself when the work is done. Returns what `work` returned.
bool runWithProgress(HWND parent, const std::function<bool(const Progress &)> &work, bool *cancelled) {
  Shared sh;
  Progress prog = [&sh](double f, const std::string &what) {
    std::lock_guard<std::mutex> lk(sh.m);
    sh.fraction = f;
    sh.detail = what;
    return !sh.cancel.load();
  };
  std::thread th([&]() {
    // An exception must not leave the worker thread: that would take REAPER down. It goes to the error log instead,
    // and the work counts as failed.
    bool r = false;
    try {
      r = work(prog);
    } catch (const std::exception &e) {
      std::string what;
      {
        std::lock_guard<std::mutex> lk(sh.m);
        what = sh.detail;
      }
      logError("Unexpected error" + (what.empty() ? std::string() : " (" + what + ")") + ": " + e.what());
    } catch (...) { logError("Unexpected error of an unknown kind while working in the background."); }
    std::lock_guard<std::mutex> lk(sh.m);
    sh.result = r;
    sh.done = true;
    sh.cv.notify_all();
  });

  // Small AAFs finish before the window would even appear.
  {
    std::unique_lock<std::mutex> lk(sh.m);
    sh.cv.wait_for(lk, std::chrono::milliseconds(400), [&] { return sh.done; });
  }
  bool needUi;
  {
    std::lock_guard<std::mutex> lk(sh.m);
    needUi = !sh.done;
  }
  if (needUi) {
    Ui ui;
    ui.sh = &sh;
    ui.t0 = std::chrono::steady_clock::now();
    const WindowSpec spec = {IDD_OLAAF_PROGRESS, WindowFrame::Fixed, 300, 180};
    runWindow(parent, spec, (DLGPROC)dlgProc, &ui);
  }
  th.join();
  if (cancelled) *cancelled = sh.cancel.load();
  return sh.result;
}

} // namespace olaaf
