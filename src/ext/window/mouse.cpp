// OLAAF - AAF import for REAPER
// Copyright (C) 2026 dmajorsound. Licensed under the GNU GPL v2 or later.
//
// The mouse in the import window: pressing, dragging, releasing and the wheel.

#include "mouse.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

#include "../../core/util.h"
#include "clicks.h"
#include "edits.h"
#include "hit_test.h"
#include "layout.h"
#include "moves.h"
#include "rows.h"
#include "text_edit.h"
#include "view.h"

namespace olaaf {

// ---- Pressing ----

// Starts a drag from `p`. The window gets the mouse until the button is released, outside of it too.
static void startDrag(State *st, Drag kind, POINT p) {
  st->drag = kind;
  st->dragFromX = p.x;
  st->dragFromY = p.y;
  SetCapture(st->hwnd);
}

// A press on a scrollbar: the thumb can be dragged, and beside it the view goes on by a page.
static void pressVerticalBar(State *st, POINT p) {
  if (PtInRect(&st->vThumb, p)) {
    startDrag(st, Drag::VerticalScroll, p);
    st->dragValue = st->scrollRow;
  } else st->scrollRow += p.y < st->vThumb.top ? -kRows : kRows;
}
static void pressHorizontalBar(State *st, POINT p) {
  if (PtInRect(&st->hThumb, p)) {
    startDrag(st, Drag::HorizontalScroll, p);
    st->dragValue = st->viewStart;
  } else st->viewStart += (p.x < st->hThumb.left ? -0.9 : 0.9) * st->viewLen;
}

// A press on a track name. With a modifier key the release decides what is selected; a selected name can be dragged
// with the others into a folder; any other name is selected, and dragging on selects a range.
static void pressTrackName(State *st, POINT p, const Hit &name) {
  const int track = name.idx;
  st->nameRc = name.r;
  st->pressedTrack = track;
  if (shiftDown() || ctrlDown()) startDrag(st, Drag::NameClick, p);
  else if (st->selTracks.count(track)) startDrag(st, Drag::Tracks, p);
  else {
    st->pressedTrack = -1;
    st->selectOnlyTrack(track);
    st->anchorTrack = track;
    st->rangeFromRow = rowAtY(st, p.y);
    startDrag(st, Drag::NameRange, p);
  }
  st->dragMouseY = p.y;
  st->dropRow = -1;
}

// A press on an event. One that is not selected is selected, so it can be dragged right away. With Shift, or on a
// selected event, the release decides.
static void pressEvent(State *st, POINT p, int clipId) {
  if (!st->sel.count(clipId) && !shiftDown()) st->selectOnlyEvent(clipId);
  else st->pressedClip = clipId;
  int track = -1;
  st->imp->findClip(clipId, &track);
  st->dragFromPos = posOfTrack(st, track);
  st->dragRows = 0;
  startDrag(st, Drag::Events, p);
}

// A press on an empty lane: dragging a frame selects events, a click alone puts the playhead there.
static void pressEmptyLane(State *st, POINT p) {
  st->mqX0 = st->mqX1 = p.x;
  st->mqY0 = st->mqY1 = p.y;
  st->mqBase = shiftDown() ? st->sel : std::set<int>();
  startDrag(st, Drag::Marquee, p);
}

// The left button goes down (see mouse.h).
void mouseDown(State *st, POINT p) {
  if (st->reelAsk || st->embedAsk) { // a question waits for its answer; its buttons answer on release
    st->drag = Drag::None;
    return;
  }
  if (st->editing() && !PtInRect(&st->editRc, p)) endEdit(st, true); // clicking elsewhere applies what was typed
  if (!st->editing()) SetFocus(st->hwnd);                            // so the arrow keys reach the selected events
  st->dragMoved = false;
  st->pressedClip = 0;
  if (PtInRect(&st->vTrack, p) && (int)st->rows.size() > kRows) pressVerticalBar(st, p);
  else if (PtInRect(&st->hTrack, p)) pressHorizontalBar(st, p);
  else if (!st->popoverOpen()) {
    const Hit *hit = hitAt(st, p.x, p.y);
    const ClipHit *clip = clipAt(st, p.x, p.y);
    if (hit && hit->id == H_TRACK_NAME) pressTrackName(st, p, *hit);
    else if (clip) pressEvent(st, p, clip->id);
    else if (hit && hit->id == H_LANES) pressEmptyLane(st, p);
  }
  st->repaint();
}

// ---- Dragging ----

// Scrolls the tracks by one row while something is dragged over the upper or lower edge of the lanes.
static void scrollAtEdge(State *st, double layoutY) {
  if (layoutY < kLT + 4 && st->scrollRow > 0) st->scrollRow--;
  if (layoutY > kLB - 4 && st->scrollRow + kRows < (int)st->rows.size()) st->scrollRow++;
}

// Returns how far the value of a scrollbar has moved when its thumb was dragged by `pixels`: `range` is what it
// scrolls over, `trackLen` and `thumbLen` are its lengths in pixels.
static double scrolledBy(double pixels, double range, double trackLen, double thumbLen) {
  const double span = trackLen - thumbLen;
  return span > 0 && range > 0 ? pixels * range / span : 0;
}

// Dragging over names selects every track from the pressed one to here.
static void dragNameRange(State *st, POINT p) {
  const double y = st->layoutY(p.y);
  scrollAtEdge(st, y);
  int row = rowAtY(st, p.y);
  if (row < 0) row = y < kLT ? st->scrollRow : std::min((int)st->rows.size() - 1, st->scrollRow + kRows - 1);
  const int first = std::max(0, std::min(st->rangeFromRow, row)), last = std::max(st->rangeFromRow, row);
  st->selTracks.clear();
  for (int i = first; i <= last && i < (int)st->rows.size(); i++)
    if (st->rows[(size_t)i].kind == RowKind::Track) st->selTracks.insert(st->rows[(size_t)i].track);
}

// Dragging the selected tracks: finds the line they would be dropped at, and says which folder that is.
static void dragTracks(State *st, POINT p) {
  st->dragMouseY = p.y;
  st->dropRow = slotAtY(st, p.y);
  scrollAtEdge(st, st->layoutY(p.y));
  const std::string key = dropKey(st, st->dropRow);
  const Folder *f = key.empty() ? nullptr : st->imp->session().folder(key);
  st->tip = f ? "Release to put the selected tracks into " + f->name + "."
              : std::string("Release to put the selected tracks here, outside any folder.");
}

// Dragging the selected events up or down: finds the tracks they would land on, and says so when a spot is taken.
static void dragEvents(State *st, POINT p) {
  st->dragRows = std::max(posAtY(st, p.y), 0) - st->dragFromPos;
  std::string note;
  st->dragEff = freeDelta(st, st->dragRows, &note);
  st->dragBlocked = st->dragRows != 0 && st->dragEff == 0;
  const std::string past = " went to ";
  const size_t at = note.find(past);
  if (at != std::string::npos) note.replace(at, past.size(), " goes to "); // not dropped yet
  st->tip = !note.empty()
                ? note
                : "Release to move the selected events to this track. Below the last track a new one is added.";
}

// Dragging a frame: selects the events it touches, on top of the selection it started with.
static void dragMarquee(State *st, POINT p) {
  st->marquee = true;
  st->mqX1 = p.x;
  st->mqY1 = p.y;
  const RECT frame = {(LONG)std::min(st->mqX0, st->mqX1), (LONG)std::min(st->mqY0, st->mqY1),
                      (LONG)std::max(st->mqX0, st->mqX1), (LONG)std::max(st->mqY0, st->mqY1)};
  st->sel = st->mqBase;
  for (auto &clip : st->clipHits) {
    RECT common;
    if (IntersectRect(&common, &frame, &clip.r)) st->sel.insert(clip.id);
  }
}

// Without a drag: the hint for what is under the mouse, and the row whose track shows its tools.
static void hover(State *st, POINT p) {
  st->mouseLX = st->layoutX(p.x);
  st->mouseLY = st->layoutY(p.y);
  const Hit *hit = hitAt(st, p.x, p.y);
  const std::string tip = hit ? hit->tip : std::string();
  const bool onHeaders = st->mouseLX >= kL && st->mouseLX < kL + kHdr && !st->optsOpen;
  const int row = onHeaders ? rowAtY(st, p.y) : -1;
  if (tip == st->tip && row == st->hoverRow) return;
  st->tip = tip;
  st->hoverRow = row;
  st->repaint();
}

// The mouse moves (see mouse.h).
void mouseMove(State *st, POINT p) {
  const int dx = p.x - st->dragFromX, dy = p.y - st->dragFromY;

  // Only from here on the mouse has really moved; a small slip while clicking is still a click.
  const double slip = 5 * st->scale;
  if (st->drag == Drag::Marquee && std::abs(dx) + std::abs(dy) > slip) st->dragMoved = true;
  if ((st->drag == Drag::Tracks || st->drag == Drag::Events) && std::abs(dy) > std::lround(slip)) st->dragMoved = true;

  switch (st->drag) {
  case Drag::None:
  case Drag::NameClick: hover(st, p); return;
  case Drag::VerticalScroll:
    st->scrollRow = (int)std::lround(st->dragValue + scrolledBy(dy, (int)st->rows.size() - kRows,
                                                                st->vTrack.bottom - st->vTrack.top,
                                                                st->vThumb.bottom - st->vThumb.top));
    break;
  case Drag::HorizontalScroll:
    st->viewStart = st->dragValue + scrolledBy(dx, st->rangeB - st->rangeA - st->viewLen,
                                               st->hTrack.right - st->hTrack.left, st->hThumb.right - st->hThumb.left);
    break;
  case Drag::NameRange: dragNameRange(st, p); break;
  case Drag::Tracks:
    if (!st->dragMoved) return;
    dragTracks(st, p);
    break;
  case Drag::Events:
    if (!st->dragMoved) return;
    dragEvents(st, p);
    break;
  case Drag::Marquee:
    if (!st->dragMoved) return;
    dragMarquee(st, p);
    break;
  }
  st->repaint();
}

// ---- Releasing ----

// A click on a track name: selects it, with Shift everything from the last clicked track to this one (as shown), with
// Cmd / Ctrl adds it or takes it away.
static void clickName(State *st, int track) {
  if (shiftDown()) {
    const int to = posOfTrack(st, track);
    int from = posOfTrack(st, st->anchorTrack >= 0 ? st->anchorTrack : track);
    if (from < 0) from = to;
    st->selTracks.clear();
    for (int i = std::min(from, to); i <= std::max(from, to) && i < (int)st->order.size(); i++)
      st->selTracks.insert(st->order[(size_t)i]);
    return;
  }
  if (!ctrlDown()) st->selectOnlyTrack(track);
  else if (!st->selTracks.erase(track)) st->selTracks.insert(track);
  st->anchorTrack = track;
}

// True for the second of two quick clicks on the same track name (-1: not on a name), without a modifier key. Keeps
// this one for the next time.
static bool isDoubleClick(State *st, int track) {
  const unsigned now = GetTickCount();
  const bool twice =
      track >= 0 && track == st->lastNameTrack && now - st->lastNameClick < 450 && !shiftDown() && !ctrlDown();
  st->lastNameTrack = twice ? -1 : track;
  st->lastNameClick = now;
  return twice;
}

// The end of a press on a track name: a click selects, a double-click renames, and a drag moves the tracks (dragging
// over names has already selected them).
static void releaseName(State *st, POINT p, Drag drag, bool moved) {
  const Hit *hit = hitAt(st, p.x, p.y);
  const int track = hit && hit->id == H_TRACK_NAME ? hit->idx : -1;
  if (!moved && isDoubleClick(st, track)) {
    st->selectOnlyTrack(track);
    renameTrack(st, track, st->nameRc);
    st->pressedTrack = -1;
    return;
  }
  if (drag == Drag::Tracks && moved && st->dropRow >= 0) {
    pushUndo(st);
    dropTracks(st, st->dropRow);
  } else if (st->pressedTrack >= 0) clickName(st, st->pressedTrack);
  st->dropRow = -1;
  st->pressedTrack = -1;
  st->tip.clear();
}

// The end of a press on an event: moves the selected events to where they were dragged, or is a click.
static void releaseEvents(State *st, POINT p, bool moved) {
  if (moved && st->dragRows) {
    if (freeDelta(st, st->dragRows, nullptr)) pushUndo(st);
    st->tip.clear();
    moveSelectionBy(st, st->dragRows); // a taken spot: the next free track, the footer says so
  } else {
    if (st->pressedClip) handleClick(st, p.x, p.y, shiftDown());
    st->tip.clear();
  }
  st->dragRows = 0;
  st->dragBlocked = false;
}

// The left button goes up (see mouse.h).
void mouseUp(State *st, POINT p) {
  const Drag drag = st->drag;
  const bool moved = st->dragMoved;
  if (GetCapture() == st->hwnd) ReleaseCapture();
  st->drag = Drag::None;
  st->dragMoved = false;
  switch (drag) {
  case Drag::Tracks:
  case Drag::NameRange:
  case Drag::NameClick: releaseName(st, p, drag, moved); break;
  case Drag::Events: releaseEvents(st, p, moved); break;
  case Drag::Marquee:
    st->marquee = false;
    if (!moved) {
      handleClick(st, p.x, p.y, shiftDown());
      return;
    }
    break;
  case Drag::VerticalScroll:
  case Drag::HorizontalScroll: break;
  case Drag::None:
    if (!PtInRect(&st->vTrack, p) && !PtInRect(&st->hTrack, p)) {
      handleClick(st, p.x, p.y, shiftDown()); // repaints by itself, and may close the window
      return;
    }
  }
  st->repaint();
}

// ---- The wheel ----

// The wheel turns (see mouse.h).
void mouseWheel(State *st, int delta, POINT p) {
  const int up = delta > 0 ? 1 : -1;
  if (st->missingOpen) st->missScroll = std::max(0, st->missScroll - 3 * up); // the end is kept when painting
  else if (st->destTrack >= 0) st->destScroll = std::max(0, st->destScroll - up);
  else if (altDown()) zoomBy(st, delta > 0 ? 0.8 : 1.25, st->layoutX(p.x));
  else if (shiftDown()) st->viewStart -= st->viewLen * 0.1 * up;
  else st->scrollRow = std::max(0, st->scrollRow - up);
  st->repaint();
}

// The wheel is pushed sideways (see mouse.h).
void mouseWheelSideways(State *st, int delta) {
  st->viewStart += st->viewLen * 0.05 * (delta > 0 ? 1 : -1);
  st->repaint();
}

} // namespace olaaf
