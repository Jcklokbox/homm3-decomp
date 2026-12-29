// The maps that scroll by the pixel (mapscroll.h):
//
//     pointer at the edge --+
//     Ctrl and an arrow ----+--> glide --> settle on a square
//     stick, fingers -----------------------^
#include "mapscroll.h"
#include "mapmotion.h"
#include "mapdrag.h"
#include "Platform/Window.h"

#include "advmgr.h"
#include "adventuremapwindow.h"
#include "findpath.h"
#include "global.h"
#include "inputmgr.h"
#include "message.h"
#include "mousemgr.h"
#include "prefs.h"
#include "remote.h"
#include "viewwrld.h"
#include "window.h"
#include "winmgr.h"

#include <algorithm>
#include <cstdlib>

namespace {

bool isMap(const heroWindow* window)
{
    return gpAdvManager && window && window == gpAdvManager->advWindow;
}

// Input comes more often than pictures are shown. Keep an independent camera
// cadence, while the actual distance is integrated from elapsed game time.
u32 g_mapMoved = 0;
i32 g_handFramePhase = 0;
u32 g_handFramePeriod = 0;
const heroWindow* g_handWindow = nullptr;
i32 g_handZoom = 100;
i32 g_handRemainderX = 0;
i32 g_handRemainderY = 0;
// A zoom deliberately pins a world pixel under the pointer, even when normal
// scrolling settles at the nearest tile. The next actual scroll releases it.
bool g_mapZoomAnchor = false;
mapdrag::MapDragGesture g_mouseDrag;
message g_mousePress;
const heroWindow* g_mouseWindow = nullptr;
i32 g_mouseRemainderX = 0;
i32 g_mouseRemainderY = 0;
bool g_mousePopup = false;
bool g_mousePressDispatched = false;
bool g_mousePressSent = false;

bool dragAllowed(i32 x, i32 y)
{
    return bShowIt && !gbInViewWorld && !gbDrawingPuzzle && !gbAllBlack
        && gpWindowManager && gpWindowManager->CanZoomAdventureMapAt(x, y);
}

type_point pointedSquare()
{
    i32 x;
    i32 y;
    gpMouseManager->MouseCoords(x, y);
    return type_point(gpAdvManager->map_origin.x + gpAdvManager->ColumnAt(x),
                      gpAdvManager->map_origin.y + gpAdvManager->RowAt(y), gpAdvManager->map_origin.z);
}

// False when the map ends there.
bool moveMap(i32 dx, i32 dy)
{
    const platform::CameraFrameBatch picture;
    g_mapZoomAnchor = false;
    g_mapMoved = GameTime::Get();
    const type_point before = pointedSquare();
    const bool moved = gpAdvManager->ScrollByPixels(dx, dy);
    if (pointedSquare() != before)
        gpAdvManager->ForceNewHover();
    return moved;
}

bool moveWorld(TViewWorldWindow& world, i32 dx, i32 dy)
{
    const platform::CameraFrameBatch picture;
    g_mapMoved = GameTime::Get();
    return world.ScrollByPixels(dx, dy);
}

// The original's pace at the edge.
const i32 kEdgePeriod = 70;  // milliseconds
// Held keys repeat 30 times a second. A little slower, the map does not run
// out of steps between two of them.
const i32 kKeyPeriod = 35;
// The time for a whole square after a hand let go. The way is half a one at
// most.
const i32 kSettlePeriod = 200;
// A slow picture does not make the map jump further than this.
const i32 kLongestStep = 100;

// The map goes as far as the original's jumps, in a step for every picture:
//
//     original  |---------------|---------------|   a jump each period
//     here      |--|--|--|--|--|--|--|--|--|--|--|
struct Glide {
    // The squares of a step.
    i32 x = 0;
    i32 y = 0;
    // The time for one, 0 while there is none.
    i32 period = 0;
    u32 last = 0;
    // Parts of a pixel left over, in periods.
    i32 part = 0;
    // One presentation period and fractional millisecond phase. Neither
    // changes game-time velocity, even if a frame comes late.
    u32 framePeriod = 8000;
    i32 framePhase = 0;
    // Edge glides use screen-pixel velocity; keep the unspent native fraction.
    i32 remainderX = 0;
    i32 remainderY = 0;
};

bool sameWay(const Glide& glide, i32 x, i32 y)
{
    return glide.period && glide.x == x && glide.y == y;
}

Glide startGlide(i32 x, i32 y, i32 period)
{
    Glide made;
    made.x = x;
    made.y = y;
    made.period = period;
    made.last = GameTime::Get();
    made.framePeriod = platform::cameraFramePeriodUs();
    return made;
}

// The pixels that are due, for each square of a step.
i32 pixelsDue(Glide& glide)
{
    const u32 now = GameTime::Get();
    const i32 elapsed = GameTime::Elapsed(now, glide.last);
    if (!mapmotion::cameraFrameDue(elapsed, glide.framePeriod, glide.framePhase))
        return 0;
    glide.last = now;
    return mapmotion::pixelsDue(elapsed, ADV_TILE_SIZE, glide.period, glide.part, kLongestStep);
}

// A map that was scrolled goes on to a whole square, unless it may stay between
// two. After a hand that is the nearest one; after the edge or a key the next
// one ahead, at the same pace:
//
//     squares    |---------------|---------------|
//     hand       |<---- let go here
//     edge       |     left here ---->|
struct Settle {
    // Where the map was going, 0 for the nearest square.
    i32 headingX = 0;
    i32 headingY = 0;
    i32 period = kSettlePeriod;
    Glide glide;
};
Settle g_mapSettle;
Settle g_worldSettle;

Settle settleAfter(const Glide& glide)
{
    Settle made;
    made.headingX = glide.x;
    made.headingY = glide.y;
    made.period = glide.period / std::max(1, std::max(std::abs(glide.x), std::abs(glide.y)));
    return made;
}

// The way to the square along one axis. offset is how far the view stands
// before (> 0) or behind (< 0) its nearest square.
i32 wayToSquare(i32 offset, i32 square, i32 heading)
{
    if (heading > 0 && offset < 0)
        return offset + square;
    if (heading < 0 && offset > 0)
        return offset - square;
    return offset;
}

struct Way {
    i32 x = 0;
    i32 y = 0;
};

// The pixels to go now.
Way settleStep(Settle& settle, i32 offsetX, i32 offsetY, i32 square)
{
    if (StaysBetweenSquares())
        return {};
    if (!offsetX && !offsetY) {
        settle = Settle();
        return {};
    }
    if (!settle.glide.period)
        settle.glide = startGlide(0, 0, settle.period);
    const i32 due = pixelsDue(settle.glide);
    return { std::clamp(wayToSquare(offsetX, square, settle.headingX), -due, due),
             std::clamp(wayToSquare(offsetY, square, settle.headingY), -due, due) };
}

// --- The adventure map ------------------------------------------------------------

Glide g_edge;
// The map's loop has seen the pointer at the edge since the last picture.
bool g_atEdge = false;
bool g_edgeEnds = false;

Glide g_key;
// The pixels the keys still ask for, in each of their directions.
i32 g_keyWay = 0;

void glideMap(bool held)
{
    if (held) {
        // A real hand/stick owns the camera until it lets go. Do not add a
        // pending key step or an edge glide to the displacement it supplied.
        g_keyWay = 0;
        g_atEdge = false;
        g_edge = Glide();
        return;
    }
    if (g_keyWay > 0) {
        if (const i32 way = std::min(pixelsDue(g_key), g_keyWay)) {
            g_keyWay -= way;
            g_mapSettle = settleAfter(g_key);
            if (!moveMap(g_key.x * way, g_key.y * way))
                g_keyWay = 0;
        }
    } else if (g_atEdge) {
        g_atEdge = false;
        if (const i32 way = pixelsDue(g_edge)) {
            g_mapSettle = settleAfter(g_edge);
            const i32 zoom = gpAdvManager->MapZoomPercent();
            const i32 dx = mapmotion::apparentToNative(g_edge.x * way, zoom, g_edge.remainderX);
            const i32 dy = mapmotion::apparentToNative(g_edge.y * way, zoom, g_edge.remainderY);
            if (dx || dy)
                g_edgeEnds = !moveMap(dx, dy);
        }
    } else {
        g_edge = Glide();
        if (g_mapZoomAnchor)
            return;
        const Way way = settleStep(g_mapSettle, gpAdvManager->scrollX, gpAdvManager->scrollY, ADV_TILE_SIZE);
        if (way.x || way.y)
            moveMap(way.x, way.y);
    }
}

bool isScrollKey(const message& msg)
{
    if (msg.id != MESSAGE_KEY_DOWN || !(msg.qualifier & MESSAGE_MODIFIER_CONTROL_KEYS))
        return false;
    switch (msg.codeX) {
    case KEYCODE_UP:
    case KEYCODE_KP_9:
    case KEYCODE_RIGHT:
    case KEYCODE_KP_3:
    case KEYCODE_DOWN:
    case KEYCODE_KP_1:
    case KEYCODE_LEFT:
    case KEYCODE_KP_7:
        return true;
    }
    return false;
}

// What the keys still ask for is dropped when the game answers something else
// or opens a window.
void stopMap()
{
    g_keyWay = 0;
    g_atEdge = false;
    g_edge = Glide();
}

// --- The world view ---------------------------------------------------------------

// It scrolls at the edge of the screen like the adventure map, and also only
// once the pointer was there for a moment.
Glide g_worldEdge;
u32 g_awayFromEdge = 0;

void showScrollPointer(EMapDirection direction)
{
    if (direction != MAP_DIRECTION_NONE)
        gpMouseManager->SetPointer(direction + ADV_SCROLL_POINTER, mouseManager::ADVENTURE_SET);
    else if (gpMouseManager->GetFrame() >= ADV_SCROLL_POINTER
             && gpMouseManager->GetFrame() <= ADV_SCROLL_NORTHWEST)
        gpMouseManager->SetPointer(ADV_ARROW_POINTER, mouseManager::ADVENTURE_SET);
}

void glideWorld(TViewWorldWindow& world, bool rests, bool held)
{
    const EMapDirection direction = rests && !held ? gpAdvManager->PointerEdge() : MAP_DIRECTION_NONE;
    if (direction == MAP_DIRECTION_NONE) {
        g_worldEdge = Glide();
        g_awayFromEdge = GameTime::Get();
        showScrollPointer(MAP_DIRECTION_NONE);
        if (!rests || held)
            return;
        const Way way = settleStep(g_worldSettle, world.OffsetX(), world.OffsetY(), world.TileSize());
        if (way.x || way.y)
            moveWorld(world, way.x, way.y);
        return;
    }
    if (GameTime::ElapsedSince(g_awayFromEdge) < kEdgePeriod)
        return;
    const i32 squares = std::clamp<i32>(gConfig.WindowScrollSpeed, SCROLL_SPEED_SLOW, SCROLL_SPEED_FAST) + 1;
    const i32 x = normalDirTable[direction].m_x * squares;
    const i32 y = normalDirTable[direction].m_y * squares;
    if (!sameWay(g_worldEdge, x, y))
        g_worldEdge = startGlide(x, y, kEdgePeriod);
    if (const i32 way = pixelsDue(g_worldEdge)) {
        g_worldSettle = settleAfter(g_worldEdge);
        showScrollPointer(moveWorld(world, x * way, y * way) ? direction : MAP_DIRECTION_NONE);
    }
}

}

