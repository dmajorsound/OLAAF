// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The error log in the windows: the note on top, the popover with the entries and its buttons.
//
// While the error log has entries, a note sits on top of both windows: a dot and "Error log" with the number of
// entries. Only serious problems make it red, and its dot blinks only while a serious one has not been looked at yet;
// minor entries leave it gray and still, so they do not distract from the work. A click opens a popover with the
// newest entries, from where the log is saved as a file or sent to support (see errorlog.h).

#include "error_log_panel.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../errorlog.h"
#include "../theme.h"
#include "../update.h"
#include "colors.h"
#include "file_dialogs.h"
#include "gfx.h"
#include "layout.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// Draws the error log note with its right edge at `right`, centered on `mid`. Returns its left edge, or `right` when
// the log is empty and nothing is drawn.
// Why (2026-12-14, Bernd's request, PR 2 and PR 3): the note sits on top of both windows so a problem is seen without
// opening anything. Bernd asked after 1.0.4 that it blink only for strong problems; minor entries keep it gray and
// still.
double paintLogNote(State *st, const Gfx &g, double right, double mid) {
  int n = errorLogCount();
  if (n <= 0) return right;
  bool fresh = errorLogUnseenSerious() > 0;
  bool serious = false;
  for (auto &e : errorLogEntries()) serious |= e.serious;
  std::string label = "Error log";
  std::string count = std::to_string(n);
  double lw = g.width(st->fSmall, label), cw = g.width(st->fTiny, count);
  double w = 10 + 8 + 7 + lw + 6 + cw + 10, l = right - w, t = mid - 15, b = mid + 15;
  // Red for serious problems, the quiet gray of the window's lines and hints for minor ones only.
  COLORREF dot = serious ? RGB(0xE0, 0x4F, 0x4F) : mixColor(kPanel, kMute, 0.7);
  COLORREF ink = serious ? kRed : kMute;
  COLORREF edge = serious ? mixColor(kPanel, kRed, st->logOpen ? 0.9 : 0.35) : (st->logOpen ? kMute : kLine);
  g.rbox(l, t, right, b, 8, edge, st->logOpen && serious ? mixColor(kPanel, kRed, 0.08) : kPanel);

  // The dot: full while it is "on" (or once everything has been looked at), a ring while "off".
  double cx = l + 14, dr = 4;
  if (!fresh || st->logBlinkOn) g.rfill(cx - dr, mid - dr, cx + dr, mid + dr, dr, dot);
  else g.rbox(cx - dr, mid - dr, cx + dr, mid + dr, dr, dot, kPanel);
  g.text(st->fSmall, ink, label, cx + dr + 7, t, cx + dr + 7 + lw + 4, b, DT_LEFT);
  g.text(st->fTiny, kMute, count, right - 10 - cw - 1, t + 1, right - 6, b, DT_LEFT);
  std::string tip =
      n == 1 ? "OLAAF ran into a problem. Click to see it, save the log or send it to support."
             : "OLAAF ran into " + count + " problems. Click to see them, save the log or send it to support.";
  addHit(st, l, t, right, b, H_LOG, 0, std::move(tip));
  st->logR = right;
  st->logB = b;
  return l;
}

