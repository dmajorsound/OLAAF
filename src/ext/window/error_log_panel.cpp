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

// Draws the error log popover under the note: the newest entries, Clear log, Save as and Send to support. `maxR` is
// the window's right edge in layout units, so the popover stays inside it.
void paintLogPopover(State *st, const Gfx &g, double maxR) {
  std::vector<LogEntry> entries = errorLogEntries();
  if (entries.empty()) {
    st->logOpen = false;
    return;
  }

  // The newest entries first, up to two lines each, as many as fit into six rows.
  const double w = 560, timeW = 118;
  double r = std::min(st->logR, maxR), l = r - w, t = st->logB + 6;
  if (l < 8) {
    l = 8;
    r = l + w;
  }
  const double textL = l + 16 + timeW, textR = r - 16;
  struct Row {
    std::string when;
    std::vector<std::string> lines;
    bool serious;
  };
  std::vector<Row> rows;
  int lineCount = 0;
  for (size_t i = entries.size(); i-- > 0 && rows.size() < 6;) {
    bool cut = false;
    Row row;
    row.when = entries[i].when.substr(0, 16); // without the seconds
    row.serious = entries[i].serious;
    row.lines = fitLines(g, st->fSmall, entries[i].what, textR - textL, 2, &cut);
    if (row.lines.empty()) row.lines.push_back("");
    lineCount += (int)row.lines.size();
    rows.push_back(row);
  }
  int older = (int)entries.size() - (int)rows.size();
  const double lineH = 17, rowGap = 10;
  double listH = lineCount * lineH + (rows.size() - 1) * rowGap + (older > 0 ? 24 : 0);

  // What the last action did, or what Send to support will do: below the buttons, up to two lines.
  std::string note = !st->logNote.empty()
                         ? st->logNote
                         : "Send to support saves the log to " + logSendFolderName() + " and opens an email to " +
                               OLAAF_SUPPORT_MAIL + ". Please attach the file.";
  bool noteCut = false;
  std::vector<std::string> noteLines = fitLines(g, st->fSmall, note, w - 32, 2, &noteCut);
  double h = 64 + listH + 18 + 1 + 16 + 30 + 10 + noteLines.size() * lineH + 14;

  // The panel, with a soft shadow like the other popovers.
  g.rfill(l - 1, t + 2, r + 3, t + h + 6, 12, mixColor(kFace, RGB(0, 0, 0), olaaf::darkTheme() ? 0.35 : 0.10));
  g.rbox(l, t, r, t + h, 12, kLine, kPop);
  addHit(st, l, t, r, t + h, H_LOG_BG, 0);
  g.text(st->fBold, kInk, "Error log", l + 16, t + 12, r - 60, t + 32, DT_LEFT);
  g.text(st->fSmall, kMute, "Problems OLAAF ran into, newest first. Send them to support so they can be fixed.", l + 16,
         t + 32, r - 60, t + 50, DT_LEFT);
  button(st, g, r - 44, t + 12, r - 16, t + 40, "\xc3\x97", H_LOG_CLOSE, 0, "Close (Esc).");

  // The entries.
  double y = t + 64;
  for (size_t k = 0; k < rows.size(); k++) {
    g.text(st->fMonoSmall, kMute, rows[k].when, l + 16, y, textL - 8, y + lineH, DT_LEFT);
    for (auto &ln : rows[k].lines) {
      g.text(st->fSmall, rows[k].serious ? kInk : kMute, ln, textL, y, textR, y + lineH, DT_LEFT); // minor: quieter
      y += lineH;
    }
    y += rowGap;
  }
  y -= rowGap;
  if (older > 0) {
    g.text(st->fSmall, kMute, strprintf("%d earlier entr%s in the saved file.", older, older == 1 ? "y is" : "ies are"),
           textL, y + 6, textR, y + 24, DT_LEFT);
    y += 24;
  }

  // The actions: Clear log on the left, Save as and Send to support on the right.
  y += 18;
  g.fill(l + 16, y, r - 16, y + 1, kLine);
  y += 16;
  const char *sendL = "Send to support";
  double sw = g.width(st->fBold, sendL) + 36, aw = g.width(st->fBody, "Save as\xe2\x80\xa6") + 28;
  std::string sendTip = "Saves the log to " + logSendFolderName() +
                        " and opens an email to " OLAAF_SUPPORT_MAIL ". Attach the file before you send it.";
  button(st, g, r - 16 - sw, y, r - 16, y + 30, sendL, H_LOG_SEND, 0, std::move(sendTip), true);
  button(st, g, r - 16 - sw - 8 - aw, y, r - 16 - sw - 8, y + 30, "Save as\xe2\x80\xa6", H_LOG_SAVE, 0,
         "Save the log as a text file.");
  double cw = g.width(st->fBody, "Clear log");
  g.text(st->fBody, kBlue, "Clear log", l + 16, y, l + 16 + cw + 4, y + 30, DT_LEFT);
  addHit(st, l + 12, y, l + 20 + cw, y + 30, H_LOG_CLEAR, 0, "Empty the log. The note on top goes away.");
  y += 30 + 10;

  // The note below the buttons (worked out above, for the height).
  for (auto &ln : noteLines) {
    g.text(st->fSmall, st->logNote.empty() ? kMute : kInk, ln, l + 16, y, r - 16, y + lineH, DT_LEFT);
    y += lineH;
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
  InvalidateRect(st->hwnd, NULL, FALSE);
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
  if (repaint) InvalidateRect(st->hwnd, NULL, FALSE);
}

} // namespace olaaf