void HoldMapZoomAnchor()
{
    stopMap();
    g_mapSettle = Settle();
    g_handFramePhase = g_handRemainderX = g_handRemainderY = 0;
    g_handFramePeriod = 0;
    g_mapZoomAnchor = true;
}

bool MapDragOwnsCamera()
{
    return g_mouseDrag.pending() || g_mouseDrag.dragging();
}

void CancelMapDrag()
{
    if (MapDragOwnsCamera())
        g_mouseDrag.suppress();
    g_mouseWindow = nullptr;
    g_mouseRemainderX = g_mouseRemainderY = 0;
}

bool MapDragQuickViewEvent(const message& msg)
{
    if (!g_mousePopup)
        return false;
    if (!MapDragOwnsCamera())
        return true; // focus loss or another cancellation
    if (msg.id == MESSAGE_RIGHT_BUTTON_UP) {
        g_mouseDrag.reset();
        g_mouseWindow = nullptr;
        g_mousePopup = false;
        return true;
    }
    if (msg.id == MESSAGE_MOUSE_MOVE) {
        auto probe = g_mouseDrag;
        i32 dx, dy;
        if (probe.move(msg.mouseX, msg.mouseY, dx, dy)) {
            // Do not scroll while the map is asleep under QuickView. Return
            // the raw move to the executive after the popup has unwound.
            gpInputManager->ReturnEvent(msg);
            g_mousePopup = false;
            return true;
        }
    }
    return false;
}

