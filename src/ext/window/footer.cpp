// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The footer: the hint for what is under the mouse, the progress of background work and dmajorsound on the right.

#include "footer.h"

#include <algorithm>
#include <string>

#include "../../core/choices.h"
#include "../../core/util.h"
#include "../logo.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "session_info.h"
#include "state.h"
#include "update_note.h"
#include "widgets.h"

namespace olaaf {

// The footer: what the thing under the mouse does (or a general hint), dmajorsound on the right.
// Why (2026-11-22, commit ace196e; 2026-11-23, commit a67b82f): the footer is laid out like in every dmajorsound tool
// (version left, dmajorsound.com and the mark right), and the hints live in it instead of in pop-up bubbles.
void paintFooter(State *st, const Gfx &g) {
  double t = H - kFootH, b = H;
  g.fill(0, t, W, t + 1, kLine);
  drawDmajorLogo(g.dc, g.X(kR), g.Y((t + b) / 2), g.S(16), kMute, kMute, st->fSmall);
  std::string hint =
      !st->tip.empty()
          ? st->tip
          : "Hover over anything for a hint. Space plays from the playhead, Shift + Space the selected event, H "
            "shows all shortcuts.";
  double rr = paintUpdateNote(st, g, kR - 160, t, b); // a newer OLAAF, left of dmajorsound.com
  if (rr < kR - 160) rr -= 20;
  double hr = rr;

  // Every AAF (tab) can go back to how it came in: after the last import's choices, or after edits here.
  if ((st->choicesBack || st->edited || !st->undo.empty()) && !st->freshNow) {
    const char *ll = "Start fresh";
    double lw = g.width(st->fSmall, ll);
    double lr = rr;
    g.text(st->fSmall, kBlue, ll, lr - lw, t + 1, lr, b, DT_RIGHT);
    addHit(
        st, lr - lw - 4, t + 4, lr + 4, b - 4, H_FRESH, 0,
        reelCount(st) > 1
            ? "Only this tab: back to its AAF as it is, without the changes and the last import's choices (Cmd/Ctrl+Z brings them back)."
            : "Back to the AAF as it is, without the changes and the last import's choices (Cmd/Ctrl+Z brings them back).");
    hr = lr - lw - 20;
    if (st->tip.empty() && st->choicesBack)
      hint =
          "Your choices from the last import of this AAF are back: names, folders, colors, removed and moved events.";
  }
  bool taken = st->tip.find(" is taken by ") != std::string::npos && st->tip.find("nothing mov") != std::string::npos;
  if (!st->peaks.busy() && st->peaks.failed() > 0) { // some files found, but no waveform from them
    int nf = st->peaks.failed();
    std::string pl =
        strprintf("%d waveform%s couldn't be read \xc2\xb7 right-click an event for why", nf, nf == 1 ? "" : "s");
    double pw = g.width(st->fSmall, pl);
    g.text(st->fSmall, kWarn, pl, hr - pw, t + 1, hr, b, DT_RIGHT);
    hr -= pw + 20;
  }

  // Background work, with a small bar: unpacking the AAF's own audio, then reading the waveforms.
  auto progress = [&](const char *what, int dn, int tot) {
    std::string pl = strprintf("%s\xe2\x80\xa6 %d of %d", what, dn, tot);
    double pw = g.width(st->fSmall, pl), barW = 90, bx = hr - barW, cy = (t + b) / 2;
    g.rfill(bx, cy - 3, hr, cy + 3, 3, mixColor(kPanel, kInk, 0.12));
    g.rfill(bx, cy - 3, bx + std::max(6.0, barW * dn / tot), cy + 3, 3, kBlue);
    g.text(st->fSmall, kInk, pl, bx - 10 - pw, t + 1, bx - 8, b, DT_RIGHT);
    hr = bx - 24 - pw;
  };
  if (st->embedJob && !st->embedJob->media.empty()) {
    int tot = (int)st->embedJob->media.size();
    progress("Unpacking embedded audio", std::min(st->embedJob->done.load(), tot), tot);
  } else if (st->peaks.busy() && st->peaks.total() > 0)
    progress("Creating waveforms", std::min(st->peaks.done(), st->peaks.total()), st->peaks.total());
  g.text(st->fSmall, taken ? kRed : (st->tip.empty() ? kMute : kInk), hint, kL, t + 1, hr, b, DT_LEFT);
}

} // namespace olaaf
