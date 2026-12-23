// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The questions and warnings the import window asks over the arrange window: unpack embedded audio, how reels share
// tracks, and the frame rate.

#include "questions.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "../../core/reels.h"
#include "../../core/util.h"
#include "../dialog.h"
#include "../theme.h"
#include "colors.h"
#include "gfx.h"
#include "layout.h"
#include "session_info.h"
#include "state.h"
#include "widgets.h"

namespace olaaf {

// A question the user answers before going on: a title, what was found, gray notes and two buttons (right-aligned on
// their own row; the suggested one is blue). The height follows the text.
struct AskButton {
  const char *label;
  int id;
  const char *tip;
  bool primary;
};
void paintAsk(State *st, const Gfx &g, const char *title, const std::string &finding,
              const std::vector<const char *> &noteTexts, int bgHit, const AskButton &left, const AskButton &right) {
  const double w = 540, pad = 24, tw = w - 2 * pad, btnW = 150, btnH = 32, btnGap = 10;
  bool cut = false;
  std::vector<std::string> body = fitLines(g, st->fBody, finding, tw, 3, &cut);
  std::vector<std::string> notes;
  for (const char *n : noteTexts)
    for (auto &ln : fitLines(g, st->fSmall, n, tw, 3, &cut)) notes.push_back(ln);
  const double titleH = 26, bodyLH = 21, noteLH = 18;
  double h = pad + titleH + 10 + body.size() * bodyLH + 10 + notes.size() * noteLH + 20 + btnH + pad;
  double cx = (kTlx + kTlr) / 2 - 40, cy = (kLT + kLB) / 2;
  double l = cx - w / 2, t = cy - h / 2;
  g.rfill(l - 1, t + 2, l + w + 3, t + h + 6, 14, mixColor(kFace, RGB(0, 0, 0), olaaf::darkTheme() ? 0.35 : 0.10));
  g.rbox(l, t, l + w, t + h, 14, kLine, kPop);
  addHit(st, l, t, l + w, t + h, bgHit, 0);
  double y = t + pad;
  g.text(st->fHead, kInk, title, l + pad, y, l + w - pad, y + titleH, DT_LEFT);
  y += titleH + 10;
  for (auto &ln : body) {
    g.text(st->fBody, kInk, ln, l + pad, y, l + w - pad, y + bodyLH, DT_LEFT);
    y += bodyLH;
  }
  y += 10;
  for (auto &ln : notes) {
    g.text(st->fSmall, kMute, ln, l + pad, y, l + w - pad, y + noteLH, DT_LEFT);
    y += noteLH;
  }
  double bb = t + h - pad, bt = bb - btnH, br = l + w - pad;
  button(st, g, br - btnW, bt, br, bb, right.label, right.id, 0, right.tip, right.primary);
  button(st, g, br - 2 * btnW - btnGap, bt, br - btnW - btnGap, bb, left.label, left.id, 0, left.tip, left.primary);
}

// Draws the question whether to unpack the AAF's audio now, with how many files and how much it is.
void paintEmbedAsk(State *st, const Gfx &g) {
  if (!st->embedAsk || st->reelAsk) return;
  uint64_t bytes = 0;
  int n = st->imp->embeddedCount(&bytes);
  std::string size = bytes >= (1ull << 30) ? strprintf("about %.1f GB", bytes / 1073741824.0)
                                           : strprintf("about %d MB", (int)std::max<uint64_t>(1, bytes >> 20));
  paintAsk(
      st, g, "Embedded audio",
      strprintf("This AAF carries its audio inside the file: %d file%s, %s.", n, n == 1 ? "" : "s", size.c_str()),
      {"Load waveforms: OLAAF unpacks the audio into a temporary folder first, so you see waveforms and can listen. "
       "This preview takes a little longer to get ready, more so for big AAFs.",
       "Items only: nothing is unpacked now. You see the events without waveforms; the audio is unpacked on import."},
      H_EMBED_BG,
      {"Load waveforms", H_EMBED_LOAD,
       "Unpack the audio now (in the background) for waveforms and listening. Takes a little longer.", true},
      {"Items only", H_EMBED_SKIP, "Show the events without waveforms. Nothing is unpacked until the import.", false});
}

// Several AAFs: do they look like one film? Then asks whether they share tracks.
void askAboutReels(State *st) {
  // One film (numbered reels, the same track layout)? Then ask: same tracks or their own?
  std::vector<Session> ss;
  std::vector<std::string> names;
  for (int i : shownReels(st)) {
    Importer *ri;
    ImportOptions *ro;
    if (!reelAt(st, i, &ri, &ro)) continue;
    ss.push_back(ri->session());
    names.push_back(reelLabel(ri->session(), i));
  }
  if (ss.size() >= 2) {
    std::vector<std::string> nl = reelNumberLabels(names);
    if (nl.empty()) nl = reelShortLabels(names);
    st->reelAskNames.clear();
    for (size_t k = 0; k < nl.size(); k++)
      st->reelAskNames += (k == 0 ? "" : k + 1 == nl.size() ? " and " : ", ") + nl[k];
    st->reelAskRelated = reelsBelongTogether(ss, &st->reelAskWhy);
    st->reelAsk = true;
  }
}

// The answer: the same tracks for all AAFs, or each its own. It is one setting for every tab.
void reelAnswer(State *st, bool share) {
  st->reelAsk = false;
  for (int i = 0; i < reelCount(st); i++) {
    Importer *ri;
    ImportOptions *ro;
    if (reelAt(st, i, &ri, &ro)) ro->reelsShareTracks = share;
  }
  st->opt->reelsShareTracks = share;
  st->tip = share ? "Same tracks: tracks with the same name share one REAPER track."
                  : "Own tracks: every AAF gets its own REAPER tracks.";
}

// Draws the question after adding AAFs: do they go onto the same tracks, or their own?
void paintReelAsk(State *st, const Gfx &g) {
  if (!st->reelAsk) return;
  bool rec = st->reelAskRelated; // the suggested answer is blue
  paintAsk(st, g, rec ? "Same film?" : "A different film?",
           rec ? st->reelAskNames + " look like parts of one film: " + st->reelAskWhy + "."
               : st->reelAskNames + " have different track layouts.",
           {"Same tracks: tracks with the same name share one REAPER track.",
            "Own tracks: every AAF keeps its own tracks. Automation never mixes either way.",
            "You can change it any time next to the tabs."},
           H_REEL_ASK_BG,
           {"Same tracks", H_REEL_SHARE,
            "Tracks with the same name share one REAPER track; each AAF's automation stays in its own time.", rec},
           {"Own tracks", H_REEL_OWN, "Every AAF gets its own REAPER tracks, with the reel in the name.", !rec});
}

// Draws the warning when the AAF's frame rate or sample rate differs from the REAPER project's, until it is closed.
void paintFpsWarning(State *st, const Gfx &g) {
  double proj = 0, projSr = 0;
  bool fps = fpsMismatch(st, &proj), sr = srMismatch(st, &projSr);
  if (st->fpsDismissed || (!fps && !sr)) return;
  Session &s = st->imp->session();

  // Height from the content: title, the mismatch lines, the notes, then the button on its own row.
  int bodyN = (fps ? 1 : 0) + (sr ? 1 : 0), noteN = (fps ? 1 : 0) + (sr ? 1 : 0) + 1;
  double w = 520, h = 18 + 26 + bodyN * 22 + 6 + noteN * 17 + 20 + 32 + 20;
  double cx = (kTlx + kTlr) / 2 - 40, cy = (kLT + kLB) / 2;
  double l = cx - w / 2, t = cy - h / 2;
  g.rfill(l - 1, t + 2, l + w + 3, t + h + 6, 14, mixColor(kFace, RGB(0, 0, 0), olaaf::darkTheme() ? 0.35 : 0.10));
  g.rbox(l, t, l + w, t + h, 14, kWarn, kPop);
  addHit(st, l, t, l + w, t + h, H_OPTS_BG, 0);
  double tx = l + 44, ty = t + 46; // the triangle
  g.poly({{tx, ty - 22}, {tx + 24, ty + 18}, {tx - 24, ty + 18}}, kWarn);
  g.fill(tx - 1.6, ty - 8, tx + 1.6, ty + 6, kPop);
  g.fill(tx - 1.6, ty + 9, tx + 1.6, ty + 12.5, kPop);
  const char *title = fps && sr ? "Frame rate and sample rate don't match"
                      : fps     ? "Frame rate mismatch"
                                : "Sample rate mismatch";
  g.text(st->fHead, kInk, title, l + 84, t + 18, l + w - 16, t + 44, DT_LEFT);
  double y = t + 48;
  if (fps) {
    g.text(st->fBody, kInk,
           strprintf("The AAF runs at %s, this REAPER project at %s fps.", fpsText(s).c_str(), fpsShort(proj).c_str()),
           l + 84, y, l + w - 16, y + 20, DT_LEFT);
    y += 22;
  }
  if (sr) {
    g.text(st->fBody, kInk,
           strprintf("The AAF is %g kHz, this REAPER project %g kHz.", s.sampleRate / 1000.0, projSr / 1000.0), l + 84,
           y, l + w - 16, y + 20, DT_LEFT);
    y += 22;
  }
  y += 6;
  if (fps) {
    g.text(st->fSmall, kMute, "Frame rate: timecode and frame edges won't line up.", l + 84, y, l + w - 16, y + 18,
           DT_LEFT);
    y += 17;
  }
  if (sr) {
    g.text(st->fSmall, kMute, "Sample rate: REAPER resamples on playback, which can cost quality.", l + 84, y,
           l + w - 16, y + 18, DT_LEFT);
    y += 17;
  }
  g.text(st->fSmall, kMute, "Set both in File \xe2\x80\xba Project settings, or export the AAF again.", l + 84, y,
         l + w - 16, y + 18, DT_LEFT);
  button(st, g, l + w - 144, t + h - 52, l + w - 24, t + h - 20, "Got it", H_FPS_OK, 0, "Hide this warning.", true);
}

} // namespace olaaf
