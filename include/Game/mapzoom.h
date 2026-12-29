#ifndef HOMM3_MAPZOOM_H
#define HOMM3_MAPZOOM_H

#include "fixed_ints.h"

#include <algorithm>
#include <vector>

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


enum class Filter { Nearest, Quality };

namespace detail {

// Keep 5:6:5 channels in disjoint 20-bit lanes. At our largest weight
// sum (10000), each channel sum is <= 630000, which fits in its lane.
inline u64 lanes(u16 pixel)
{
    return (static_cast<u64>(pixel >> 11) << 40)
         | (static_cast<u64>((pixel >> 5) & 63) << 20)
         | (pixel & 31);
}

template<i32 Weight>
inline u16 pixel(u64 accumulated)
{
    constexpr u64 mask = (u64{1} << 20) - 1;
    const u32 red = static_cast<u32>(((accumulated >> 40) + Weight / 2) / Weight);
    const u32 green = static_cast<u32>((((accumulated >> 20) & mask) + Weight / 2) / Weight);
    const u32 blue = static_cast<u32>(((accumulated & mask) + Weight / 2) / Weight);
    return static_cast<u16>((red << 11) | (green << 5) | blue);
}

// Each destination pixel covers 100 units, each source pixel covers percent
// units. Keep the exact overlap at both ends (the interior weight is percent).
struct Area {
    i32 first;
    i32 last;
    i32 firstWeight;
    i32 lastWeight;

    Area(i32 output, i32 percent) : first(output * 100 / percent),
        last(((output + 1) * 100 - 1) / percent),
        firstWeight(std::min(100, (first + 1) * percent - output * 100)),
        lastWeight((output + 1) * 100 - last * percent) {}

    i32 weight(i32 sample, i32 percent) const
    {
        return sample == first ? firstWeight : sample == last ? lastWeight : percent;
    }
};

// Exact overlap of one destination-pixel footprint with native square pixels.
// The supported 75%, 125% and 150% phases need no more than two native
// pixels on either axis. At 100% or higher this also holds for arbitrary
// positive zoom levels. Unlike center-based interpolation, a footprint
// wholly inside one native pixel preserves that exact palette color.
template<i32 Weight>
struct Coverage {
    i32 first;
    i32 last;
    i32 lastWeight;
    static constexpr i32 weight = Weight;
    static constexpr i32 unit = 100 / Weight;
    static_assert(100 % Weight == 0, "coverage weights must divide the pixel footprint");

    Coverage(i32 output, i32 percent)
        : first(output * 100 / percent),
          last(((output + 1) * 100 - 1) / percent),
          lastWeight(first == last ? 0 : ((output + 1) * 100 - last * percent) / unit) {}
};

template<i32 W, class SourceRow, class DestinationRow>
inline void blitCoverage(const View& view, i32 width, i32 height,
                         SourceRow sourceRow, DestinationRow destinationRow)
{
    std::vector<Coverage<W>> columns;
    columns.reserve(width);
    for (i32 x = 0; x < width; ++x)
        columns.emplace_back(x, view.percent);
    for (i32 y = 0; y < height; ++y) {
        const Coverage<W> rows(y, view.percent);
        const u16* first = sourceRow(rows.first);
        const u16* last = sourceRow(rows.last);
        u16* dst = destinationRow(y);
        const i32 wy = rows.lastWeight;
        for (i32 x = 0; x < width; ++x) {
            const Coverage<W>& cols = columns[x];
            const i32 wx = cols.lastWeight;
            if (wx == 0 && wy == 0) {
                dst[x] = first[cols.first];
            } else if (wy == 0) {
                dst[x] = pixel<W>(lanes(first[cols.first]) * (W - wx)
                                + lanes(first[cols.last]) * wx);
            } else if (wx == 0) {
                dst[x] = pixel<W>(lanes(first[cols.first]) * (W - wy)
                                + lanes(last[cols.first]) * wy);
            } else {
                const u64 top = lanes(first[cols.first]) * (W - wx)
                              + lanes(first[cols.last]) * wx;
                const u64 bottom = lanes(last[cols.first]) * (W - wx)
                                 + lanes(last[cols.last]) * wx;
                dst[x] = pixel<W * W>(top * (W - wy) + bottom * wy);
            }
        }
    }
}

} // namespace detail

