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

// Resize the native transparent marker without resampling its outline or
// changing the game's palette. The marker's *true* rectangle is allowed to
// extend outside the minimap. Clip each sprite slice only after laying out
// the complete marker, so no artificial border appears at the clip edge
// and moving across it cannot reset the dash pattern.
template<class Draw>
bool forEachPiece(Rect source, Rect target, Rect clip, i32 edge, Draw draw)
{
    if (!source.valid() || target.width <= 0 || target.height <= 0 || !clip.valid())
        return false;
    return nativeskin::forEachSlice(source, {0,0,target.width,target.height}, edge, edge,
        [&](Rect src, Rect local) {
            const i64 x = static_cast<i64>(target.x) + local.x;
            const i64 y = static_cast<i64>(target.y) + local.y;
            const i64 left = std::max<i64>(x, clip.x);
            const i64 top = std::max<i64>(y, clip.y);
            const i64 right = std::min<i64>(x + local.width, static_cast<i64>(clip.x) + clip.width);
            const i64 bottom = std::min<i64>(y + local.height, static_cast<i64>(clip.y) + clip.height);
            if (left >= right || top >= bottom)
                return;
            const i32 width = static_cast<i32>(right-left), height = static_cast<i32>(bottom-top);
            draw(Rect{src.x + static_cast<i32>(left-x), src.y + static_cast<i32>(top-y), width,height},
                 Rect{static_cast<i32>(left),static_cast<i32>(top),width,height});
        });
}

} // namespace radarmarker
#endif
