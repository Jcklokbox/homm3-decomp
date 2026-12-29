// Geometry used by the adventure-map renderer and pointer picking, without
// game files. Check against mathematical floor/ceil rather than a second
// implementation of the renderer.
#include "Game/mapzoom.h"

#include <algorithm>
#include <array>
#include <set>
#include <chrono>
#include <cmath>
#include <cstring>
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


u16 referenceSample(const std::vector<u16>& source, int stride, int offset,
                    const mapzoom::View& v, int x, int y, bool legacy=false)
{
    // Independent floating reference. RGB565 is three integers, not one
    // interpolated packed number.
    double r = 0, g = 0, b = 0;
    auto accumulate = [&](int sx, int sy, double weight) {
        const u16 c = source[(sy + offset) * stride + sx];
        r += (c >> 11) * weight;
        g += ((c >> 5) & 63) * weight;
        b += (c & 31) * weight;
    };
    if (v.percent < 100 || (v.percent > 100 && !legacy)) {
        const double scale = 100.0 / v.percent;
        const double l = x * scale, t = y * scale;
        const double right = (x + 1) * scale, bottom = (y + 1) * scale;
        for (int sy = static_cast<int>(std::floor(t)); sy < std::ceil(bottom); ++sy) {
            for (int sx = static_cast<int>(std::floor(l)); sx < std::ceil(right); ++sx) {
                const double dx = std::min(right, sx + 1.0) - std::max(l, double(sx));
                const double dy = std::min(bottom, sy + 1.0) - std::max(t, double(sy));
                if (dx > 1e-9 && dy > 1e-9)
                    accumulate(sx, sy, dx * dy / (scale * scale));
            }
        }
    } else if (v.percent > 100) {
        const double cx = (x + 0.5) * 100.0 / v.percent - 0.5;
        const double cy = (y + 0.5) * 100.0 / v.percent - 0.5;
        const int bx = static_cast<int>(std::floor(cx));
        const int by = static_cast<int>(std::floor(cy));
        auto blend = [](double t) { return std::round(64 * t * t * (3 - 2 * t)) / 64; };
        const double wx = blend(cx - bx), wy = blend(cy - by);
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i)
                accumulate(std::clamp(bx + i, 0, v.width - 1),
                           std::clamp(by + j, 0, v.height - 1),
                           (i ? wx : 1 - wx) * (j ? wy : 1 - wy));
    } else {
        return source[(y + offset) * stride + x];
    }
    return static_cast<u16>((static_cast<int>(std::floor(r + 0.500000001)) << 11)
         | (static_cast<int>(std::floor(g + 0.500000001)) << 5)
         | static_cast<int>(std::floor(b + 0.500000001)));
}

// A synthetic 16-bit native map and an 800x600 framebuffer with wide margins.
// Nonzero row offset and stride padding mean the same blit must respect both
// the map's virtual origin and the protected sidebar/HUD.
void checkBlit(const mapzoom::View& v, int margin, int width, int height, mapzoom::Filter filter)
{
    constexpr u16 sentinel = 0xffff;
    constexpr int mapTop = 8;
    const int sourceStride = v.width + 13;
    const int destinationStride = 800 + 2 * margin + 7;
    const int destinationHeight = 600;
    std::vector<u16> source(sourceStride * (v.height + mapTop), sentinel);
    std::vector<u16> destination(destinationStride * destinationHeight, sentinel);
    auto color = [](int x, int y) -> u16 {
        return static_cast<u16>((x * 127 + y * 103 + (x ^ y) * 3) & 0xffff);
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
        }, filter);

    check(source == original, "source untouched", v.percent, margin);
    const int left = v.screenLeft + margin;
    const int right = left + width;
    for (int y = 0; y < destinationHeight; ++y) {
        for (int x = 0; x < destinationStride; ++x) {
            u16 expected = sentinel;
            if (x >= left && x < right && y >= v.screenTop && y < v.screenTop + height) {
                const int nx = v.nativeX(x - margin) - v.left;
                const int ny = v.nativeY(y) - v.top;
                expected = filter == mapzoom::Filter::Nearest ? color(nx, ny)
                    : referenceSample(source, sourceStride, mapTop, v, x - left, y - v.screenTop);
            }
            check(destination[y * destinationStride + x] == expected,
                  "framebuffer sample or HUD/padding sentinel", v.percent,
                  y * destinationStride + x);
        }
    }
}

std::vector<u16> scale(const mapzoom::View& v, int width, int height,
                       const std::vector<u16>& src, mapzoom::Filter filter)
{
    std::vector<u16> result(width * height);
    mapzoom::blit(v, width, height,
        [&](int row) { return src.data() + row * v.width; },
        [&](int row) { return result.data() + row * width; }, filter);
    return result;
}

