// Data-free tests of the production camera coordinate and timing helpers.
#include "Game/mapmotion.h"
#include "Game/mapzoom.h"
#include "../../src/Platform/Window.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

void check(bool ok, const char* reason)
{
    if (!ok) {
        std::fprintf(stderr, "map motion: %s\n", reason);
        std::exit(1);
    }
}

void splits()
{
    for (const int tile : {7, 11, 16, 32}) {
        for (int px = -6000; px <= 6000; ++px) {
            int square, offset;
            mapmotion::splitPixels(px, tile, square, offset);
            check(square * tile - offset == px, "split reconstructs original pixel");
            check(square == std::floor((px + tile / 2) / double(tile)),
                  "nearest square, negative coordinates and ties");
            check(std::abs(offset) <= tile / 2, "offset within half of tile");
        }
    }
}

// Simulate a caller that only draws once per >=8 ms, as the real scroll
// update does. Include a final sample at a shared stop time.
int trajectory(const std::vector<int>& cadence, int total, int period, int tile,
               u32 epoch = 0)
{
    int position = 0, remainder = 0;
    u32 now = epoch, previous = epoch;
    int clock = 0, index = 0;
    while (clock < total) {
        const int dt = std::min(cadence[index++ % cadence.size()], total - clock);
        clock += dt;
        now += dt; // deliberate unsigned wrap
        const auto elapsed = static_cast<i32>(now - previous);
        if (elapsed < 8 && clock != total)
            continue;
        previous = now;
        const int due = mapmotion::pixelsDue(elapsed, tile, period, remainder);
        check(due >= 0 && due <= (elapsed * tile + period - 1) / period,
              "frame step not greater than elapsed movement plus one pixel");
        position += due;
        check(position == clock * tile / period, "continuous elapsed-time trajectory");
        check(remainder >= 0 && remainder < period, "fractional motion remainder");
    }
    return position;
}

void timing()
{
    const std::vector<std::vector<int>> cadences = {
        {8}, {16, 17}, {33, 34}, {4}, {5, 11, 22, 13, 2}, {7}, {50, 16, 8}
    };
    for (const int period : {35, 70, 200}) {
        for (const int tile : {7, 11, 16, 32}) {
            for (const auto& cadence : cadences) {
                constexpr int total = 2100;
                const int target = total * tile / period;
                check(trajectory(cadence, total, period, tile) == target,
                      "same travel at different display rates");
                check(trajectory(cadence, total, period, tile, 0xfffffff0u) == target,
                      "same travel across clock wrap");
            }
        }
    }
    int remainder = 0;
    const int first = mapmotion::pixelsDue(1000, 32, 70, remainder);
    check(first == 100 * 32 / 70, "long stall limited to 100 ms");
    check(remainder == 100 * 32 % 70, "bounded stall remainder");
    check(mapmotion::pixelsDue(0, 32, 70, remainder) == 0, "no time, no movement");
}

