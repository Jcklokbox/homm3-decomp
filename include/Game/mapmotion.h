#ifndef HOMM3_MAPMOTION_H
#define HOMM3_MAPMOTION_H

#include "fixed_ints.h"
#include <algorithm>
#include <cstdlib>

namespace mapmotion {

// Divide into tiles even when the origin lies outside the map.
inline i64 floorDiv(i64 value, i32 divisor)
{
    const i64 quotient = value / divisor;
    return quotient - (value % divisor < 0 ? 1 : 0);
}

// Elapsed time is measured by the caller's monotonic/wrap-safe clock.
// Preserve partial pixels across updates; cap exceptional stalls so the
// camera doesn't jump across the whole map after an application pause.
inline i32 pixelsDue(i32 elapsed, i32 tileSize, i32 period, i32& remainder,
                     i32 longestStep = 100)
{
    const i64 units = remainder + static_cast<i64>(tileSize)
        * std::clamp(elapsed, 0, longestStep);
    const i32 due = static_cast<i32>(units / period);
    remainder = static_cast<i32>(units % period);
    return due;
}

// Camera rendering is paced in integer milliseconds by the game clock,
// but the display period may be fractional. Carry the elapsed overshoot
// in microseconds across rendered frames, without multiple catch-up draws
// after a stall. The caller advances its timestamp only when due.
inline bool cameraFrameDue(i32 elapsedMs, u32 framePeriodUs, i32& phaseUs)
{
    if (elapsedMs < 0 || !framePeriodUs)
        return false;
    const i64 total = static_cast<i64>(elapsedMs) * 1000 + phaseUs;
    if (total < framePeriodUs)
        return false;
    phaseUs = static_cast<i32>(total % framePeriodUs);
    return true;
}

// Nearest square, with ties towards the increasing coordinates. Offsets
// have the legacy sign: world pixel = square * tileSize - offset.
inline void splitPixels(i32 pixel, i32 tileSize, i32& square, i32& offset)
{
    square = static_cast<i32>(floorDiv(static_cast<i64>(pixel) + tileSize / 2, tileSize));
    offset = static_cast<i32>(static_cast<i64>(square) * tileSize - pixel);
}

// A screen-space delta in native pixels, retaining subpixel motion across
// samples. Keep the signed accumulator in a canonical [0, zoom) residue so
// that an arbitrary reversal cancels exactly, even for negative movement.
inline i32 apparentToNative(i32 screenDelta, i32 zoomPercent, i32& remainder)
{
    const i64 units = static_cast<i64>(screenDelta) * 100 + remainder;
    const i64 whole = floorDiv(units, zoomPercent);
    remainder = static_cast<i32>(units - whole * zoomPercent);
    return static_cast<i32>(whole);
}

// The adventure camera may place the center on any tile of the world.
inline i32 clampCamera(i32 pixel, i32 centerTile, i32 mapTiles, i32 tileSize)
{
    return std::clamp(pixel, -centerTile * tileSize,
                      (mapTiles - 1 - centerTile) * tileSize);
}

// View World must keep the whole viewport within the world.
inline i32 clampWorldCamera(i32 pixel, i32 mapTiles, i32 visibleTiles, i32 tileSize)
{
    return std::clamp(pixel, 0, std::max(0, mapTiles - visibleTiles) * tileSize);
}

// Adjust the view's world origin to preserve the pixel under a zoom anchor.
inline i32 anchorCamera(i32 pixel, i32 oldNative, i32 newNative,
                        i32 centerTile, i32 mapTiles, i32 tileSize)
{
    return clampCamera(pixel + oldNative - newNative, centerTile, mapTiles, tileSize);
}

struct Rect {
    i32 left, top, right, bottom;
};

// Half-open native pixel rectangle to inclusive tile bounds. The row above
// can contribute a road shifted down by half a tile, so include that row.
inline Rect visibleTiles(Rect pixels, i32 originX, i32 originY,
                         i32 scrollX, i32 scrollY, i32 tileSize)
{
    if (pixels.left >= pixels.right || pixels.top >= pixels.bottom)
        return {0, 0, -1, -1};
    return {
        static_cast<i32>(floorDiv(static_cast<i64>(pixels.left) - originX - scrollX, tileSize)),
        static_cast<i32>(floorDiv(static_cast<i64>(pixels.top) - originY - scrollY, tileSize)) - 1,
        static_cast<i32>(floorDiv(static_cast<i64>(pixels.right) - 1 - originX - scrollX, tileSize)),
        static_cast<i32>(floorDiv(static_cast<i64>(pixels.bottom) - 1 - originY - scrollY, tileSize))
    };
}

// Reuse the unfiltered native picture when the camera moves, then redraw
// exactly the exposed vertical and horizontal strips. Source coordinates
// are relative to the cached picture; destinations retain the viewport's
// virtual coordinates. An empty overlap means redraw everything.
struct SlidePlan {
    i32 sourceX, sourceY, destX, destY, width, height;
    Rect vertical, horizontal;
};

inline SlidePlan slidePlan(Rect viewport, i32 dx, i32 dy)
{
    return {
        std::max(0, dx), std::max(0, dy),
        viewport.left + std::max(0, -dx), viewport.top + std::max(0, -dy),
        viewport.right - viewport.left - std::abs(dx),
        viewport.bottom - viewport.top - std::abs(dy),
        { dx > 0 ? viewport.right - dx : viewport.left, viewport.top,
          dx > 0 ? viewport.right : viewport.left - dx, viewport.bottom },
        { viewport.left, dy > 0 ? viewport.bottom - dy : viewport.top, viewport.right,
          dy > 0 ? viewport.bottom : viewport.top - dy }
    };
}

} // namespace mapmotion
#endif
