#ifndef HOMM3_NATIVESKIN_H
#define HOMM3_NATIVESKIN_H

#include "fixed_ints.h"
#include <algorithm>
#include <limits>

namespace nativeskin {

// Half-open pixel rectangles. A fitted UI skin copies original pixels;
// it does not resample the native sprite or move its clickable rectangle.
struct Rect {
    i32 x, y, width, height;
    constexpr bool valid() const
    {
        return x >= 0 && y >= 0 && width > 0 && height > 0
            && x <= std::numeric_limits<i32>::max() - width
            && y <= std::numeric_limits<i32>::max() - height;
    }
};

// Use the genuine requested sprite frame when available, otherwise a known
// normal frame (or frame zero). No frames means nothing may be drawn.
constexpr i32 frameOrDefault(i32 requested, i32 normal, i32 frameCount)
{
    if (frameCount <= 0) return -1;
    if (requested >= 0 && requested < frameCount) return requested;
    if (normal >= 0 && normal < frameCount) return normal;
    return 0;
}

// Native caption box, inside the bevel. Pressed labels move one pixel
// wherever the inset actually leaves room for that offset.
constexpr Rect captionRect(Rect button, bool pressed,
                           i32 horizontalInset=5, i32 verticalInset=2)
{
    return {button.x + horizontalInset + (pressed && horizontalInset>=2 ? 1 : 0),
            button.y + verticalInset + (pressed && verticalInset>=2 ? 1 : 0),
            button.width - 2*horizontalInset, button.height - 2*verticalInset};
}

constexpr bool fitsCaption(i32 textWidth, i32 fontHeight, Rect rect)
{
    return rect.width > 0 && rect.height > 0 && textWidth >= 0
        && fontHeight > 0 && textWidth <= rect.width && fontHeight <= rect.height;
}

namespace detail {
struct Band {
    i32 source, sourceSize, destination, destinationSize;
};

// Outer borders retain the original outside edge even when the destination
// is too small to keep their original thickness. Leave at least one center
// sample in each source dimension to permit extension of any valid sprite.
inline void bands(i32 source, i32 sourceSize, i32 destination, i32 destinationSize,
                  i32 edge, Band (&result)[3])
{
    const i32 nativeEdge=std::min(edge,(sourceSize-1)/2);
    const i32 near=std::min(nativeEdge,destinationSize/2+destinationSize%2);
    const i32 far=std::min(nativeEdge,destinationSize-near);
    result[0]={source,near,destination,near};
    result[1]={source+nativeEdge,sourceSize-2*nativeEdge,
               destination+near,destinationSize-near-far};
    result[2]={source+sourceSize-far,far,destination+destinationSize-far,far};
}
} // namespace detail

// Nine-slice native skin: four corners are copied once, edge and center
// strips are repeated as needed. Each callback rectangle has equal source
// and destination dimensions; cropped final repetitions never escape either
// the original sprite crop or the intended destination box. At its original
// size the sprite is copied in a single operation, completely unchanged.
template<class Draw>
bool forEachSlice(Rect src, Rect dst, i32 edgeX, i32 edgeY, Draw draw)
{
    if (!src.valid() || !dst.valid() || edgeX < 0 || edgeY < 0)
        return false;
    if (src.width==dst.width && src.height==dst.height) {
        draw(src,dst);
        return true;
    }
    detail::Band x[3],y[3];
    detail::bands(src.x,src.width,dst.x,dst.width,edgeX,x);
    detail::bands(src.y,src.height,dst.y,dst.height,edgeY,y);
    for (const auto& by:y) {
        for (i32 row=0;row<by.destinationSize;) {
            const i32 rows=std::min(by.sourceSize,by.destinationSize-row);
            for (const auto& bx:x) {
                for (i32 column=0;column<bx.destinationSize;) {
                    const i32 columns=std::min(bx.sourceSize,bx.destinationSize-column);
                    draw(Rect{bx.source,by.source,columns,rows},
                         Rect{bx.destination+column,by.destination+row,columns,rows});
                    column+=columns;
                }
            }
            row+=rows;
        }
    }
    return true;
}

} // namespace nativeskin
#endif
