// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The bar on top of the import window.

#include "top_bar.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "../../core/reels.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "../update.h"
#include "brand.h"
#include "colors.h"
#include "error_log_panel.h"
#include "gfx.h"
#include "layout.h"
#include "session_info.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// Draws the bar on top: the brand, the reel tabs, where the AAF lands in REAPER (the timecode offset), notes on
// missing media and the frame rate, and on the right Help, Options, Cancel and Import.
void paintTopBar(State *st, const Gfx &g) {
  Session &s = st->imp->session();
  g.fill(0, 0, W, kTopH, kFace);
  g.fill(0, kTopH - 1, W, kTopH, kLine);
  double mid = kTopH / 2;

  // The OLAAF mark and name: "OLAAF" from the top of the mark, the version on its bottom line
  // (Mulish: capitals are 0.705 of the type size).
  double wordR = brandRight(st, g);
  if (st->themeMenu) g.rbox(10, mid - 21, wordR + 6, mid + 21, 8, kBlue, kBlueSoft); // the menu is open
  addHit(st, 10, mid - 21, wordR + 6, mid + 21, H_THEME, 0,
         "OLAAF " OLAAF_VERSION_STRING ", developed with AI assistance. dmajorsound.com");
  paintBrand(st, g, mid); // (its update note is clicked on its own)
  g.fill(wordR + 14, mid - 16, wordR + 15, mid + 16, kLine);

  // Right side, right to left: Import, Cancel, Options, | Edit cursor, where it lands.
  double r = kR;
  int ntr = shownReels(st).size() > 1 ? totalTracks(st, nullptr) : tracksToImport(st);
  std::string imp = strprintf("Import %d track%s", ntr, ntr == 1 ? "" : "s");
  double iw = std::max(120.0, g.width(st->fBold, imp) + 36);
  button(st, g, r - iw, mid - 16, r, mid + 16, imp, H_IMPORT, 0, "Build the session in REAPER (Return).", true,
         ntr > 0);
  r -= iw + 6;
  double cw = std::max(60.0, g.width(st->fBody, "Cancel") + 24);
  g.text(st->fBody, kMute, "Cancel", r - cw, mid - 16, r, mid + 16, DT_CENTER);
  addHit(st, r - cw, mid - 16, r, mid + 16, H_CANCEL, 0, "Close without importing (Esc).");
  r -= cw + 6;
  button(st, g, r - 30, mid - 15, r, mid + 15, "?", H_HELP, 0, "Help and keyboard shortcuts (H).", false, true,
         st->helpOpen);
  r -= 36;
  double ow = std::max(90.0, g.width(st->fBody, "Options") + 40);
  st->optsBtn = {r - ow, mid - 15, r, mid + 15};
  button(st, g, r - ow, mid - 15, r, mid + 15, "", H_OPTS, 0,
         "Fades, stereo, markers, folders, clip gain, video and where the audio goes.", false, true, st->optsOpen);
  g.text(st->fBody, kInk, "Options", r - ow + 12, mid - 15, r - 22, mid + 15, DT_LEFT);
  g.icon("\xe2\x96\xbe", r - 14, mid + 0.5, kInk, kPanel);
  r -= ow + 6;
  { // the error log note, only while the log has entries
    double logL = paintLogNote(st, g, r, mid);
    if (logL < r) r = logL - 6;
  }
  r -= 8;
  g.fill(r, mid - 15, r + 1, mid + 15, kLine);
  r -= 14;
  double ew = std::max(90.0, g.width(st->fBody, "Edit cursor") + 24);
  button(st, g, r - ew, mid - 15, r, mid + 15, "Edit cursor", H_TC_CURSOR, 0,
         "The AAF starts at REAPER's edit cursor.");
  r -= ew + 12;

  // Where the AAF starts in REAPER: one timecode, click to type.
  double tw = 168;
  std::string land = formatTC(s.firstClip() + tcOffset(st), s.fps);
  g.text(st->fSmall, kMute, "Starts in REAPER at", r - tw, mid - 22, r, mid - 6, DT_RIGHT);
  if (st->editKind != EditKind::Timecode) g.text(st->fMonoBig, kBlue, land, r - tw, mid - 7, r, mid + 18, DT_RIGHT);
  for (double dx = r - 3; dx > r - tw + 30; dx -= 6) g.fill(dx - 3, mid + 19, dx, mid + 20, theme().empty);
  st->tcRc = devRect(st, r - tw + 20, mid - 6, r, mid + 18);
  std::string tcTip = "Where the AAF lands in REAPER. In the AAF it starts at " + formatTC(s.firstClip(), s.fps) +
                      ". Click and type HH:MM:SS:FF or just the digits; Return applies, Esc cancels.";
  addHit(st, r - tw, mid - 22, r, mid + 21, H_TC_VALUE, 0, std::move(tcTip));
  double infoR = r - tw - 16;
  if (std::fabs(tcOffset(st)) > 1e-9) { // moved (typed or edit cursor): one click back to the AAF's own timecode
    std::string rTip = "Back to the AAF's own timecode: it starts at " + formatTC(s.firstClip(), s.fps) + ".";
    double rw = g.width(st->fBody, "Reset TC Offset") + 24; // not just "Reset": the event bar has one too
    double used = std::max(g.width(st->fMonoBig, land), g.width(st->fSmall, "Starts in REAPER at")) + 12;
    double bR = r - std::min(tw, used); // right next to the timecode
    button(st, g, bR - rw, mid - 13, bR, mid + 13, "Reset TC Offset", H_TC_RESET, 0, std::move(rTip));
    infoR = std::min(infoR, bR - rw - 16);
  }

  // Left: the AAF and what it is - it always fits (smaller type, fewer details); all of it is in the footer on hover.
  double x0 = wordR + 30, avail = infoR - x0;
  std::string name = baseName(s.aafPath);
  double projFps = 0, projSr = 0;
  bool fpsBad = fpsMismatch(st, &projFps), srBad = srMismatch(st, &projSr);
  int ok = 0, total = 0;
  mediaCount(st, &ok, &total);
  std::string media = ok == total
                          ? strprintf("%d / %d media found", ok, total)
                          : strprintf("%d of %d media missing \xe2\x80\x93 Locate\xe2\x80\xa6", total - ok, total);
  st->headTip = name + "  \xc2\xb7  " +
                (s.product.empty() ? std::string() : s.company + " " + s.product + " " + s.version + "  \xc2\xb7  ") +
                fpsText(s) + "  \xc2\xb7  " + strprintf("%g kHz / %d bit", s.sampleRate / 1000.0, s.bits) +
                "  \xc2\xb7  AAF starts " + formatTC(s.firstClip(), s.fps) + "  \xc2\xb7  " + media + "  \xc2\xb7  " +
                s.aafPath;

  const std::vector<int> shown = shownReels(st);
  const int nReels = (int)shown.size();
  const char *plusTip =
      "Add AAFs (reels) to this import, each at its own timecode. Tracks with the same name share one "
      "REAPER track. 1, 2, 3\xe2\x80\xa6 or Shift + \xe2\x86\x90 / \xe2\x86\x92 switch between them.";
  if (nReels > 1) {                  // one tab per AAF; the details below are the shown one's
    std::vector<std::string> labels; // the AAF names (as they are: different projects stay apart)
    std::vector<bool> over;
    for (int k = 0; k < nReels; k++) {
      Importer *ri;
      ImportOptions *ro;
      labels.push_back(reelAt(st, shown[(size_t)k], &ri, &ro) ? reelLabel(ri->session(), k)
                                                              : strprintf("AAF %d", k + 1));
      over.push_back(reelOverlaps(st, shown[(size_t)k]) >= 0);
    }
    const double plusW = 26, gap = 4, xW = 16;
    auto tabsW = [&](HFONT f, const std::vector<std::string> &l) {
      double w = plusW;
      for (int k = 0; k < nReels; k++)
        w += g.width(f, l[(size_t)k]) + 20 + (shown[(size_t)k] == st->reel ? xW : 0) + gap;
      return w;
    };

    // The whole names; if they don't fit, the part that tells them apart ("Show_Reel1" -> "Reel1");
    // still too long: each name shortened.
    HFONT tf = st->fBold;
    std::vector<std::string> numbered = reelNumberLabels(labels); // "Reel 1", "Reel 2": only if the names say so
    std::vector<std::string> use = numbered.empty() ? labels : numbered;

    // Room for "n tracks in all" and the same / own tracks switch, as wide as they are drawn.
    // Why (2026-12-01, 1.0.1, commit 9cff7c1): with several AAFs and a moved timecode the header got too full and the
    // count and the switch ran under the Reset TC Offset button. The count goes first because the Import button says it
    // too, then the switch gets its short name, then it drops.
    double room =
        avail - (g.width(st->fSmall, "888 tracks in all") + 8) - (g.width(st->fSmall, "same tracks") + 16 + 8) - 12;
    bool fit = false;
    std::vector<std::string> shortL = reelShortLabels(labels);
    for (int pass = 0; pass < 2 && !fit; pass++) {
      if (pass == 1) use = shortL;
      for (HFONT f : {st->fBold, st->fName, st->fTiny})
        if (tabsW(f, use) <= room) {
          tf = f;
          fit = true;
          break;
        }
    }
    if (!fit) { // many AAFs: equal tabs, names shortened (narrower until they fit), at last numbers
      tf = st->fTiny;
      std::vector<std::string> base = use;
      double each = std::max(24.0, (room - plusW - xW) / nReels - gap - 20); // the shown tab also has its x
      bool fits = false;
      for (; each >= 24 && !fits; each -= 4) {
        for (int k = 0; k < nReels; k++) {
          bool c2 = false;
          std::vector<std::string> fl = fitLines(g, tf, base[(size_t)k], each, 1, &c2);
          use[(size_t)k] = fl.empty() ? base[(size_t)k] : fl[0];
        }
        fits = tabsW(tf, use) <= room;
      }
      if (!fits) // the full names are in each tab's hint
        for (int k = 0; k < nReels; k++) use[(size_t)k] = std::to_string(k + 1);
    }

    // Still too many (a moved timecode takes room too): only the tabs around the shown one, with < > at the
    // edges that step to the previous / next AAF (like Shift + arrow). The count and the switch go first.
    // Why (2026-12-01, 1.0.1, commit 9cff7c1): when even the numbered tabs do not fit, only the tabs around the shown
    // AAF are drawn; a step turns orange when a hidden AAF overlaps.
    int lo = 0, hi = nReels - 1, cur = 0;
    for (int k = 0; k < nReels; k++)
      if (shown[(size_t)k] == st->reel) cur = k;
    const double arrW = 22;
    bool scroll = false;
    {
      double all = tabsW(tf, use);
      double tabsRoom = avail - 2; // the tabs may use the room of the count and the switch
      if (all > tabsRoom) {
        scroll = true;
        auto tabW = [&](int k) { return g.width(tf, use[(size_t)k]) + 20 + (k == cur ? xW : 0) + gap; };
        double w = plusW + 2 * (arrW + gap) + tabW(cur);
        lo = hi = cur;
        for (bool grew = true; grew;) {
          grew = false;
          if (hi + 1 < nReels && w + tabW(hi + 1) <= tabsRoom) {
            w += tabW(++hi);
            grew = true;
          }
          if (lo > 0 && w + tabW(lo - 1) <= tabsRoom) {
            w += tabW(--lo);
            grew = true;
          }
        }
      }
    }
    double x = x0;

    // A < or > step: warn color when an AAF hidden on that side lands on top of another one.
    auto stepArrow = [&](bool left) {
      int to = left ? cur - 1 : cur + 1;
      bool can = to >= 0 && to < nReels, warn = false;
      for (int k = left ? 0 : hi + 1; k < (left ? lo : nReels); k++) warn = warn || over[(size_t)k];
      g.rbox(x, mid - 22, x + arrW, mid, 8, warn ? kWarn : kLine, kFace);
      g.text(st->fBody, can ? (warn ? kWarn : kInk) : kLine, left ? "\xe2\x80\xb9" : "\xe2\x80\xba", x, mid - 23,
             x + arrW, mid - 1, DT_CENTER);
      if (can) {
        std::string stepTip = (left ? "Previous AAF: " : "Next AAF: ") + labels[(size_t)to] + " (Shift + " +
                              (left ? "\xe2\x86\x90" : "\xe2\x86\x92") + "). " + strprintf("%d AAFs in all.", nReels);
        addHit(st, x, mid - 22, x + arrW, mid, H_REEL, shown[(size_t)to], std::move(stepTip));
      }
      x += arrW + gap;
    };
    if (scroll) stepArrow(true);
    for (int k = lo; k <= hi; k++) {
      int i = shown[(size_t)k];
      bool on = i == st->reel;
      double w = g.width(tf, use[(size_t)k]) + 20 + (on ? xW : 0);
      COLORREF ink = over[(size_t)k] ? kWarn : (on ? kInk : kMute);
      if (on) g.rbox(x, mid - 22, x + w, mid, 8, over[(size_t)k] ? kWarn : kBlue, kBlueSoft);
      else g.rbox(x, mid - 22, x + w, mid, 8, kLine, kFace);
      g.text(tf, ink, use[(size_t)k], x + 10, mid - 22, x + w - (on ? xW : 0) - 6, mid, DT_LEFT);
      int ov = reelOverlaps(st, i);
      std::string ovName;
      for (int q = 0; q < nReels; q++)
        if (shown[(size_t)q] == ov) ovName = labels[(size_t)q];
      std::string tabTip =
          labels[(size_t)k] + (on ? "" : strprintf(": click to show it (key %d).", k + 1)) +
          (ov >= 0 ? " It lands on top of " + ovName + " in REAPER: change where it starts (top right)." : "");
      addHit(st, x, mid - 22, x + w - (on ? xW : 0), mid, H_REEL, i, std::move(tabTip));
      if (on) { // close the tab: this AAF is not imported
        g.text(st->fBody, kMute, "\xc3\x97", x + w - xW - 6, mid - 22, x + w - 4, mid, DT_CENTER);
        addHit(st, x + w - xW - 6, mid - 22, x + w, mid, H_REEL_REMOVE, i,
               "Close this tab: this AAF is not imported (the others are).");
      }
      x += w + gap;
    }
    if (scroll) stepArrow(false);
    g.rbox(x, mid - 21, x + plusW - 4, mid - 1, 10, kLine, kFace);
    g.text(st->fBody, kInk, "+", x, mid - 22, x + plusW - 4, mid - 1, DT_CENTER);
    addHit(st, x, mid - 22, x + plusW - 4, mid, H_REEL_ADD, 0, plusTip);
    x += plusW + 4;
    { // all AAFs together: how many REAPER tracks the import makes, and the same / own tracks switch.
      // When the header is full (a moved timecode adds its Reset button), the count goes first (the Import
      // button says it too), then the switch gets its short name; it never runs into what is right of it.
      std::string allTip;
      int all = totalTracks(st, &allTip);
      std::string al = strprintf("%d tracks in all", all);
      double aw = g.width(st->fSmall, al);
      const double xEnd = x0 + avail;
      const char *ml = st->opt->reelsShareTracks ? "same tracks" : "own tracks";
      double mw = g.width(st->fSmall, ml) + 16;
      if (x + aw + 4 + mw <= xEnd) {
        g.text(st->fSmall, kMute, al, x, mid - 22, x + aw + 2, mid, DT_LEFT);
        addHit(st, x, mid - 22, x + aw + 2, mid, H_NONE, 0, std::move(allTip));
        x += aw + 4;
      } else if (x + mw > xEnd) {
        ml = st->opt->reelsShareTracks ? "same" : "own";
        mw = g.width(st->fSmall, ml) + 16;
      }
      if (x + mw <= xEnd) { // same tracks for all AAFs, or each its own: click to switch
        g.rbox(x, mid - 20, x + mw, mid - 2, 9, kLine, kFace);
        g.text(st->fSmall, kInk, ml, x, mid - 20, x + mw, mid - 2, DT_CENTER);
        addHit(
            st, x, mid - 21, x + mw, mid - 1, H_REEL_MODE, 0,
            st->opt->reelsShareTracks
                ? "Same tracks: tracks with the same name share one REAPER track (each AAF's automation stays in its own time). Click: every AAF gets its own tracks."
                : "Own tracks: every AAF gets its own REAPER tracks (the reel in the name). Click: tracks with the same name share one track.");
        x += mw + 4;
      }
    }
  } else {
    // Name: the largest type that fits, else shortened (room for the + of the reels).
    const double plusW = 26;
    HFONT nf = st->fHead;
    for (HFONT f : {st->fHead, st->fBold, st->fName, st->fTiny, st->fMicro}) {
      nf = f;
      if (g.width(f, name) <= avail - plusW) break;
    }
    bool cut = false;
    std::vector<std::string> nl = fitLines(g, nf, name, avail - plusW, 1, &cut);
    std::string nameShown = nl.empty() ? name : nl[0];
    const double nmW = g.width(nf, nameShown) + 4;
    g.text(nf, kInk, nameShown, x0, mid - 20, x0 + nmW, mid + 1, DT_LEFT);
    addHit(st, x0, mid - 20, x0 + nmW, mid, H_NONE, 0, st->headTip);
    if (st->host && st->host->addReels) {
      double px = x0 + nmW + 4;
      g.rbox(px, mid - 19, px + 20, mid - 1, 9, kLine, kFace);
      g.text(st->fBody, kMute, "+", px, mid - 20, px + 20, mid - 1, DT_CENTER);
      addHit(st, px - 2, mid - 21, px + 22, mid + 1, H_REEL_ADD, 0, plusTip);
    }
  }

  // Details: drop the least important ones, then use smaller type, until the line fits.
  struct Seg {
    std::string t;
    COLORREF c;
    int hit;
    std::string tip; // empty: everything about the AAF
    int prio;        // dropped first: highest
  };
  const std::string fTip =
      strprintf("The REAPER project runs at %s fps, the AAF at %s.", fpsShort(projFps).c_str(), fpsText(s).c_str());
  const std::string sTip =
      strprintf("The REAPER project runs at %g kHz, the AAF at %g kHz.", projSr / 1000.0, s.sampleRate / 1000.0);
  std::vector<Seg> segs = {{s.product, kMute, H_NONE, "", 3},
                           {fpsText(s), fpsBad ? kWarn : kMute, fpsBad ? H_FPS_SHOW : H_NONE, fpsBad ? fTip : "", 0},
                           {strprintf("%g kHz", s.sampleRate / 1000.0), srBad ? kWarn : kMute,
                            srBad ? H_FPS_SHOW : H_NONE, srBad ? sTip : "", 0},
                           {strprintf("%d bit", s.bits), kMute, H_NONE, "", 2},
                           {media, ok == total ? theme().green : kRed, ok == total ? H_NONE : H_MISS_OPEN,
                            ok == total ? "Every audio file the AAF needs is there (embedded audio counts)."
                                        : "Show the missing files and locate them, one by one or by folder.",
                            0}};
  if (s.product.empty()) segs.erase(segs.begin());
  const std::string dot = "  \xc2\xb7  ";
  auto lineW = [&](HFONT f, int maxPrio) {
    double w = 0;
    bool first = true;
    for (auto &sg : segs)
      if (sg.prio <= maxPrio) {
        w += g.width(f, sg.t) + (first ? 0 : g.width(f, dot));
        first = false;
      }
    return w;
  };
  HFONT mf = st->fSmall;
  int maxPrio = 3;
  bool fits = false;
  for (HFONT f : {st->fSmall, st->fTiny})
    for (int p = 3; p >= 0 && !fits; p--)
      if (lineW(f, p) <= avail) {
        mf = f;
        maxPrio = p;
        fits = true;
      }
  if (!fits) {
    mf = st->fTiny;
    maxPrio = 0;
  }
  double y0 = mid + 2, y1 = mid + 19, x = x0;
  bool first = true;
  for (auto &sg : segs) {
    if (sg.prio > maxPrio) continue;
    if (!first) {
      g.text(mf, kMute, dot, x, y0, infoR, y1, DT_LEFT);
      x += g.width(mf, dot);
    }
    first = false;
    double w = g.width(mf, sg.t);
    g.text(mf, sg.c, sg.t, x, y0, infoR, y1, DT_LEFT);
    addHit(st, x, y0, std::min(infoR, x + w), y1, sg.hit, 0, sg.tip.empty() ? st->headTip : sg.tip);
    if (sg.hit == H_MISS_OPEN) st->missingX = x - 16;
    x += w;
  }
}

} // namespace olaaf
