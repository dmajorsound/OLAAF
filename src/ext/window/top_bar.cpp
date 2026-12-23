// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The bar on top of the import window: the brand, the shown AAF with its details, where it lands in REAPER, and the
// main buttons.

#include "top_bar.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "../update.h"
#include "brand.h"
#include "colors.h"
#include "error_log_panel.h"
#include "layout.h"
#include "reel_bar.h"
#include "session_info.h"
#include "widgets.h"

namespace olaaf {

static const double kMid = kTopH / 2;           // the middle of the bar
static const char *const kDot = "  \xc2\xb7  "; // between two details
static const char *const kLandLabel = "Starts in REAPER at";

// Draws the main buttons from the right edge to the left: Import, Cancel, Help, Options, the error log note and Edit
// cursor. Returns where they start.
static double paintActions(State *st, const Gfx &g) {
  double r = kR;
  const int tracks = shownReels(st).size() > 1 ? totalTracks(st, nullptr) : tracksToImport(st);
  const std::string import = strprintf("Import %d track%s", tracks, tracks == 1 ? "" : "s");
  const double importW = std::max(120.0, g.width(st->fBold, import) + 36);
  button(st, g, r - importW, kMid - 16, r, kMid + 16, import, H_IMPORT, 0, "Build the session in REAPER (Return).",
         true, tracks > 0);
  r -= importW + 6;

  const double cancelW = std::max(60.0, g.width(st->fBody, "Cancel") + 24);
  g.text(st->fBody, kMute, "Cancel", r - cancelW, kMid - 16, r, kMid + 16, DT_CENTER);
  addHit(st, r - cancelW, kMid - 16, r, kMid + 16, H_CANCEL, 0, "Close without importing (Esc).");
  r -= cancelW + 6;

  button(st, g, r - 30, kMid - 15, r, kMid + 15, "?", H_HELP, 0, "Help and keyboard shortcuts (H).", false, true,
         st->helpOpen);
  r -= 36;

  const double optionsW = std::max(90.0, g.width(st->fBody, "Options") + 40);
  st->optsBtn = {r - optionsW, kMid - 15, r, kMid + 15};
  button(st, g, r - optionsW, kMid - 15, r, kMid + 15, "", H_OPTS, 0,
         "Fades, stereo, markers, folders, clip gain, video and where the audio goes.", false, true, st->optsOpen);
  g.text(st->fBody, kInk, "Options", r - optionsW + 12, kMid - 15, r - 22, kMid + 15, DT_LEFT);
  g.icon("\xe2\x96\xbe", r - 14, kMid + 0.5, kInk, kPanel);
  r -= optionsW + 6;

  // The error log note, only while the log has entries.
  const double noteL = paintLogNote(st, g, r, kMid);
  if (noteL < r) r = noteL - 6;

  r -= 8;
  g.fill(r, kMid - 15, r + 1, kMid + 15, kLine);
  r -= 14;
  const double cursorW = std::max(90.0, g.width(st->fBody, "Edit cursor") + 24);
  button(st, g, r - cursorW, kMid - 15, r, kMid + 15, "Edit cursor", H_TC_CURSOR, 0,
         "The AAF starts at REAPER's edit cursor.");
  return r - cursorW;
}

// Draws where the AAF starts in REAPER, up to `r`: one timecode, click to type. A moved one gets a button that goes back
// to the AAF's own timecode. Returns where the room for the AAF's details ends.
static double paintLanding(State *st, const Gfx &g, double r) {
  const Session &s = st->imp->session();
  const double w = 168;
  const std::string own = formatTC(s.firstClip(), s.fps), land = formatTC(s.firstClip() + tcOffset(st), s.fps);
  g.text(st->fSmall, kMute, kLandLabel, r - w, kMid - 22, r, kMid - 6, DT_RIGHT);
  if (st->editKind != EditKind::Timecode) g.text(st->fMonoBig, kBlue, land, r - w, kMid - 7, r, kMid + 18, DT_RIGHT);
  for (double x = r - 3; x > r - w + 30; x -= 6) g.fill(x - 3, kMid + 19, x, kMid + 20, theme().empty);
  st->tcRc = devRect(st, r - w + 20, kMid - 6, r, kMid + 18);
  addHit(st, r - w, kMid - 22, r, kMid + 21, H_TC_VALUE, 0,
         "Where the AAF lands in REAPER. In the AAF it starts at " + own +
             ". Click and type HH:MM:SS:FF or just the digits; Return applies, Esc cancels.");
  if (std::fabs(tcOffset(st)) <= 1e-9) return r - w - 16;

  // Not just "Reset": the event bar has one too. It sits right next to the timecode.
  const double resetW = g.width(st->fBody, "Reset TC Offset") + 24;
  const double used = std::max(g.width(st->fMonoBig, land), g.width(st->fSmall, kLandLabel)) + 12;
  const double resetR = r - std::min(w, used);
  button(st, g, resetR - resetW, kMid - 13, resetR, kMid + 13, "Reset TC Offset", H_TC_RESET, 0,
         "Back to the AAF's own timecode: it starts at " + own + ".");
  return std::min(r - w, resetR - resetW) - 16;
}

// Draws the name of the only AAF in the largest type that fits, else shortened, and the + that adds more AAFs.
static void paintName(State *st, const Gfx &g, double left, double right) {
  const std::string name = baseName(st->imp->session().aafPath);
  const double room = right - left - 26; // the + needs its place too
  HFONT font = st->fHead;
  for (HFONT f : {st->fHead, st->fBold, st->fName, st->fTiny, st->fMicro}) {
    font = f;
    if (g.width(f, name) <= room) break;
  }
  bool cut = false;
  const std::vector<std::string> line = fitLines(g, font, name, room, 1, &cut);
  const std::string shown = line.empty() ? name : line[0];
  const double end = left + g.width(font, shown) + 4;
  g.text(font, kInk, shown, left, kMid - 20, end, kMid + 1, DT_LEFT);
  addHit(st, left, kMid - 20, end, kMid, H_NONE, 0, st->headTip);
  if (!st->host || !st->host->addReels) return;
  const double x = end + 4;
  g.rbox(x, kMid - 19, x + 20, kMid - 1, 9, kLine, kFace);
  g.text(st->fBody, kMute, "+", x, kMid - 20, x + 20, kMid - 1, DT_CENTER);
  addHit(st, x - 2, kMid - 21, x + 22, kMid + 1, H_REEL_ADD, 0, kAddReelTip);
}

namespace {

// One detail of the AAF in the line under its name.
struct Detail {
  std::string text;
  COLORREF color;
  int hit;
  std::string tip;
  int rank; // the highest is dropped first when room is short
};

} // namespace

// Collects the details of the shown AAF. A frame rate or sample rate that differs from the project's, and missing audio,
// stand out and can be clicked. `everything` is the hint of the others.
static std::vector<Detail> collectDetails(State *st, const std::string &media, bool allFound,
                                          const std::string &everything) {
  const Session &s = st->imp->session();
  double projFps = 0, projRate = 0;
  const bool fpsBad = fpsMismatch(st, &projFps), rateBad = srMismatch(st, &projRate);
  const double kHz = s.sampleRate / 1000.0;

  std::vector<Detail> out;
  if (!s.product.empty()) out.push_back({s.product, kMute, H_NONE, everything, 3});
  if (fpsBad)
    out.push_back({fpsText(s), kWarn, H_FPS_SHOW,
                   "The REAPER project runs at " + fpsShort(projFps) + " fps, the AAF at " + fpsText(s) + ".", 0});
  else out.push_back({fpsText(s), kMute, H_NONE, everything, 0});
  if (rateBad)
    out.push_back({strprintf("%g kHz", kHz), kWarn, H_FPS_SHOW,
                   strprintf("The REAPER project runs at %g kHz, the AAF at %g kHz.", projRate / 1000.0, kHz), 0});
  else out.push_back({strprintf("%g kHz", kHz), kMute, H_NONE, everything, 0});
  out.push_back({strprintf("%d bit", s.bits), kMute, H_NONE, everything, 2});
  if (allFound)
    out.push_back(
        {media, theme().green, H_NONE, "Every audio file the AAF needs is there (embedded audio counts).", 0});
  else out.push_back({media, kRed, H_MISS_OPEN, "Show the missing files and locate them, one by one or by folder.", 0});
  return out;
}

// Drops the least important details, then uses smaller type, until the line fits. Returns the type to use.
static HFONT fitDetails(State *st, const Gfx &g, std::vector<Detail> &details, double room) {
  std::vector<Detail> kept;
  for (HFONT f : {st->fSmall, st->fTiny})
    for (int rank = 3; rank >= 0; rank--) {
      kept.clear();
      double w = 0;
      for (const Detail &d : details) {
        if (d.rank > rank) continue;
        w += g.width(f, d.text) + (kept.empty() ? 0 : g.width(f, kDot));
        kept.push_back(d);
      }
      if (w <= room || (f == st->fTiny && rank == 0)) {
        details = std::move(kept);
        return f;
      }
    }
  return st->fTiny;
}

// Draws the line of details under the name.
static void paintDetails(State *st, const Gfx &g, std::vector<Detail> details, double left, double right) {
  const HFONT font = fitDetails(st, g, details, right - left);
  const double top = kMid + 2, bottom = kMid + 19;
  double x = left;
  for (size_t i = 0; i < details.size(); i++) {
    Detail &d = details[i];
    if (i) {
      g.text(font, kMute, kDot, x, top, right, bottom, DT_LEFT);
      x += g.width(font, kDot);
    }
    const double w = g.width(font, d.text);
    g.text(font, d.color, d.text, x, top, right, bottom, DT_LEFT);
    addHit(st, x, top, std::min(right, x + w), bottom, d.hit, 0, std::move(d.tip));
    if (d.hit == H_MISS_OPEN) st->missingX = x - 16;
    x += w;
  }
}

// Draws the shown AAF between left and right: its name or the tabs, and its details below. It always fits, with smaller
// type and fewer details; all of it is in the footer on hover.
static void paintAaf(State *st, const Gfx &g, double left, double right) {
  const Session &s = st->imp->session();
  int found = 0, total = 0;
  mediaCount(st, &found, &total);
  const std::string media =
      found == total ? strprintf("%d / %d media found", found, total)
                     : strprintf("%d of %d media missing \xe2\x80\x93 Locate\xe2\x80\xa6", total - found, total);
  st->headTip = baseName(s.aafPath) + kDot +
                (s.product.empty() ? std::string() : s.company + " " + s.product + " " + s.version + kDot) +
                fpsText(s) + kDot + strprintf("%g kHz / %d bit", s.sampleRate / 1000.0, s.bits) + kDot + "AAF starts " +
                formatTC(s.firstClip(), s.fps) + kDot + media + kDot + s.aafPath;
  if (shownReels(st).size() > 1) paintReelBar(st, g, left, right, kMid);
  else paintName(st, g, left, right);
  paintDetails(st, g, collectDetails(st, media, found == total, st->headTip), left, right);
}

void paintTopBar(State *st, const Gfx &g) {
  g.fill(0, 0, W, kTopH, kFace);
  g.fill(0, kTopH - 1, W, kTopH, kLine);
  const double brandR =
      paintBrandButton(st, g, kMid, "OLAAF " OLAAF_VERSION_STRING ", developed with AI assistance. dmajorsound.com");
  g.fill(brandR + 14, kMid - 16, brandR + 15, kMid + 16, kLine);
  const double actionsL = paintActions(st, g);
  const double infoR = paintLanding(st, g, actionsL - 12);
  paintAaf(st, g, brandR + 30, infoR);
}

} // namespace olaaf
