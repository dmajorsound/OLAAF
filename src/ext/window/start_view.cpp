// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// What the start window shows: the brand, the three steps, the file types, the AAFs opened before, and the buttons.

#include "start_view.h"

#include <algorithm>
#include <string>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../logo.h"
#include "../theme.h"
#include "brand.h"
#include "colors.h"
#include "error_log_panel.h"
#include "gfx.h"
#include "layout.h"
#include "session_info.h"
#include "update_note.h"
#include "widgets.h"

namespace olaaf {

static const double kLeft = 32, kRight = kStartW - 32; // the margins
static const double kColumnR = 484;                    // where the right column (Opened before) starts
static const double kLeftR = kColumnR - 32;            // right end of the left column

// Draws a text over at most maxLines lines from y on. Returns the y under the last one.
static double paragraph(const Gfx &g, HFONT font, COLORREF color, const std::string &text, double l, double y, double r,
                        double lineH, int maxLines) {
  bool cut = false;
  for (const std::string &line : fitLines(g, font, text, r - l, maxLines, &cut)) {
    g.text(font, color, line, l, y, r, y + lineH, DT_LEFT);
    y += lineH;
  }
  return y;
}

// Draws one line of text, cut with an ellipsis when it is wider than maxW.
static void cutLine(const Gfx &g, HFONT font, COLORREF color, const std::string &text, double maxW, double l, double t,
                    double r, double b) {
  bool cut = false;
  const std::vector<std::string> line = fitLines(g, font, text, maxW, 1, &cut);
  g.text(font, color, line.empty() ? "" : line[0], l, t, r, b, DT_LEFT);
}

// Draws the bar on top: OLAAF on the left (a click opens the look menu, as in the import window), dmajorsound on the
// right, and the error log note while the log has entries.
static void paintBar(State *st, const Gfx &g) {
  const double mid = kTopH / 2;
  g.fill(0, kTopH - 1, kStartW, kTopH, kLine);
  paintBrandButton(st, g, mid, "The look: System, Dark or Light.");
  const int logoL = drawDmajorLogo(g.dc, g.X(kRight), g.Y(mid), g.S(16), kMute, kMute, st->fSmall);
  paintLogNote(st, g, st->layoutX(logoL) - 20, mid);
}

// Draws the headline, with a paper plane coming in to land, and what OLAAF does.
static void paintHeadline(State *st, const Gfx &g) {
  const char *headline = "Prepare for landing";
  g.text(st->fHero, kInk, headline, kLeft, 86, kRight, 124, DT_LEFT);
  const double x = kLeft + g.width(st->fHero, headline) + 16;
  g.polyAA({{x + 40, 120}, {x, 98}, {x + 18, 99}}, kBlue);
  g.polyAA({{x + 40, 120}, {x + 18, 99}, {x + 17, 84}}, theme().blueLine);
  g.fill(x - 2, 123, x + 54, 125, kLine); // the runway
  paragraph(g, st->fBody, kMute,
            "Bring an edit from the picture department into REAPER: its tracks, clips, fades and levels, "
            "at the right timecode.",
            kLeft, 130, kRight, 19, 2);
}

// Draws the three steps from the file to the REAPER session.
static void paintSteps(State *st, const Gfx &g) {
  static const struct {
    const char *title, *text;
  } steps[] = {{"Choose the file", "The AAF the editor sent you. Several reels? Choose them all at once."},
               {"Look it over", "Tracks, timecode and missing audio. Nothing changes until you import."},
               {"Land in REAPER", "OLAAF builds the tracks in the project you have open."}};
  const double x = kLeft + 40;
  double y = 190;
  int number = 1;
  for (const auto &step : steps) {
    g.rfill(kLeft, y, kLeft + 26, y + 26, 13, kBlue);
    g.text(st->fBold, kWhiteFixed, std::to_string(number++), kLeft, y, kLeft + 26, y + 26, DT_CENTER);
    g.text(st->fBold, kInk, step.title, x, y + 2, kLeftR, y + 22, DT_LEFT);
    paragraph(g, st->fSmall, kMute, step.text, x, y + 24, kLeftR, 17, 2);
    y += 62;
  }
}

// Draws the file types: AAF, and what is still to come.
static void paintFormats(State *st, const Gfx &g) {
  static const struct {
    const char *name, *from, *tip;
    bool ready;
  } formats[] = {{"AAF", "from Avid, Premiere, Resolve, Pro Tools, Nuendo, Logic",
                  "AAF: the usual way to hand an edit to sound. Most picture editors can export it.", true},
                 {"DAWproject", "from Cubase, Bitwig, Studio One \xc2\xb7 coming soon",
                  "DAWproject files can't be opened yet. Ask for an AAF in the meantime.", false}};
  const double l = kLeft - 8, r = kColumnR - 24, cx = kLeft + 8, nameL = kLeft + 26;
  g.text(st->fSmall, kMute, "What did you get?", kLeft, 382, kLeftR, 400, DT_LEFT);
  double y = 404;
  int index = 0;
  for (const auto &f : formats) {
    const double cy = y + 16;
    if (f.ready) {
      g.rbox(l, y, r, y + 32, 8, theme().blueLine, kBlueSoft);
      g.rfill(cx - 8, cy - 8, cx + 8, cy + 8, 8, kBlue);
      g.rfill(cx - 3, cy - 3, cx + 3, cy + 3, 3, kWhiteFixed);
    } else g.rbox(cx - 8, cy - 8, cx + 8, cy + 8, 8, kLine, kPanel);
    const double fromL = nameL + g.width(st->fBold, f.name) + 10;
    g.text(st->fBold, f.ready ? kInk : kMute, f.name, nameL, y, fromL - 6, y + 32, DT_LEFT);
    cutLine(g, st->fSmall, kMute, f.from, kLeftR - fromL, fromL, y, kLeftR, y + 32);
    addHit(st, l, y, r, y + 32, f.ready ? H_START_FMT : H_NONE, index++, f.tip);
    y += 36;
  }
}

// Draws one AAF opened before: its name and folder, or that it is no longer there.
static void paintRecentFile(State *st, const Gfx &g, int index, const std::string &path, double y) {
  const bool there = fileExists(path);
  const double l = kColumnR + 12, width = kRight - kColumnR - 16;
  if (there && st->startHover == index) g.rfill(kColumnR + 4, y, kRight + 4, y + 40, 8, kBlueSoft);
  cutLine(g, st->fBody, there ? kInk : kMute, baseName(path), width, l, y + 3, kRight, y + 22);
  const std::string where = there ? shortPath(dirName(path), 60) : "Not found: " + shortPath(dirName(path), 48);
  cutLine(g, st->fTiny, there ? kMute : kRed, where, width, l, y + 22, kRight, y + 38);
  addHit(st, kColumnR + 4, y, kRight + 4, y + 40, there ? H_START_RECENT : H_NONE, index,
         there ? "Open this AAF again." : "This AAF isn't where it was. Choose it with the button below.");
}

// Draws the AAFs opened before, the last one first.
static void paintRecent(State *st, const Gfx &g) {
  const double l = kColumnR + 12;
  g.fill(kColumnR - 8, 190, kColumnR - 7, 470, kLine);
  g.text(st->fSmall, kMute, "Opened before", l, 186, kRight, 204, DT_LEFT);
  if (!st->start || st->start->recent.empty()) {
    paragraph(g, st->fSmall, kMute, "The AAFs you open show up here, so the next landing is one click away.", l, 210,
              kRight, 17, 3);
    return;
  }
  const std::vector<std::string> &recent = st->start->recent;
  const int count = (int)std::min<size_t>(recent.size(), 6);
  for (int i = 0; i < count; i++) paintRecentFile(st, g, i, recent[(size_t)i], 210 + i * 44);
}

// Draws the bottom: a hint, the update note, Cancel and the one main button.
static void paintBottom(State *st, const Gfx &g) {
  const double top = kStartH - 46, bottom = kStartH - 14;
  g.fill(0, kStartH - 60, kStartW, kStartH - 59, kLine);
  const char *pick = "Choose AAF\xe2\x80\xa6";
  const double pickL = kRight - std::max(150.0, g.width(st->fBold, pick) + 40);
  button(st, g, pickL, top, kRight, bottom, pick, H_START_PICK, 0, "Opens the file chooser (Return).", true);
  const double cancelR = pickL - 8, cancelL = cancelR - g.width(st->fBody, "Cancel") - 24;
  g.text(st->fBody, kMute, "Cancel", cancelL, top, cancelR, bottom, DT_CENTER);
  addHit(st, cancelL, top, cancelR, bottom, H_START_CANCEL, 0, "Close OLAAF (Esc).");

  // A newer OLAAF: right before Cancel, like in the import window's footer.
  double hintR = cancelL - 8;
  const double noteL = paintUpdateNote(st, g, hintR, top, bottom);
  if (noteL < hintR) hintR = noteL - 16;

  // The hint of what is under the mouse, centered over one or two lines.
  const std::string hint = !st->tip.empty() ? st->tip : "Return opens the file chooser, Esc closes this window.";
  bool cut = false;
  const size_t lines = fitLines(g, st->fSmall, hint, hintR - kLeft, 2, &cut).size();
  paragraph(g, st->fSmall, st->tip.empty() ? kMute : kInk, hint, kLeft, (top + bottom) / 2 - lines * 8.5, hintR, 17, 2);
}

void paintStart(State *st, HDC dc) {
  const Gfx g = beginPaint(st, dc);
  paintBar(st, g);
  paintHeadline(st, g);
  paintSteps(st, g);
  paintFormats(st, g);
  paintRecent(st, g);
  paintBottom(st, g);

  // Over everything.
  if (st->themeMenu) paintThemeMenu(st, g);
  if (st->logOpen) paintLogPopover(st, g, kStartW - 8);
}

} // namespace olaaf