void framePacing()
{
    // Fast panels use an integral divisor of their refresh, avoiding a
    // slow beat against an unrelated arbitrary camera cap.
    constexpr std::array<std::array<double,2>, 8> rates = {{
        {{50.0,50.0}}, {{59.94,59.94}}, {{60.0,60.0}}, {{90.0,90.0}},
        {{120.0,120.0}}, {{144.0,72.0}}, {{165.0,82.5}}, {{240.0,120.0}}
    }};
    for (const auto& rate : rates) {
        const double hz = rate[1];
        const auto period = platform::window::cameraPeriodForRefresh(rate[0]);
        check(std::abs(period - 1'000'000.0 / hz) <= 0.5, "rounded display period");
        int phase = 0, previous = 0, frames = 0, position = 0, remainder = 0;
        constexpr int duration = 120'000;
        for (int now = 1; now <= duration; ++now) {
            const int elapsed = now - previous;
            const int oldPhase = phase;
            if (!mapmotion::cameraFrameDue(elapsed, period, phase)) {
                check(phase == oldPhase, "not-due poll preserves phase");
                continue;
            }
            check(elapsed == int(period / 1000) || elapsed == int((period + 999) / 1000),
                  "regular polls produce alternating adjacent periods, not beat drift");
            previous = now;
            ++frames;
            position += mapmotion::pixelsDue(elapsed, 32, 70, remainder);
            check(position == now * 32 / 70, "camera speed independent of refresh cadence");
            check(phase >= 0 && phase < int(period), "bounded refresh phase");
        }
        check(frames == static_cast<int>(static_cast<i64>(duration) * 1000 / period),
              "no integer-ms phase drift over two minutes");
        check(std::abs(frames - duration * hz / 1000.0) < 1.5,
              "no accumulated period rounding drift over two minutes");
        // Irregular polling and a long stall may skip presentation frames,
        // but no catch-up burst. Motion remains elapsed-time based (except
        // the separately bounded 100ms stall safety).
        int now = 0;
        previous = phase = frames = position = remainder = 0;
        constexpr std::array<int, 9> delays = {1, 3, 7, 12, 17, 25, 2, 13, 20};
        for (int i = 0; i < 5000; ++i) {
            now += delays[i % delays.size()];
            const int elapsed = now - previous;
            if (!mapmotion::cameraFrameDue(elapsed, period, phase))
                continue;
            previous = now;
            ++frames;
            position += mapmotion::pixelsDue(elapsed, 32, 70, remainder);
            check(position == now * 32 / 70, "irregular arrival preserves elapsed travel");
            const int currentPhase = phase;
            check(!mapmotion::cameraFrameDue(0, period, phase) && phase == currentPhase,
                  "no repeated draws in same clock tick");
        }
        check(frames > 0, "variable interval produced frames");
        check(mapmotion::cameraFrameDue(1000, period, phase), "long stall yields one frame");
        check(!mapmotion::cameraFrameDue(0, period, phase), "stall causes no catch-up burst");
        const int stalledPhase = phase;
        check(!mapmotion::cameraFrameDue(-10, period, phase) && phase == stalledPhase,
              "negative elapsed ignored safely");
    }
    int phase = 123;
    check(!mapmotion::cameraFrameDue(10, 0, phase) && phase == 123, "invalid refresh hint ignored");
}

void cameraBounds()
{
    for (const int map : {36, 72, 108, 144}) {
        for (const int center : {8, 9, 13, 17}) {
            const int lo = -center * 32;
            const int hi = (map - 1 - center) * 32;
            int px = 0;
            for (int i = 0; i < 2000; ++i)
                px = mapmotion::clampCamera(px - 7, center, map, 32);
            check(px == lo, "adventure camera reaches exact northwest bound");
            for (int i = 0; i < 2000; ++i)
                px = mapmotion::clampCamera(px + 7, center, map, 32);
            check(px == hi, "adventure camera reaches exact southeast bound");
            check(hi - lo == (map - 1) * 32, "center can visit every adventure tile");
        }
        for (const int scale : {7, 11, 16}) {
            for (const int viewport : {592, 608, 808, 1001}) {
                const int visible = std::min(map, viewport / scale);
                const int end = (map - visible) * scale;
                int px = 0;
                for (int i = 0; i < 2000; ++i)
                    px = mapmotion::clampWorldCamera(px + 9, map, visible, scale);
                check(px == end, "world view reaches exact southeast bound");
                for (int i = 0; i < 2000; ++i)
                    px = mapmotion::clampWorldCamera(px - 9, map, visible, scale);
                check(px == 0, "world view reaches exact northwest bound");
            }
        }
    }
}

