// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The bar under the arrange window with the selected events and what can be done with them.

#include "event_bar.h"

#include <algorithm>
#include <cmath>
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

namespace {

const double kMid = (kEvT + kEvB) / 2; // the middle line of the bar

// Lays the bar's buttons out from right to left. right() is where the next one ends.
class ButtonRow {
public:
  ButtonRow(State *st, const Gfx &g) : st_(st), g_(g) {}
  double right() const { return right_; }

  // Leaves room.
  void skip(double width) { right_ -= width; }

  // Draws a button of a given width, then leaves `gap`.
  void add(double width, double gap, const std::string &label, int id, std::string tip, bool active = false) {
    button(st_, g_, right_ - width, kMid - 15, right_, kMid + 15, label, id, 0, std::move(tip), false, true, active);
    right_ -= width + gap;
  }

  // Draws a button as wide as its label.
  void addText(const char *label, int id, std::string tip, bool active = false) {
    add(g_.width(st_->fBody, label) + 26, 6, label, id, std::move(tip), active);
  }

private:
  State *st_;
  const Gfx &g_;
  double right_ = kR;
};

// Draws the buttons that act on the selected events, from right to left.
void selectionButtons(State *st, const Gfx &g, const std::vector<const Clip *> &clips, ButtonRow &row) {
  const bool anyIn = std::any_of(clips.begin(), clips.end(), [](const Clip *c) { return !c->excluded; });
  const bool allMuted = std::all_of(clips.begin(), clips.end(), [](const Clip *c) { return c->mute; });

  const double automationL = row.right() - 136;
  checkbox(st, g, automationL, kMid - 8, st->moveAutomation, H_EV_AUTOMATION, 0,
           "Volume and pan automation under a moved event goes with it to the new track.");
  g.text(st->fBody, kInk, "Automation along", automationL + 22, kEvT, row.right(), kEvB, DT_LEFT);
  row.skip(148);

  if (st->edited) row.add(70, 8, "Reset", H_EV_RESET, "Undo every remove, mute and move made here.");
  row.add(32, 4, "\xe2\x96\xbc", H_EV_DOWN,
          "One track down (arrow down). Below the last track a new track is added.");
  row.add(32, 8, "\xe2\x96\xb2", H_EV_UP, "One track up (arrow up).");
  if (anyIn)
    row.addText("Remove", H_EV_REMOVE,
                "Leaves the selected events out (Delete). They stay visible and can be restored.");
  else row.addText("Restore", H_EV_RESTORE, "Puts the selected events back into the import (Delete).");
  row.addText(allMuted ? "Unmute" : "Mute", H_EV_MUTE, "Imports the selected events as muted items (M).");

  // Swapping and the meter need a stereo event.
  bool anyStereo = false, allSwapped = true;
  for (const Clip *c : clips)
    if (clipIsStereo(st, *c)) {
      anyStereo = true;
      allSwapped = allSwapped && c->swapLR;
    }
  if (anyStereo) {
    row.addText("Swap L/R", H_EV_SWAP,
                allSwapped ? "Left and right are exchanged on import. Click to put them back."
                           : "Exchange left and right of the selected stereo events (on import and when listening).",
                allSwapped);
    row.addText("Meter", H_GONIO_TOGGLE,
                st->gonioOpen ? "Hide the stereo meter (G)."
                              : "Show the goniometer and correlation meter; Shift + Space plays the event (G).",
                st->gonioOpen);
  }

  if (st->host && st->host->playPreview) {
    const bool playing = st->playClip != 0;
    row.add(34, 14, playing ? "\xe2\x96\xa0" : "\xe2\x96\xb6", H_EV_PLAY,
            playing ? "Stop (Shift + Space)." : "Listen to this event (Shift + Space).", playing);
  }
}

// Describes one event: its track, position, length, gain and whether it is left out.
std::string eventDetails(const State *st, const Clip &c, int track) {
  const Session &s = st->imp->session();
  const double pos = c.pos + tcOffset(st);
  std::string details =
      strprintf("%s \xc2\xb7 %s \xc2\xb7 %s \xc2\xb7 %s%s%s", track >= 0 ? s.tracks[(size_t)track].name.c_str() : "-",
                formatTC(pos, s.fps).c_str(), formatTC(c.len, s.fps).c_str(), dbText(c.gain).c_str(),
                c.gainEnv.empty() ? "" : " + curve",
                c.excluded ? " \xc2\xb7 removed" : (c.mute ? " \xc2\xb7 muted" : ""));
  if (st->showSamples && s.sampleRate > 0)
    details += strprintf(" \xc2\xb7 %lld / %lld smp", (long long)std::llround(pos * s.sampleRate),
                         (long long)std::llround(c.len * s.sampleRate));
  return details;
}

// Draws the name of the selection over the whole room. A long one takes the second line too (the details then show in
// the footer on hover), otherwise the details sit on the second line.
void selectionText(State *st, const Gfx &g, const std::string &name, const std::string &details, double right) {
  const double l = kL, room = right - l;
  bool cut = false;
  const std::vector<std::string> lines = fitLines(g, st->fName, name, room, 2, &cut);
  g.text(st->fName, kInk, lines.empty() ? name : lines[0], l, kEvT + 3, right, kMid + 1, DT_LEFT);
  if (lines.size() < 2) {
    const std::vector<std::string> shown = fitLines(g, st->fMonoSmall, details, room, 1, &cut);
    g.text(st->fMonoSmall, kMute, shown.empty() ? details : shown[0], l, kMid + 1, right, kEvB - 3, DT_LEFT);
  } else {
    g.text(st->fName, kInk, lines[1], l, kMid, right, kEvB - 3, DT_LEFT);
  }
  addHit(st, l, kEvT, right, kEvB, H_NONE, 0, name + "   " + details);
}

} // namespace

// The bar under the arrange view: the selected events and what to do with them, or the help line.
void paintEventBar(State *st, const Gfx &g) {
  ButtonRow row(st, g);
  if (st->sel.empty()) {
    if (st->edited) row.add(96, 14, "Reset edits", H_EV_RESET, "Undo every remove, mute and move made here.");
    g.text(st->fBody, kMute, "No event selected. Click one to listen, mute, remove, move or swap it.", kL, kEvT,
           row.right(), kEvB, DT_LEFT);
    return;
  }

  std::vector<const Clip *> clips;
  std::set<int> tracks;
  for (int id : st->sel) {
    int track = -1;
    if (const Clip *c = st->imp->findClip(id, &track)) {
      clips.push_back(c);
      tracks.insert(track);
    }
  }
  selectionButtons(st, g, clips, row);

  std::string name, details;
  if (st->sel.size() == 1 && !clips.empty()) {
    name = clips[0]->name.empty() ? "(no name)" : clips[0]->name;
    details = eventDetails(st, *clips[0], *tracks.begin());
  } else {
    name = strprintf("%zu events on %zu track%s", st->sel.size(), tracks.size(), tracks.size() == 1 ? "" : "s");
  }
  selectionText(st, g, name, details, row.right() - 12);
}

} // namespace olaaf