void FinishMapDragQuickView()
{
    if (g_mousePopup) {
        g_mousePopup = false;
        CancelMapDrag();
    }
}

bool RouteMapDrag(message& msg)
{
    if (!ScrollsByPixel())
        return false;

    // A delayed press may have hit an invalid tile and opened no popup.
    // Keep the hand pending, but never dispatch that press a second time.
    g_mousePopup = false;
    if (g_mousePressDispatched) {
        g_mousePressDispatched = false;
        // The native popup hides the pointer and consumes its movement;
        // restore its hover tile before the next real action is handled.
        if (dragAllowed(g_mousePress.mouseX, g_mousePress.mouseY))
            gpAdvManager->ForceNewHover();
    }
    // Retain ownership from the initial press, even outside the viewport;
    // relinquish it if another window takes over or the player loses control.
    const bool context = g_mouseWindow && gpWindowManager
        && gpWindowManager->GetTopWindow() == g_mouseWindow
        && dragAllowed(g_mousePress.mouseX, g_mousePress.mouseY);
    if (MapDragOwnsCamera() && !context)
        CancelMapDrag();

    if (g_mouseDrag.suppressed()) {
        if (msg.id == MESSAGE_RIGHT_BUTTON_UP) {
            g_mouseDrag.reset();
            return true;
        }
        if (msg.id != MESSAGE_RIGHT_BUTTON_DOWN)
            return false;
        // A release could have occurred outside the window.
        g_mouseDrag.reset();
    }

    if (!MapDragOwnsCamera()) {
        if (msg.id != MESSAGE_RIGHT_BUTTON_DOWN || !dragAllowed(msg.mouseX, msg.mouseY))
            return false;
        g_mousePress = msg;
        g_mouseWindow = gpWindowManager->GetTopWindow();
        g_mouseDrag.begin(msg.mouseX, msg.mouseY, GameTime::Get());
        g_mousePressSent = false;
        g_mouseRemainderX = g_mouseRemainderY = 0;
        HoldMapZoomAnchor();
        return true;
    }

    if (msg.id == MESSAGE_MOUSE_MOVE || msg.id == MESSAGE_RIGHT_BUTTON_UP) {
        i32 dx = 0, dy = 0;
        if (g_mouseDrag.move(msg.mouseX, msg.mouseY, dx, dy)) {
            // SDL often reports several motions in one pump. Draw once per
            // same-direction run; keep reversals separate so movement away
            // from a clamped map boundary still takes effect immediately.
            if (msg.id == MESSAGE_MOUSE_MOVE) {
                for (;;) {
                    const message next = gpInputManager->PeekEvent();
                    if (next.id != MESSAGE_MOUSE_MOVE)
                        break;
                    auto probe = g_mouseDrag;
                    i32 moreX, moreY;
                    probe.move(next.mouseX, next.mouseY, moreX, moreY);
                    if (static_cast<i64>(dx) * moreX < 0 || static_cast<i64>(dy) * moreY < 0)
                        break;
                    gpInputManager->GetEvent();
                    g_mouseDrag = probe;
                    dx += moreX;
                    dy += moreY;
                }
            }
            const i32 zoom = gpAdvManager->MapZoomPercent();
            dx = mapmotion::apparentToNative(dx, zoom, g_mouseRemainderX);
            dy = mapmotion::apparentToNative(dy, zoom, g_mouseRemainderY);
            if (dx || dy) {
                moveMap(dx, dy);
                HoldMapZoomAnchor();
            }
            if (msg.id == MESSAGE_RIGHT_BUTTON_UP) {
                g_mouseDrag.reset();
                g_mouseWindow = nullptr;
                gpAdvManager->ForceNewHover();
            }
            return true;
        }
        if (msg.id == MESSAGE_MOUSE_MOVE)
            return true;
        if (g_mousePressSent) {
            g_mouseDrag.reset();
            g_mouseWindow = nullptr;
            gpAdvManager->ForceNewHover();
            return true;
        }
        // A short RMB click retains its original down/up pair. QuickView's
        // nested loop receives the release that was already queued by SDL.
        gpInputManager->ReturnEvent(msg);
    } else if (msg.id == MESSAGE_NONE) {
        if (g_mousePressSent || !g_mouseDrag.due(GameTime::Get()))
            return false;
        g_mousePopup = true;
    } else if (msg.id == MESSAGE_MOUSE_WHEEL) {
        // Avoid changing the transform in the middle of a held gesture.
        return true;
    } else {
        CancelMapDrag();
        gpAdvManager->ForceNewHover();
        return false;
    }

    // Existing border/widget dispatch and quick view, with the press tile,
    // never the location where a slight pointer tremor ended.
    msg = g_mousePress;
    if (!g_mousePopup) {
        g_mouseDrag.reset();
        g_mouseWindow = nullptr;
    }
    g_mousePressDispatched = true;
    g_mousePressSent = true;
    gpAdvManager->ProcessHover(msg.mouseX, msg.mouseY);
    return false;
}