void apparentMotion()
{
    for (const int zoom : {50, 75, 100, 125, 150, 200}) {
        int remainder = 0, native = 0, apparent = 0;
        // Tiny, mixed-sign deltas and exact reversals, including the case
        // where truncation towards zero leaves the camera one pixel away.
        const std::array<int, 12> moves = {1, 1, -1, 2, -2, -7, 7, 19, -8, 63, -50, 8};
        for (const int delta : moves) {
            apparent += delta;
            native += mapmotion::apparentToNative(delta, zoom, remainder);
            check(static_cast<long long>(native) * zoom + remainder ==
                  static_cast<long long>(apparent) * 100, "screen/native fixed-point conservation");
            check(remainder >= 0 && remainder < zoom, "canonical subpixel residue");
            check(std::abs(native * zoom / 100.0 - apparent) < zoom / 100.0 + 1e-9,
                  "apparent panning error below one native pixel");
        }
        for (auto it = moves.rbegin(); it != moves.rend(); ++it)
            native += mapmotion::apparentToNative(-*it, zoom, remainder);
        check(native == 0 && remainder == 0, "reversing motion restores position");
        for (int i = 0; i < 1000; ++i)
            native += mapmotion::apparentToNative(1, zoom, remainder);
        check(native == 100000 / zoom, "one-pixel drags accumulate without loss");
    }
}

void zoomAnchorAndVisibleTiles()
{
    constexpr int tile = 32, map = 144, h = 544, top = 8;
    constexpr std::array<int, 6> zooms = {50, 75, 100, 125, 150, 200};
    for (const int margin : {0, 9, 31, 100, 173}) {
        const int left = 8 - margin, w = 592 + margin * 2;
        const int extra = std::max(0, (margin - 8 + 31) / 32);
        const int originX = -extra * tile;
        const int center = 9 + extra;
        for (const int z : zooms) {
            const mapzoom::View old(z, left, top, w, h);
            for (const int nz : zooms) {
                const mapzoom::View next(nz, left, top, w, h);
                for (const int p : {left, left + 1, left + w / 2, left + w - 2, left + w - 1}) {
                    constexpr int oldOrigin = 32 * 55 + 13;
                    const int shifted = mapmotion::anchorCamera(oldOrigin, old.nativeX(p),
                                                                next.nativeX(p), center, map, tile);
                    check(shifted + next.nativeX(p) == oldOrigin + old.nativeX(p),
                          "horizontal mouse anchor across zoom levels");
                    const int edge = -center * tile;
                    const int clamped = mapmotion::anchorCamera(edge, old.nativeX(p), next.nativeX(p),
                                                                center, map, tile);
                    check(clamped >= edge && clamped <= (map - 1 - center) * tile,
                          "wheel anchor obeys bounds");
                    check(clamped == std::max(edge, std::min((map - 1 - center) * tile,
                                 edge + old.nativeX(p) - next.nativeX(p))),
                          "anchor only moves when clamped");
                }
                for (const int p : {top, top + 1, top + h / 2, top + h - 1}) {
                    const int shifted = mapmotion::anchorCamera(777, old.nativeY(p),
                                                                next.nativeY(p), 8, map, tile);
                    check(shifted + next.nativeY(p) == 777 + old.nativeY(p),
                          "vertical mouse anchor across zoom levels");
                }
            }
            // Brute-force intersect every candidate tile with the native
            // picture. Extra road row included, no negative-index truncation.
            const mapmotion::Rect pixels = {old.left, old.top, old.left + old.width,
                                            old.top + old.height};
            for (const int scroll : {-16, -1, 0, 1, 16}) {
                const auto rect = mapmotion::visibleTiles(pixels, originX, top,
                                                         scroll, -scroll, tile);
                for (int x = rect.left - 2; x <= rect.right + 2; ++x) {
                    const int start = originX + scroll + x * tile;
                    const bool intersects = start < pixels.right && start + tile > pixels.left;
                    check(intersects == (x >= rect.left && x <= rect.right),
                          "horizontal bounds include every and only visible tile");
                }
                for (int y = rect.top - 2; y <= rect.bottom + 2; ++y) {
                    const int start = top - scroll + y * tile;
                    const bool intersects = start < pixels.bottom && start + tile > pixels.top;
                    check(intersects == (y > rect.top && y <= rect.bottom),
                          "vertical bounds include all visible tiles plus one road row");
                }
            }
        }
    }
}

