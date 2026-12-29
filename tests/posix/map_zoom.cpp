// Geometry used by the adventure-map renderer and pointer picking, without
// game files. Check against mathematical floor/ceil rather than a second
// implementation of the renderer.
#include "Game/mapzoom.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace {

void check(bool ok, const char* what, int zoom, int point)
{
    if (!ok) {
        std::fprintf(stderr, "%s at %d%%, position %d\n", what, zoom, point);
        std::exit(1);
    }
}

void checkAxis(const mapzoom::View& v, bool horizontal, int screenExtent)
{
    const int start = horizontal ? v.screenLeft : v.screenTop;
    const int sourceStart = horizontal ? v.left : v.top;
    const int sourceExtent = horizontal ? v.width : v.height;
    auto native = [&](int x) { return horizontal ? v.nativeX(x) : v.nativeY(x); };
    auto screen = [&](int x) { return horizontal ? v.screenX(x) : v.screenY(x); };

    check(sourceExtent == std::ceil(screenExtent * 100.0 / v.percent),
          "native bitmap extent", v.percent, screenExtent);
    check(native(start) == sourceStart, "first sample", v.percent, start);
    // No sample can touch or pass the exclusive edge of the native bitmap.
    for (int p = start; p < start + screenExtent; ++p) {
        const int sampled = native(p);
        check(sampled == sourceStart + std::floor((p - start) * 100.0 / v.percent),
              "pixel picking vs nearest-neighbor sample", v.percent, p);
        check(sampled >= sourceStart && sampled < sourceStart + sourceExtent,
              "bitmap bounds", v.percent, p);
        if (v.percent == 100)
            check(sampled == p, "identity at 100%", v.percent, p);
    }
    // Forward projection of a native boundary is the first output pixel
    // sampling on or beyond it, even where a zoom-out skips native pixels.
    for (int p = sourceStart - 64; p <= sourceStart + sourceExtent + 64; ++p) {
        const int projected = screen(p);
        check(projected == start + std::ceil((p - sourceStart) * v.percent / 100.0),
              "projected boundary", v.percent, p);
        if (projected >= start + 1 && projected < start + screenExtent)
            check(native(projected - 1) < p && native(projected) >= p,
                  "inverse boundary agreement", v.percent, p);
    }
    // Tiles can have negative local indices while the camera is offset or
    // zoomed out. Picking must agree with the rendered source pixel.
    for (int scroll = -16; scroll <= 16; ++scroll) {
        for (int p = start; p < start + screenExtent; ++p) {
            const int relative = native(p) - start - scroll;
            check(mapzoom::floorDiv(relative, 32) ==
                  std::floor(relative / 32.0), "negative tile picking", v.percent, p);
        }
    }
}


// A synthetic 16-bit native map and an 800x600 framebuffer with wide margins.
// Nonzero row offset and stride padding mean the same blit must respect both
// the map's virtual origin and the protected sidebar/HUD.
void checkBlit(const mapzoom::View& v, int margin, int width, int height)
{
    constexpr u16 sentinel = 0xffff;
    constexpr int mapTop = 8;
    const int sourceStride = v.width + 13;
    const int destinationStride = 800 + 2 * margin + 7;
    const int destinationHeight = 600;
    std::vector<u16> source(sourceStride * (v.height + mapTop), sentinel);
    std::vector<u16> destination(destinationStride * destinationHeight, sentinel);
    auto color = [](int x, int y) -> u16 {
        return static_cast<u16>((x * 127 + y * 103 + (x ^ y) * 3) & 0x7fff);
    };
    for (int y = 0; y < v.height; ++y)
        for (int x = 0; x < v.width; ++x)
            source[(y + mapTop) * sourceStride + x] = color(x, y);
    const auto original = source;

    mapzoom::blit(v, width, height,
        [&](int y) -> const u16* {
            check(y >= 0 && y < v.height, "source row bounds", v.percent, y);
            return source.data() + (y + mapTop) * sourceStride;
        },
        [&](int y) -> u16* {
            check(y >= 0 && y < height, "destination row bounds", v.percent, y);
            return destination.data() + (v.screenTop + y) * destinationStride
                + v.screenLeft + margin;
        });

    check(source == original, "source untouched", v.percent, margin);
    const int left = v.screenLeft + margin;
    const int right = left + width;
    for (int y = 0; y < destinationHeight; ++y) {
        for (int x = 0; x < destinationStride; ++x) {
            u16 expected = sentinel;
            if (x >= left && x < right && y >= v.screenTop && y < v.screenTop + height) {
                const int nx = v.nativeX(x - margin) - v.left;
                const int ny = v.nativeY(y) - v.top;
                expected = color(nx, ny);
            }
            check(destination[y * destinationStride + x] == expected,
                  "framebuffer sample or HUD/padding sentinel", v.percent,
                  y * destinationStride + x);
        }
    }
}

} // namespace

int main()
{
    for (int p = -8192; p <= 8192; ++p)
        for (int divisor : {1, 3, 32, 100})
            check(mapzoom::floorDiv(p, divisor) == std::floor(p / double(divisor)),
                  "signed floor division", divisor, p);

    // Standard 800x600 view, and wide/odd margins that exercise rounding
    // and negative screen coordinates.
    constexpr int levels[] = {50, 75, 100, 125, 150, 200};
    constexpr int margins[] = {0, 9, 31, 100, 173};
    for (int margin : margins) {
        const int left = 8 - margin;
        const int width = 592 + 2 * margin;
        constexpr int top = 8;
        constexpr int height = 544;
        for (int zoom : levels) {
            const mapzoom::View v(zoom, left, top, width, height);
            checkAxis(v, true, width);
            checkAxis(v, false, height);
            checkBlit(v, margin, width, height);
            // All source images are centered on the center of the original
            // viewport to within a pixel of integer rounding.
            check(std::abs((v.left * 2 + v.width) - (left * 2 + width)) <= 1,
                  "horizontal center", zoom, margin);
            check(std::abs((v.top * 2 + v.height) - (top * 2 + height)) <= 1,
                  "vertical center", zoom, margin);
        }
    }
    std::puts("Map zoom geometry passed");
}