void checkQuality()
{
    constexpr int w = 16, h = 12;
    for (int zoom : {50, 75, 100, 125, 150, 200}) {
        const mapzoom::View v(zoom, 0, 0, w, h);
        for (u16 c : {u16{0}, u16{0x7e0}, u16{0xf800}, u16{0x001f}, u16{0xffff}}) {
            const std::vector<u16> source(v.width * v.height, c);
            for (const auto pixel : scale(v, w, h, source, mapzoom::Filter::Quality))
                check(pixel == c, "constant color remains exact", zoom, pixel);
        }
    }
    // One-pixel checkerboard disappears entirely with top-left nearest
    // sampling at 50%; exact area retains the correct average of each color.
    const mapzoom::View half(50, 0, 0, w, h);
    std::vector<u16> source(half.width * half.height);
    for (int y = 0; y < half.height; ++y)
        for (int x = 0; x < half.width; ++x)
            source[y * half.width + x] = (x + y) % 2 ? 0xffff : 0;
    const auto area = scale(half, w, h, source, mapzoom::Filter::Quality);
    const auto nearest = scale(half, w, h, source, mapzoom::Filter::Nearest);
    for (int i = 0; i < w * h; ++i)
        check(area[i] == 0x8410 && nearest[i] == 0, "checker average", 50, i);
}