// A deliberately independent, procedural tile renderer for the cache test.
// Ground is textured, a road may lie half a square below its owner tile,
// and fog is applied last. It cannot validate proprietary sprite blitters,
// but it catches wrong strip bounds, offsets, clipping and sampling phase.
constexpr int syntheticTile = 32;
constexpr int syntheticMap = 36;

int tileAt(int px)
{
    return static_cast<int>(std::floor(px / 32.0));
}

bool inSyntheticMap(int tx, int ty)
{
    return tx >= 0 && ty >= 0 && tx < syntheticMap && ty < syntheticMap;
}

bool hasRoad(int tx, int ty)
{
    return inSyntheticMap(tx, ty) && (tx + ty * 2) % 3 != 0;
}

bool fogged(int tx, int ty)
{
    return inSyntheticMap(tx, ty) && (tx + ty) % 4 == 0;
}

bool animatedGround(int tx, int ty)
{
    return inSyntheticMap(tx, ty) && (tx + ty * 3) % 7 == 0;
}

u16 groundColor(int wx, int wy, int tx, int ty, int phase)
{
    const int value = ((wx * 17) ^ (wy * 79) ^ ((tx + ty) * 23)) & 0x7fff;
    return static_cast<u16>(value ^ (animatedGround(tx, ty) ? phase * 0x0410 : 0));
}

u16 roadColor(int wx, int wy)
{
    return static_cast<u16>(0xc000u | ((wx ^ (wy * 23)) & 0x03ff));
}

u16 fogColor(u16 c)
{
    return static_cast<u16>((c & 0xf7de) >> 1);
}

struct SyntheticView {
    mapmotion::Rect viewport;
    int originX, originY, squareX, squareY, scrollX, scrollY;
    int width() const { return viewport.right - viewport.left; }
    int height() const { return viewport.bottom - viewport.top; }
    int worldX(int x) const { return x - originX - scrollX + squareX * syntheticTile; }
    int worldY(int y) const { return y - originY - scrollY + squareY * syntheticTile; }
    int index(int x, int y) const { return (y - viewport.top) * width() + x - viewport.left; }
};

SyntheticView nativeView(const mapzoom::View& zoom, int normalOriginX, int cameraX, int cameraY)
{
    SyntheticView result;
    const int left = zoom.percent == 100 ? zoom.screenLeft : 0;
    result.viewport = {left, 0, left + zoom.width, zoom.height};
    result.originX = zoom.percent == 100 ? normalOriginX : normalOriginX - zoom.left;
    result.originY = zoom.screenTop - zoom.top;
    mapmotion::splitPixels(cameraX, syntheticTile, result.squareX, result.scrollX);
    mapmotion::splitPixels(cameraY, syntheticTile, result.squareY, result.scrollY);
    return result;
}

std::vector<u16> fullPicture(const SyntheticView& v, int phase)
{
    std::vector<u16> image(v.width() * v.height());
    for (int y = v.viewport.top; y < v.viewport.bottom; ++y) {
        for (int x = v.viewport.left; x < v.viewport.right; ++x) {
            const int wx = v.worldX(x), wy = v.worldY(y);
            const int tx = tileAt(wx), ty = tileAt(wy);
            const int roadY = tileAt(wy - 16);
            u16 color = groundColor(wx, wy, tx, ty, phase);
            if (hasRoad(tx, roadY) && wx - tx * 32 >= 9 && wx - tx * 32 < 23
                && wy - roadY * 32 >= 16 && wy - roadY * 32 < 48
                && (roadY < syntheticMap - 1 || wy - roadY * 32 < 32))
                color = roadColor(wx, wy);
            if (fogged(tx, ty))
                color = fogColor(color);
            image[v.index(x,y)] = color;
        }
    }
    return image;
}

