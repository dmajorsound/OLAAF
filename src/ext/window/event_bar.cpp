// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The bar under the arrange window with the selected events and what can be done with them.

#include "event_bar.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../core/util.h"
#include "../dialog.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "session_info.h"
#include "state.h"
#include "stereo_meter.h"
#include "widgets.h"

namespace olaaf {

// The bar under the arrange view: the selected events and what to do with them, or the help line.
void paintEventBar(State *st, const Gfx &g) {
  Session &s = st->imp->session();
  double t = kEvT, b = kEvB, mid = (t + b) / 2;
  std::vector<int> ids(st->sel.begin(), st->sel.end());
  double right = kR;
  if (!ids.empty()) {
    bool anyIn = false, allMuted = true;
    for (int id : ids)
      if (Clip *k = st->imp->findClip(id)) {
        anyIn = anyIn || !k->excluded;
        allMuted = allMuted && k->mute;
      }
    double aw = 136;
    checkbox(st, g, right - aw, mid - 8, st->moveAutomation, H_EV_AUTOMATION, 0,
             "Volume and pan automation under a moved event goes with it to the new track.");
    g.text(st->fBody, kInk, "Automation along", right - aw + 22, t, right, b, DT_LEFT);
    right -= aw + 12;
    if (st->edited) {
      button(st, g, right - 70, mid - 15, right, mid + 15, "Reset", H_EV_RESET, 0,
             "Undo every remove, mute and move made here.");
      right -= 78;
    }
    button(st, g, right - 32, mid - 15, right, mid + 15, "\xe2\x96\xbc", H_EV_DOWN, 0,
           "One track down (arrow down). Below the last track a new track is added.");
    button(st, g, right - 68, mid - 15, right - 36, mid + 15, "\xe2\x96\xb2", H_EV_UP, 0, "One track up (arrow up).");
    right -= 76;
    const char *rl = anyIn ? "Remove" : "Restore";
    double rw = g.width(st->fBody, rl) + 26;
    button(st, g, right - rw, mid - 15, right, mid + 15, rl, anyIn ? H_EV_REMOVE : H_EV_RESTORE, 0,
           anyIn ? "Leaves the selected events out (Delete). They stay visible and can be restored."
                 : "Puts the selected events back into the import (Delete).");
    right -= rw + 6;
    const char *ml = allMuted ? "Unmute" : "Mute";
    double mw = g.width(st->fBody, ml) + 26;
    button(st, g, right - mw, mid - 15, right, mid + 15, ml, H_EV_MUTE, 0,
           "Imports the selected events as muted items (M).");
    right -= mw + 6;
    {
      bool any = false, all = true;
      for (int sid : ids)
        if (Clip *k = st->imp->findClip(sid))
          if (clipIsStereo(st, *k)) {
            any = true;
            all = all && k->swapLR;
          }
      if (any) {
        const char *sl = "Swap L/R";
        double sw = g.width(st->fBody, sl) + 26;
        button(st, g, right - sw, mid - 15, right, mid + 15, sl, H_EV_SWAP, 0,
               all ? "Left and right are exchanged on import. Click to put them back."
                   : "Exchange left and right of the selected stereo events (on import and when listening).",
               false, true, all);
        right -= sw + 6;
        const char *gl = "Meter";
        double gw = g.width(st->fBody, gl) + 26;
        button(st, g, right - gw, mid - 15, right, mid + 15, gl, H_GONIO_TOGGLE, 0,
               st->gonioOpen ? "Hide the stereo meter (G)."
                             : "Show the goniometer and correlation meter; Shift + Space plays the event (G).",
               false, true, st->gonioOpen);
        right -= gw + 6;
      }
    }
    if (st->host && st->host->playPreview) {
      bool pl = st->playClip != 0;
      button(st, g, right - 34, mid - 15, right, mid + 15, pl ? "\xe2\x96\xa0" : "\xe2\x96\xb6", H_EV_PLAY, 0,
             pl ? "Stop (Shift + Space)." : "Listen to this event (Shift + Space).", false, true, pl);
      right -= 48;
    }

  } else if (st->edited) {
    button(st, g, right - 96, mid - 15, right, mid + 15, "Reset edits", H_EV_RESET, 0,
           "Undo every remove, mute and move made here.");
    right -= 110;
  }
  double x = kL;
  if (ids.empty()) {
    g.text(st->fBody, kMute, "No event selected. Click one to listen, mute, remove, move or swap it.", x, t, right, b,
           DT_LEFT);
    return;
  }
  int ti = -1;
  Clip *c = st->imp->findClip(ids[0], &ti);
  std::string nm, det;
  if (c && ids.size() == 1) {
    nm = c->name.empty() ? "(no name)" : c->name;
    det = strprintf("%s \xc2\xb7 %s \xc2\xb7 %s \xc2\xb7 %s%s%s", ti >= 0 ? s.tracks[(size_t)ti].name.c_str() : "-",
                    formatTC(c->pos + tcOffset(st), s.fps).c_str(), formatTC(c->len, s.fps).c_str(),
                    dbText(c->gain).c_str(), c->gainEnv.empty() ? "" : " + curve",
                    c->excluded ? " \xc2\xb7 removed" : (c->mute ? " \xc2\xb7 muted" : ""));
    if (st->showSamples && s.sampleRate > 0)
      det += strprintf(" \xc2\xb7 %lld / %lld smp", (long long)std::llround((c->pos + tcOffset(st)) * s.sampleRate),
                       (long long)std::llround(c->len * s.sampleRate));
  } else {
    std::set<int> trs;
    for (int id : ids) {
      int k = -1;
      if (st->imp->findClip(id, &k)) trs.insert(k);
    }
    nm = strprintf("%zu events on %zu track%s", ids.size(), trs.size(), trs.size() == 1 ? "" : "s");
  }

  // The file name in regular type over the whole room; a long one takes the second line too (the details
  // then show in the footer on hover), otherwise the details sit on the second line.
  double room = right - 12 - x;
  bool cutN = false;
  std::vector<std::string> nl = fitLines(g, st->fName, nm, room, 2, &cutN);
  if (nl.empty()) nl.push_back(nm);
  if (nl.size() == 1) {
    g.text(st->fName, kInk, nl[0], x, t + 3, x + room, mid + 1, DT_LEFT);
    bool cutD = false;
    std::vector<std::string> dl = fitLines(g, st->fMonoSmall, det, room, 1, &cutD);
    g.text(st->fMonoSmall, kMute, dl.empty() ? det : dl[0], x, mid + 1, x + room, b - 3, DT_LEFT);
  } else {
    g.text(st->fName, kInk, nl[0], x, t + 3, x + room, mid + 1, DT_LEFT);
    g.text(st->fName, kInk, nl[1], x, mid, x + room, b - 3, DT_LEFT);
  }
  std::string evTip = nm + "   " + det;
  addHit(st, x, t, x + room, b, H_NONE, 0, std::move(evTip));
}

} // namespace olaaf