i32 MapScrollStep(i32 square)
{
    return ScrollsByPixel() ? 1 : square;
}

bool ScrollMapWindow(heroWindow& window, i32 columns, i32 rows)
{
    TViewWorldWindow* world = dynamic_cast<TViewWorldWindow*>(&window);
    if (!world && !isMap(&window))
        return false;
    if (ScrollsByPixel()) {
        const i32 elapsed = GameTime::ElapsedSince(g_mapMoved);
        const i32 zoom = world ? 100 : gpAdvManager->MapZoomPercent();
        const bool contextChanged = &window != g_handWindow || zoom != g_handZoom;
        if (contextChanged) {
            g_handWindow = &window;
            g_handZoom = zoom;
            g_handRemainderX = g_handRemainderY = 0;
        }
        if (contextChanged || !g_handFramePeriod || elapsed > 250) {
            // Slow deliberate drags must retain their fractional native pixel,
            // even when the time between input reports exceeds this pause.
            g_handFramePeriod = platform::cameraFramePeriodUs();
            g_handFramePhase = 0;
        }
        if (!mapmotion::cameraFrameDue(elapsed, g_handFramePeriod, g_handFramePhase))
            return false;
    }
    if (world) {
        const i32 step = MapScrollStep(world->TileSize());
        g_worldSettle = Settle();
        moveWorld(*world, columns * step, rows * step);
    } else if (ScrollsByPixel()) {
        g_mapSettle = Settle();
        // The touch/drag/stick reports screen pixels. Convert once, after
        // coalescing inputs, so that the point being dragged follows the hand
        // at any zoom and subpixel fractions are not lost at 125/150/200%.
        const i32 dx = mapmotion::apparentToNative(columns, g_handZoom, g_handRemainderX);
        const i32 dy = mapmotion::apparentToNative(rows, g_handZoom, g_handRemainderY);
        if (dx || dy)
            moveMap(dx, dy);
        else
            g_mapMoved = GameTime::Get();
    } else {
        gpAdvManager->MoveMapOrigin(gpAdvManager->map_origin.x + columns, gpAdvManager->map_origin.y + rows);
        gpAdvManager->ForceNewHover();
    }
    return true;
}