void drawStrip(std::vector<u16>& image, const SyntheticView& v, mapmotion::Rect strip, int phase)
{
    if (strip.left >= strip.right || strip.top >= strip.bottom)
        return;
    const auto tiles = mapmotion::visibleTiles(strip, v.originX, v.originY,
                                               v.scrollX, v.scrollY, syntheticTile);
    for (int layer = 0; layer < 3; ++layer) {
        for (int ty = tiles.top; ty <= tiles.bottom; ++ty) {
            for (int tx = tiles.left; tx <= tiles.right; ++tx) {
                const int worldTX = v.squareX + tx, worldTY = v.squareY + ty;
                const int startX = v.originX + v.scrollX + tx * syntheticTile;
                const int startY = v.originY + v.scrollY + ty * syntheticTile;
                if ((layer == 1 && !hasRoad(worldTX, worldTY)) ||
                    (layer == 2 && !fogged(worldTX, worldTY)))
                    continue;
                const int x0 = std::max({startX + (layer == 1 ? 9 : 0), strip.left, v.viewport.left});
                const int x1 = std::min({startX + (layer == 1 ? 23 : 32), strip.right, v.viewport.right});
                const int y0 = std::max({startY + (layer == 1 ? 16 : 0), strip.top, v.viewport.top});
                const int roadBottom = worldTY == syntheticMap - 1 ? 32 : 48;
                const int y1 = std::min({startY + (layer == 1 ? roadBottom : 32), strip.bottom, v.viewport.bottom});
                for (int y = y0; y < y1; ++y) {
                    for (int x = x0; x < x1; ++x) {
                        u16& pixel = image[v.index(x,y)];
                        if (layer == 0)
                            pixel = groundColor(v.worldX(x), v.worldY(y), worldTX, worldTY, phase);
                        else if (layer == 1)
                            pixel = roadColor(v.worldX(x), v.worldY(y));
                        else
                            pixel = fogColor(pixel);
                    }
                }
            }
        }
    }
}

std::vector<u16> slidePicture(const std::vector<u16>& oldImage, const SyntheticView& v,
                              int dx, int dy, int phase)
{
    std::vector<u16> image(v.width() * v.height(), 0xffff);
    const auto plan = mapmotion::slidePlan(v.viewport, dx, dy);
    if (plan.width <= 0 || plan.height <= 0) {
        drawStrip(image, v, v.viewport, phase);
        return image;
    }
    for (int y = 0; y < plan.height; ++y)
        for (int x = 0; x < plan.width; ++x)
            image[v.index(plan.destX + x, plan.destY + y)] =
                oldImage[(plan.sourceY + y) * v.width() + plan.sourceX + x];
    drawStrip(image, v, plan.vertical, phase);
    drawStrip(image, v, plan.horizontal, phase);
    // Simulate the existing animated-ground invalidation: re-render a
    // tile's visible rectangle, including roads crossing it from above.
    if (phase) {
        const auto tiles = mapmotion::visibleTiles(v.viewport, v.originX, v.originY,
                                                   v.scrollX, v.scrollY, syntheticTile);
        for (int ty = tiles.top; ty <= tiles.bottom; ++ty)
            for (int tx = tiles.left; tx <= tiles.right; ++tx)
                if (animatedGround(v.squareX + tx, v.squareY + ty)) {
                    const int x = v.originX + v.scrollX + tx * 32;
                    const int y = v.originY + v.scrollY + ty * 32;
                    drawStrip(image, v, {std::max(x,v.viewport.left), std::max(y,v.viewport.top),
                         std::min(x+32,v.viewport.right), std::min(y+32,v.viewport.bottom)}, phase);
                }
    }
    return image;
}