u16 rgb(int r, int g, int b)
{
    return static_cast<u16>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// Independent representative pixel-art fixtures. The sprite is an original
// 32×32 silhouette with a one-pixel outline, colored terrain and road;
// the road and checker patterns deliberately expose aliasing or lost color.
u16 pattern(int kind,int x,int y,int width,int height)
{
    const u16 grass=rgb(32,97,35), light=rgb(115,156,67), road=rgb(219,150,46),
              outline=rgb(23,19,18), body=rgb(44,106,196), gold=rgb(239,214,93);
    if (kind==0) return (x+y)%2 ? u16{0xffff} : u16{0};
    if (kind==1) return x==width/3 || y==height/3 ? road : grass;
    if (kind==2) return std::abs(y-x/2-3)==0 ? road : grass;
    const int lx=x%32,ly=y%32;
    if ((lx>=9&&lx<23&&ly>=7&&ly<27) || (lx>=6&&lx<26&&ly>=12&&ly<21)) {
        if (lx==9||lx==22||ly==7||ly==26||lx==6||lx==25)
            return outline;
        if ((lx==14||lx==18)&&ly>=11&&ly<=14) return gold;
        return body;
    }
    if ((lx+3*ly)%19==0) return light;
    return grass;
}

using ChannelMean=std::array<double,3>;
ChannelMean mean(const std::vector<u16>& image)
{
    ChannelMean result{};
    for (const auto p:image) {
        result[0]+=p>>11;
        result[1]+=(p>>5)&63;
        result[2]+=p&31;
    }
    for (double& c:result) c/=image.size();
    return result;
}
double meanError(ChannelMean a,ChannelMean b)
{
    return std::max({std::abs(a[0]-b[0]),std::abs(a[1]-b[1]),std::abs(a[2]-b[2])});
}
double retained(const std::vector<u16>& image,const std::set<u16>& palette)
{
    size_t count=0;
    for (u16 c:image) count+=palette.count(c);
    return static_cast<double>(count)/image.size();
}

void sharpPatterns()
{
    // 120 is divisible by every selected integer zoom ratio; the fitted
    // footprint exactly covers the whole source for fair mean comparison.
    constexpr int w=120,h=120;
    constexpr std::array<const char*,4> names={"checker","thin road","diagonal","32px sprites"};
    for (const int z:{50,75,100,125,150,200}) {
        const mapzoom::View v(z,0,0,w,h);
        for (int kind=0;kind<4;++kind) {
            std::vector<u16> src(v.width*v.height);
            for (int y=0;y<v.height;++y)
                for (int x=0;x<v.width;++x)
                    src[y*v.width+x]=pattern(kind,x,y,v.width,v.height);
            const auto quality=scale(v,w,h,src,mapzoom::Filter::Quality);
            const auto nearest=scale(v,w,h,src,mapzoom::Filter::Nearest);
            std::vector<u16> old(w*h);
            for (int y=0;y<h;++y)
                for (int x=0;x<w;++x)
                    old[y*w+x]=referenceSample(src,v.width,0,v,x,y,true);
            const std::set<u16> palette(src.begin(),src.end());
            const double newMean=meanError(mean(src),mean(quality));
            const double oldMean=meanError(mean(src),mean(old));
            const double nearestMean=meanError(mean(src),mean(nearest));
            const double newRetained=retained(quality,palette);
            const double oldRetained=retained(old,palette);
            std::printf("%d%% %-12s palette retention old %.2f%% -> %.2f%%; max mean RGB565 error old %.3f -> %.3f (nearest %.3f)\n",
                z,names[kind],oldRetained*100,newRetained*100,oldMean,newMean,nearestMean);
            check(newMean<=0.51,"footprint integrates source mean within half a channel level",z,kind);
            if (z>100)
                check(newRetained>=oldRetained,"enlargement retains at least as many source palette colors as prior smoothstep",z,kind);
            if (z==200)
                check(quality==nearest && newRetained==1.0,"200% exact unblurred 2x2 replication",z,kind);
            if (z==100)
                check(quality==src,"100% identity even on mixed sprite/road patterns",z,kind);
            if (z<100 && (kind==0 || kind==1))
                check(newMean<=nearestMean+0.01,"shrink retains checker/road coverage rather than dropping pixels",z,kind);
            if (kind==0 && z==50)
                check(std::all_of(quality.begin(),quality.end(),[](u16 c){return c==0x8410;}),
                      "checkerboard becomes its correct midpoint rather than aliases",z,kind);
            if (z>=125 && kind==0)
                check(newRetained>oldRetained,"sharp magnification preserves checkerboard cores",z,kind);
        }
    }
    // Odd screen widths exercise the final one-pixel tail of the integer
    // 2x scaler, not only the even widths used by native game canvases.
    for (int wOdd:{1,3,17,593}) {
        const mapzoom::View v(200,0,0,wOdd,15);
        std::vector<u16> src(v.width*v.height);
        for (size_t i=0;i<src.size();++i) src[i]=static_cast<u16>(i*137u);
        check(scale(v,wOdd,15,src,mapzoom::Filter::Quality)==
              scale(v,wOdd,15,src,mapzoom::Filter::Nearest),"integer enlargement odd output tail",200,wOdd);
    }
}

// Analytic, original synthetic grass, trails, tree silhouettes and stones,
// to make aliasing and interpolation on textured pixels visible without
// loading any game files.
u16 scene(int x, int y)
{
    const int noise = ((x * 37 + y * 81) ^ (y * x * 3)) & 31;
    const int localX = x % 42, localY = y % 42;
    if (std::abs(y - x / 2 - 74) < 8)
        return rgb(128 + noise, 94 + noise, 53 + noise);
    if (std::abs(y - x / 2 - 74) == 9)
        return rgb(180, 135, 62);
    if ((localX - 20) * (localX - 20) + (localY - 17) * (localY - 17) < 105)
        return rgb(22 + noise, 71 + noise, 24 + noise / 2);
    if (localY >= 25 && localY < 32 && localX >= 18 && localX < 22)
        return rgb(82, 48, 19);
    if ((localX - 6) * (localX - 6) + (localY - 33) * (localY - 33) < 9)
        return rgb(112 + noise, 110 + noise, 94 + noise);
    if ((x + 3 * y) % 19 == 0)
        return rgb(139, 168, 73);
    return rgb(48 + noise, 110 + noise, 41 + noise / 2);
}

void compareAndBenchmark(const char* prefix)
{
    constexpr int w = 592, h = 544, iterations = 36;
    for (int zoom : {50, 75, 125, 150, 200}) {
        const mapzoom::View v(zoom, 0, 0, w, h);
        std::vector<u16> source(v.width * v.height), result(w * h);
        for (int y = 0; y < v.height; ++y)
            for (int x = 0; x < v.width; ++x)
                source[y * v.width + x] = scene(x + std::max(0, v.left), y + std::max(0, v.top));
        const auto nearest = scale(v, w, h, source, mapzoom::Filter::Nearest);
        const auto quality = scale(v, w, h, source, mapzoom::Filter::Quality);
        if (prefix) {
            char path[1024];
            std::snprintf(path, sizeof(path), "%s-%d.ppm", prefix, zoom);
            std::FILE* f = std::fopen(path, "wb");
            check(f != nullptr, "open comparison image", zoom, 0);
            std::fprintf(f, "P6\n%d %d\n255\n", w * 2, h);
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < 2 * w; ++x) {
                    const u16 c = (x < w ? nearest : quality)[y * w + x % w];
                    const unsigned char rgb24[] = {
                        static_cast<unsigned char>((c >> 11) * 255 / 31),
                        static_cast<unsigned char>(((c >> 5) & 63) * 255 / 63),
                        static_cast<unsigned char>((c & 31) * 255 / 31)
                    };
                    std::fwrite(rgb24, 1, 3, f);
                }
            }
            std::fclose(f);
        }
        for (auto filter : {mapzoom::Filter::Nearest, mapzoom::Filter::Quality}) {
            auto start = std::chrono::steady_clock::now();
            u32 checksum = 0;
            for (int i = 0; i < iterations; ++i) {
                mapzoom::blit(v, w, h,
                    [&](int row) { return source.data() + row * v.width; },
                    [&](int row) { return result.data() + row * w; }, filter);
                checksum += result[(i * 10007) % result.size()];
            }
            const double ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count() / iterations;
            std::printf("%d%% %s %.3f ms, checksum=%u\n", zoom,
                filter == mapzoom::Filter::Quality ? "quality" : "nearest", ms, checksum);
        }
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc >= 2 && std::strcmp(argv[1], "--benchmark") == 0) {
        compareAndBenchmark(argc >= 3 ? argv[2] : nullptr);
        return 0;
    }
    checkQuality();
    sharpPatterns();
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
            checkBlit(v, margin, width, height, mapzoom::Filter::Nearest);
            checkBlit(v, margin, width, height, mapzoom::Filter::Quality);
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
