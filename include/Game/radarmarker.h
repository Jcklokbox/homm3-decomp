#ifndef HOMM3_RADARMARKER_H
#define HOMM3_RADARMARKER_H

#include "nativeskin.h"

namespace radarmarker {

using Rect = nativeskin::Rect;

// DEF crop metadata bounds the encoded storage, but may still include
// transparent padding. Recover only the visible outline, using the caller's
// native transparency semantics (not a guessed RGB background color).
template<class IsOpaque>
Rect trimTransparent(Rect source, IsOpaque opaque)
{
    if (!source.valid())
        return {0,0,0,0};
    i32 left = source.x, right = source.x + source.width;
    i32 top = source.y, bottom = source.y + source.height;
    auto rowHasArt = [&](i32 y) {
        for (i32 x = left; x < right; ++x)
            if (opaque(x,y)) return true;
        return false;
    };
    auto colHasArt = [&](i32 x) {
        for (i32 y = top; y < bottom; ++y)
            if (opaque(x,y)) return true;
        return false;
    };
    while (top < bottom && !rowHasArt(top)) ++top;
    if (top == bottom) return {0,0,0,0};
    while (top < bottom && !rowHasArt(bottom-1)) --bottom;
    while (left < right && !colHasArt(left)) ++left;
    while (left < right && !colHasArt(right-1)) --right;
    return {left,top,right-left,bottom-top};
}

// Common native marker rendering contract: a one-to-one source rectangle
// on the game's radar.def sprite, and its destination on the minimap.
// Cropping always shifts the source and destination by the same offset.
template<class Draw>
void clipPiece(Rect source, Rect target, Rect clip, Draw draw)
{
    if (!source.valid() || target.width != source.width || target.height != source.height || !clip.valid())
        return;
    const i64 x = target.x, y = target.y;
    const i64 left = std::max<i64>(x, clip.x);
    const i64 top = std::max<i64>(y, clip.y);
    const i64 right = std::min<i64>(x + target.width, static_cast<i64>(clip.x) + clip.width);
    const i64 bottom = std::min<i64>(y + target.height, static_cast<i64>(clip.y) + clip.height);
    if (left >= right || top >= bottom)
        return;
    const i32 width = static_cast<i32>(right-left), height = static_cast<i32>(bottom-top);
    draw(Rect{source.x + static_cast<i32>(left-x), source.y + static_cast<i32>(top-y), width,height},
         Rect{static_cast<i32>(left),static_cast<i32>(top),width,height});
}

// Preserve the original placement and clipping arithmetic at 100% and in
// View World, including the established wide-screen extension from the left
// half, repeated middle, and right half. These are layout policies only:
// every emitted piece uses the same source/target/clip contract as zoom.
// Do not change the old floating-point casts or preclip arithmetic here;
// the legacy marker must stay pixel-identical, even at a map boundary.
template<class Draw>
void forEachLegacyPiece(i32 originX, i32 originY, float scale, i32 spriteWidth,
                        i32 spriteHeight, Rect clip, i32 columns, i32 wideColumns,
                        bool wide, Draw draw)
{
    const i32 sourceX = originX < 0 ? originX * (-scale) : 0;
    const i32 sourceY = originY < 0 ? originY * (-scale) : 0;
    const i32 x = originX < 0 ? clip.x : originX * scale + clip.x;
    const i32 y = originY < 0 ? clip.y : originY * scale + clip.y;
    i32 w = spriteWidth - sourceX, h = spriteHeight - sourceY;
    if (x + spriteWidth > clip.x + clip.width)
        w -= x + spriteWidth - (clip.x + clip.width);
    if (y + spriteHeight > clip.y + clip.height)
        h -= y + spriteHeight - (clip.y + clip.height);
    w = std::max(0,w);
    h = std::max(0,h);
    if (!wide) {
        clipPiece({sourceX,sourceY,w,h}, {x,y,w,h}, clip, draw);
        return;
    }
    const i32 origin = clip.x + static_cast<i32>(originX * scale);
    const i32 half = static_cast<i32>(columns / 2 * scale);
    const i32 added = static_cast<i32>((wideColumns - columns) * scale);
    const i32 first = static_cast<i32>(scale) + 1;
    const i32 side = std::max(1, half - first);
    const i32 pieces = (added + side - 1) / side;
    for (i32 i = 0; i < pieces + 2; ++i) {
        i32 from = 0, to = origin, width = half;
        if (i > pieces) {
            from = half;
            to += half + added;
            width = spriteWidth - half;
        } else if (i > 0) {
            from = first;
            to += half + (i - 1) * side;
            width = std::min(side, added - (i - 1) * side);
        }
        clipPiece({from,sourceY,width,h}, {to,y,width,h}, clip, draw);
    }
}

// Zoom layout: resize the native transparent marker without resampling its
// outline or palette. The true rectangle can extend outside the minimap;
// clip each fitted sprite slice only after laying out the complete marker.
template<class Draw>
bool forEachPiece(Rect source, Rect target, Rect clip, i32 edge, Draw draw)
{
    if (!source.valid() || target.width <= 0 || target.height <= 0 || !clip.valid())
        return false;
    return nativeskin::forEachSlice(source, {0,0,target.width,target.height}, edge, edge,
        [&](Rect src, Rect local) {
            // Camera/map dimensions are bounded by the game's supported
            // maps. Keep the signed target until the shared clip step.
            const i64 x = static_cast<i64>(target.x) + local.x;
            const i64 y = static_cast<i64>(target.y) + local.y;
            if (x < std::numeric_limits<i32>::min() || x > std::numeric_limits<i32>::max()
             || y < std::numeric_limits<i32>::min() || y > std::numeric_limits<i32>::max())
                return;
            clipPiece(src, {static_cast<i32>(x),static_cast<i32>(y),local.width,local.height}, clip, draw);
        });
}

} // namespace radarmarker
#endif