// Row callbacks return the first visible pixel of the indicated row. This
// keeps row pitch and the virtual screen margins in the bitmap's own code,
// and leaves the HUD and any padding outside the viewport untouched.
// 100% is a bit-for-bit copy in both modes. The quality mode averages the
// RGB565 footprint on both sides of 100%. Unlike bilinear expansion this
// only mixes pixels when the destination footprint crosses a native edge;
// integral enlargement is exactly the original pixel art.
template<class SourceRow, class DestinationRow>
inline void blit(const View& view, i32 width, i32 height,
                 SourceRow sourceRow, DestinationRow destinationRow,
                 Filter filter = Filter::Quality)
{
    if (view.percent == 100 || filter == Filter::Nearest) {
        for (i32 y = 0; y < height; ++y) {
            const u16* src = sourceRow(view.nativeY(view.screenTop + y) - view.top);
            u16* dst = destinationRow(y);
            for (i32 x = 0; x < width; ++x)
                dst[x] = src[view.nativeX(view.screenLeft + x) - view.left];
        }
        return;
    }

    if (view.percent == 50) {
        // The common 2:1 reduction uses a uniform four-pixel footprint.
        // Same exact result as area integration, with no tap lookup.
        for (i32 y = 0; y < height; ++y) {
            const u16* top = sourceRow(y * 2);
            const u16* bottom = sourceRow(y * 2 + 1);
            u16* dst = destinationRow(y);
            for (i32 x = 0; x < width; ++x) {
                const i32 sx = x * 2;
                dst[x] = detail::pixel<4>(detail::lanes(top[sx])
                     + detail::lanes(top[sx + 1]) + detail::lanes(bottom[sx])
                     + detail::lanes(bottom[sx + 1]));
            }
        }
    } else if (view.percent == 200) {
        // Integral enlargement has no partial-pixel coverage at all. Keep
        // every native RGB565 color unchanged; the presentation filter can
        // then operate on the sharp picture, not preblurred interpolants.
        for (i32 y = 0; y < height; ++y) {
            const u16* src = sourceRow(y / 2);
            u16* dst = destinationRow(y);
            for (i32 x = 0; x + 1 < width; x += 2)
                dst[x] = dst[x + 1] = src[x / 2];
            if (width & 1)
                dst[width - 1] = src[(width - 1) / 2];
        }
    } else if (view.percent < 100 && view.percent != 75) {
        std::vector<detail::Area> columns;
        columns.reserve(width);
        for (i32 x = 0; x < width; ++x)
            columns.emplace_back(x, view.percent);
        std::vector<const u16*> sources;
        sources.reserve(101 / view.percent + 2);
        for (i32 y = 0; y < height; ++y) {
            const detail::Area rows(y, view.percent);
            // Area at the supported 50%-100% occupies at most three rows.
            // Cache them so the callback is not repeated for every pixel.
            sources.clear();
            for (i32 sy = rows.first; sy <= rows.last; ++sy)
                sources.push_back(sourceRow(sy));
            u16* dst = destinationRow(y);
            for (i32 x = 0; x < width; ++x) {
                const detail::Area& cols = columns[x];
                u64 total = 0;
                for (i32 sy = rows.first; sy <= rows.last; ++sy) {
                    const i32 wy = rows.weight(sy, view.percent);
                    const u16* src = sources[sy - rows.first];
                    for (i32 sx = cols.first; sx <= cols.last; ++sx)
                        total += detail::lanes(src[sx]) * (wy * cols.weight(sx, view.percent));
                }
                dst[x] = detail::pixel<10000>(total);
            }
        }
    } else if (view.percent % 25 == 0) {
        // All supported fractional zoom steps have exact quarter-pixel
        // coverage fractions, so bit shifts replace channel divisions.
        detail::blitCoverage<4>(view, width, height, sourceRow, destinationRow);
    } else {
        // Keep exact general coverage for any future enlargement steps.
        detail::blitCoverage<100>(view, width, height, sourceRow, destinationRow);
    }
}

} // namespace mapzoom
#endif
