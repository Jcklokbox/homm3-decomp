#ifndef HOMM3_MAPZOOM_H
#define HOMM3_MAPZOOM_H

#include "fixed_ints.h"

namespace mapzoom {

inline i32 floorDiv(i32 x, i32 divisor)
{
    return x >= 0 ? x / divisor : -((-x + divisor - 1) / divisor);
}

// The screen stays the same size. These are the corresponding dimensions and
// pixel coordinates of the native-resolution source picture. Sampling and
// picking use the same integer transform, including odd viewport widths.
struct View {
    i32 percent;
    i32 width;
    i32 height;
    i32 left;
    i32 top;
    i32 screenLeft;
    i32 screenTop;

    View(i32 zoom, i32 x, i32 y, i32 w, i32 h)
        : percent(zoom), width((w * 100 + zoom - 1) / zoom),
          height((h * 100 + zoom - 1) / zoom),
          left(x + (w - width) / 2), top(y + (h - height) / 2),
          screenLeft(x), screenTop(y) {}

    i32 nativeX(i32 x) const { return left + floorDiv((x - screenLeft) * 100, percent); }
    i32 nativeY(i32 y) const { return top + floorDiv((y - screenTop) * 100, percent); }
    // The first screen pixel sampling this native pixel or one after it.
    i32 screenX(i32 x) const { return screenLeft - floorDiv((left - x) * percent, 100); }
    i32 screenY(i32 y) const { return screenTop - floorDiv((top - y) * percent, 100); }
};


// Row callbacks return the first visible pixel of the indicated row. This
// keeps row pitch and the virtual screen margins in the bitmap's own code,
// and leaves the HUD and any padding outside the viewport untouched.
template<class SourceRow, class DestinationRow>
inline void blit(const View& view, i32 width, i32 height,
                 SourceRow sourceRow, DestinationRow destinationRow)
{
    for (i32 y = 0; y < height; ++y) {
        const u16* src = sourceRow(view.nativeY(view.screenTop + y) - view.top);
        u16* dst = destinationRow(y);
        for (i32 x = 0; x < width; ++x)
            dst[x] = src[view.nativeX(view.screenLeft + x) - view.left];
    }
}

} // namespace mapzoom
#endif