// While a walking hero starts the next tile, scrollY temporarily exceeds
// the half-tile bound of ordinary panning. At smooth 100%, a road from
// local row -2 then contributes to the top of the viewport.
void walkingRoadEdge()
{
    const mapzoom::View zoom(100, 8, 8, 592, 544);
    SyntheticView view = nativeView(zoom, 0, 32 * 9, 32 * 7);
    // Local row -2 is world row 5, and local column 0 is world column 9;
    // that synthetic tile has a road under our fixture's road predicate.
    check(hasRoad(view.squareX, view.squareY - 2), "walking-road fixture has road");
    for (int offset = 16; offset <= 32; ++offset) {
        view.scrollY = offset;
        const auto tiles = mapmotion::visibleTiles(view.viewport, view.originX, view.originY,
                                                   view.scrollX, view.scrollY, syntheticTile);
        const int visibleRoadHeight = std::max(0, offset - 16);
        if (visibleRoadHeight)
            check(tiles.top <= -2, "walking road includes preceding extra row");
        const auto expected = fullPicture(view, 0);
        std::vector<u16> actual(view.width() * view.height(), 0xffff);
        drawStrip(actual, view, view.viewport, 0);
        check(actual == expected, "walking road full draw equals pixel oracle");
        // This exact pixel is in the extra road's horizontal center; the
        // row above ceases to contribute precisely at y=offset-16.
        const int x = 12;
        if (visibleRoadHeight > 0) {
            const int wx = view.worldX(x), wy = view.worldY(visibleRoadHeight-1);
            const u16 road = roadColor(wx, wy);
            const u16 expectedRoad = fogged(tileAt(wx),tileAt(wy)) ? fogColor(road) : road;
            check(actual[view.index(x, visibleRoadHeight-1)] == expectedRoad,
                  "top-edge road retains exact visible pixels");
        }
    }
}

void cacheStrips()
{
    constexpr int height = 544;
    for (const int zoomPercent : {50, 75, 100, 125, 150, 200}) {
        for (const int margin : {0, 31, 100, 173}) {
            const int width = 592 + 2 * margin;
            const mapzoom::View zoom(zoomPercent, 8-margin, 8, width, height);
            const int nativeOriginX = -std::max(0,(margin-8+31)/32)*32;
            // Camera close to a map corner, central view and lower edge.
            for (const int cam : {-121, 341, 991}) {
                const auto before = nativeView(zoom, nativeOriginX, cam, cam-3);
                const auto old = fullPicture(before, 0);
                constexpr std::array<std::array<int,2>, 8> offsets = {{
                    {{1,0}}, {{0,-1}}, {{-7,11}}, {{29,-31}}, {{-31,-29}},
                    {{0,0}}, {{72,14}}, {{-2000,3}}
                }};
                for (const auto& delta : offsets) {
                    const auto after = nativeView(zoom, nativeOriginX,
                                                  cam+delta[0], cam-3+delta[1]);
                    const int phase = (delta[0] == 0 || delta[1] == 11) ? 1 : 0;
                    const auto expected = fullPicture(after, phase);
                    const auto shifted = slidePicture(old, after, delta[0], delta[1], phase);
                    check(shifted == expected, "native cache + strips equals independent full renderer");
                    // Both can be filtered only after the native move. This
                    // also checks the production sampler for a subpixel step.
                    if (delta[0] == 1 && cam == 341) {
                        std::vector<u16> fullScaled(width * height), slideScaled(width * height);
                        mapzoom::blit(zoom, width, height,
                            [&](int row) { return expected.data() + row * after.width(); },
                            [&](int row) { return fullScaled.data() + row * width; });
                        mapzoom::blit(zoom, width, height,
                            [&](int row) { return shifted.data() + row * after.width(); },
                            [&](int row) { return slideScaled.data() + row * width; });
                        check(fullScaled == slideScaled, "zoom resampling after native slide bit-exact");
                    }
                }
            }
        }
    }
}

} // namespace

int main()
{
    splits();
    timing();
    framePacing();
    cameraBounds();
    apparentMotion();
    zoomAnchorAndVisibleTiles();
    cacheStrips();
    walkingRoadEdge();
    std::puts("Map motion trajectories passed");
}