bool ScrollMapAtEdge(const tilePoint& direction, i32 squares)
{
    const i32 x = direction.m_x * squares;
    const i32 y = direction.m_y * squares;
    if (!sameWay(g_edge, x, y)) {
        g_edge = startGlide(x, y, kEdgePeriod);
        g_edgeEnds = false;
    }
    g_atEdge = true;
    return !g_edgeEnds;
}

void ScrollMapByKey(const tilePoint& direction, i32 squares)
{
    const i32 x = direction.m_x * squares;
    const i32 y = direction.m_y * squares;
    if (g_keyWay == 0 || !sameWay(g_key, x, y)) {
        g_key = startGlide(x, y, kKeyPeriod);
        g_keyWay = 0;
    }
    // Two steps at most wait, so that the map stops soon after the key. Only
    // whole ones are added, so that it stops on a square.
    if (g_keyWay <= ADV_TILE_SIZE)
        g_keyWay += ADV_TILE_SIZE;
}

void MoveMapsOn(heroWindow* top, bool held)
{
    if (!ScrollsByPixel())
        return;
    const message next = gpInputManager->PeekEvent();
    const bool rests = next.id == MESSAGE_NONE || next.id == MESSAGE_MOUSE_MOVE;
    if (isMap(top) && (rests || (g_keyWay > 0 && (next.id == MESSAGE_KEY_UP || isScrollKey(next)))))
        glideMap(held);
    else
        stopMap();
    if (TViewWorldWindow* world = dynamic_cast<TViewWorldWindow*>(top))
        glideWorld(*world, rests, held);
}