// Returns the name of the folder that Send to support saves into (the download folder), for the popover's text.
static std::string logSendFolderName() {
  std::string dir = updateFolder();
  while (dir.size() > 1 && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
  std::string name = baseName(dir);
  return name.empty() ? dir : name;
}

// ---- The popover ----

static const double kLogW = 560, kLogTimeW = 118; // the popover, and its column with the time
static const double kLogLineH = 17, kLogRowGap = 10;

// One entry as shown: up to two lines.
struct LogRow {
  std::string when;
  std::vector<std::string> lines;
  bool serious;
};

// Returns the newest entries first, as many as fit into six rows.
static std::vector<LogRow> newestRows(State *st, const Gfx &g, const std::vector<LogEntry> &entries) {
  std::vector<LogRow> rows;
  for (size_t i = entries.size(); i-- > 0 && rows.size() < 6;) {
    bool cut = false;
    LogRow row;
    row.when = entries[i].when.substr(0, 16); // without the seconds
    row.serious = entries[i].serious;
    row.lines = fitLines(g, st->fSmall, entries[i].what, kLogW - 32 - kLogTimeW, 2, &cut);
    if (row.lines.empty()) row.lines.push_back("");
    rows.push_back(std::move(row));
  }
  return rows;
}

// Returns the height of the list; `older` entries that are not shown get a line of their own.
static double listHeight(const std::vector<LogRow> &rows, int older) {
  double h = ((double)rows.size() - 1) * kLogRowGap + (older > 0 ? 24 : 0);
  for (const LogRow &row : rows) h += (double)row.lines.size() * kLogLineH;
  return h;
}

// Draws the entries between l and r and returns where the list ends.
static double paintLogRows(State *st, const Gfx &g, const std::vector<LogRow> &rows, int older, double l, double r,
                           double y) {
  const double textL = l + kLogTimeW;
  for (const LogRow &row : rows) {
    g.text(st->fMonoSmall, kMute, row.when, l, y, textL - 8, y + kLogLineH, DT_LEFT);
    for (const std::string &line : row.lines) {
      g.text(st->fSmall, row.serious ? kInk : kMute, line, textL, y, r, y + kLogLineH, DT_LEFT); // minor: quieter
      y += kLogLineH;
    }
    y += kLogRowGap;
  }
  y -= kLogRowGap;
  if (older <= 0) return y;
  g.text(st->fSmall, kMute, strprintf("%d earlier entr%s in the saved file.", older, older == 1 ? "y is" : "ies are"),
         textL, y + 6, r, y + 24, DT_LEFT);
  return y + 24;
}

// Draws the actions: Clear log on the left, Save as and Send to support on the right.
static void paintLogActions(State *st, const Gfx &g, double l, double r, double y) {
  const char *send = "Send to support", *save = "Save as\xe2\x80\xa6", *clear = "Clear log";
  const double sendL = r - g.width(st->fBold, send) - 36, saveR = sendL - 8;
  button(st, g, sendL, y, r, y + 30, send, H_LOG_SEND, 0,
         "Saves the log to " + logSendFolderName() +
             " and opens an email to " OLAAF_SUPPORT_MAIL ". Attach the file before you send it.",
         true);
  button(st, g, saveR - g.width(st->fBody, save) - 28, y, saveR, y + 30, save, H_LOG_SAVE, 0,
         "Save the log as a text file.");
  const double clearR = l + g.width(st->fBody, clear) + 4;
  g.text(st->fBody, kBlue, clear, l, y, clearR, y + 30, DT_LEFT);
  addHit(st, l - 4, y, clearR, y + 30, H_LOG_CLEAR, 0, "Empty the log. The note on top goes away.");
}

// Draws the error log popover under the note: the newest entries, Clear log, Save as and Send to support. `maxR` is
// the window's right edge in layout units, so the popover stays inside it.
void paintLogPopover(State *st, const Gfx &g, double maxR) {
  const std::vector<LogEntry> entries = errorLogEntries();
  if (entries.empty()) {
    st->logOpen = false;
    return;
  }
  const std::vector<LogRow> rows = newestRows(st, g, entries);
  const int older = (int)(entries.size() - rows.size());

  // What the last action did, or what Send to support will do: below the buttons, up to two lines.
  const std::string note = !st->logNote.empty() ? st->logNote
                                                : "Send to support saves the log to " + logSendFolderName() +
                                                      " and opens an email to " OLAAF_SUPPORT_MAIL
                                                      ". Please attach the file.";
  bool cut = false;
  const std::vector<std::string> noteLines = fitLines(g, st->fSmall, note, kLogW - 32, 2, &cut);

  // The popover hangs under the note, inside the window.
  const double l = std::max(8.0, std::min(st->logR, maxR) - kLogW), r = l + kLogW, t = st->logB + 6;
  const double h = 64 + listHeight(rows, older) + 18 + 1 + 16 + 30 + 10 + (double)noteLines.size() * kLogLineH + 14;
  popover(st, g, l, t, r, t + h, 12, H_LOG_BG);
  g.text(st->fBold, kInk, "Error log", l + 16, t + 12, r - 60, t + 32, DT_LEFT);
  g.text(st->fSmall, kMute, "Problems OLAAF ran into, newest first. Send them to support so they can be fixed.", l + 16,
         t + 32, r - 60, t + 50, DT_LEFT);
  button(st, g, r - 44, t + 12, r - 16, t + 40, "\xc3\x97", H_LOG_CLOSE, 0, "Close (Esc).");

  double y = paintLogRows(st, g, rows, older, l + 16, r - 16, t + 64) + 18;
  g.fill(l + 16, y, r - 16, y + 1, kLine);
  y += 16;
  paintLogActions(st, g, l + 16, r - 16, y);
  y += 40;
  for (const std::string &line : noteLines) {
    g.text(st->fSmall, st->logNote.empty() ? kMute : kInk, line, l + 16, y, r - 16, y + kLogLineH, DT_LEFT);
    y += kLogLineH;
  }
}

// Handles a click on the error log note or in its popover. Returns true when the click was one of them.
bool logClick(State *st, int id) {
  switch (id) {
  case H_LOG:
    st->logOpen = !st->logOpen;
    st->logNote.clear();
    if (st->logOpen) errorLogMarkSeen(); // looked at: the dot stops blinking
    break;
  case H_LOG_BG: break;
  case H_LOG_CLOSE: st->logOpen = false; break;
  case H_LOG_CLEAR:
    errorLogClear();
    st->logOpen = false;
    break;
  case H_LOG_SAVE: {
    std::string path, err;
    if (pickSaveFile(st->hwnd, "OLAAF: save the error log", updateFolder(), errorLogFileName(), &path)) {
      if (errorLogSave(path, &err)) st->logNote = "Saved as " + baseName(path) + ".";
      else st->logNote = err;
    }
    break;
  }
  case H_LOG_SEND: {
    std::string path, err;
    if (errorLogSendToSupport(updateFolder(), &path, &err))
      st->logNote = "Saved as " + baseName(path) + " in " + logSendFolderName() +
                    ". Your email program opens with a message to " OLAAF_SUPPORT_MAIL ": attach the file, then send.";
    else st->logNote = err;
    break;
  }
  default: return false;
  }
  st->repaint();
  return true;
}

// Called on the log timer, in both windows: blinks the dot while there are unseen entries, and repaints when entries
// arrive or are cleared.
void logTick(State *st) {
  int n = errorLogCount();
  // Why (2026-12-14, Bernd's request, PR 3): blinking for every entry distracted from the work.
  bool fresh = errorLogUnseenSerious() > 0; // only serious problems blink
  bool repaint = n != st->logShown;
  st->logShown = n;
  if (fresh) {
    st->logBlinkOn = !st->logBlinkOn;
    repaint = true;
  } else if (!st->logBlinkOn) {
    st->logBlinkOn = true;
    repaint = true;
  }
  if (repaint) st->repaint();
}

} // namespace olaaf
