#ifndef HOMM3_MAPSCROLL_H
#define HOMM3_MAPSCROLL_H

#include "fixed_ints.h"

class heroWindow;
struct tilePoint;
struct message;

// How the adventure map and the world view scroll. As in Complete they jump by
// squares. In builds with HOMM3_SMOOTH_MAP they go by the pixel at the same
// pace, and come to rest on a whole square.
constexpr bool ScrollsByPixel() { return HOMM3_SMOOTH_MAP; }
// With HOMM3_FREE_MAP_SCROLL too, they stay where they stop, also between two
// squares.
constexpr bool StaysBetweenSquares() { return HOMM3_FREE_MAP_SCROLL; }

// A step of a hand that scrolls the maps, in pixels.
i32 MapScrollStep(i32 square);
// Cancel pending map glides; preserve an exact wheel-zoom anchor until the
// player scrolls again, also in the whole-square settling mode.
void HoldMapZoomAnchor();
// So many of these steps to the east and south. False where the maps have to
// wait for the display first, or window is neither of them.
bool ScrollMapWindow(heroWindow& window, i32 columns, i32 rows);

// The adventure map's own ways to scroll, by the pixel. A step is so many
// squares in its direction.
//
// The pointer is at the map's edge; to be told again in every loop. False
// when the map ends in that direction.
bool ScrollMapAtEdge(const tilePoint& direction, i32 squares);
// A key was pressed or repeats: one step more.
void ScrollMapByKey(const tilePoint& direction, i32 squares);

// Route a physical right-button gesture before window widgets can open their
// blocking quick-view popup. Returns true if this event is consumed.
bool RouteMapDrag(message& msg);
bool MapDragOwnsCamera();
void CancelMapDrag();
// Only a delayed map RMB press arms this quick-view handoff.
bool MapDragQuickViewEvent(const message& msg);
void FinishMapDragQuickView();

// Moves the map that is shown on. For every loop that takes messages. While
// held is true a hand scrolls, and the map neither moves by itself nor
// settles on a square.
void MoveMapsOn(heroWindow* top, bool held);

#endif
