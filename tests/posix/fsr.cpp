// Independent numeric check of the FSR renderer against its scalar math.
// Build with PixelArt.cpp and SDL3; use SDL_VIDEODRIVER=offscreen with Mesa
// (or any SDL OpenGL ES 2 display). No game data is required.
#include "../../src/Platform/Sdl3/PixelArt.h"
#include <SDL3/SDL.h>
#ifndef SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#endif
#include <SDL3/SDL_opengles2.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
using namespace platform::window;
using Rgb = std::array<double, 3>;
using Point = std::array<double, 2>;
constexpr int sw = 9, sh = 7;
std::vector<u16> source(sw * sh);

[[noreturn]] void fail(const char* where)
{
    std::fprintf(stderr, "%s (%s)\n", where, SDL_GetError());
    std::exit(1);
}

double clamp(double x) { return std::clamp(x, 0.0, 1.0); }
Rgb input(int x, int y)
{
    u16 v = source[std::clamp(y,0,sh-1)*sw + std::clamp(x,0,sw-1)];
    return { ((v >> 11) & 31) / 31.0, ((v >> 5) & 63) / 63.0, (v & 31) / 31.0 };
}
double luma(const Rgb& v) { return v[0]*0.5 + v[1] + v[2]*0.5; }

Rgb easu(double x, double y)
{
    const int fx = static_cast<int>(std::floor(x)), fy = static_cast<int>(std::floor(y));
    x -= fx; y -= fy;
    auto at = [=](int a, int b) { return input(fx+a, fy+b); };
    const Rgb b=at(0,-1), c=at(1,-1), e=at(-1,0), f=at(0,0), g=at(1,0), h=at(2,0);
    const Rgb i=at(-1,1), j=at(0,1), k=at(1,1), l=at(2,1), n=at(0,2), o=at(1,2);
    double dx = 0, dy = 0, length = 0;
    auto add = [&](double w, const Rgb& a, const Rgb& west, const Rgb& center,
                   const Rgb& east, const Rgb& z) {
        const double aL = luma(a), wL = luma(west), cL = luma(center), eL = luma(east), zL = luma(z);
        const double gradX = eL-wL, gradY = zL-aL;
        const double normX = std::max(std::abs(eL-cL), std::abs(cL-wL));
        const double normY = std::max(std::abs(zL-cL), std::abs(cL-aL));
        const double lx = normX ? clamp(std::abs(gradX)/normX) : 0;
        const double ly = normY ? clamp(std::abs(gradY)/normY) : 0;
        dx += gradX*w; dy += gradY*w;
        length += (lx*lx+ly*ly)*w;
    };
    add((1-x)*(1-y),b,e,f,g,j);
    add(x*(1-y),c,f,g,h,k);
    add((1-x)*y,f,i,j,k,n);
    add(x*y,g,j,k,l,o);
    const double norm = std::hypot(dx,dy);
    if (norm*norm < 1.0/32768) { dx = 1; dy = 0; }
    else { dx /= norm; dy /= norm; }
    length = length*length/4;
    const double stretch = (dx*dx+dy*dy)/std::max(std::abs(dx),std::abs(dy));
    const double lx = 1+(stretch-1)*length, ly = 1-length/2;
    const double lob = 0.5+(0.25-0.04-0.5)*length, cap = 1/lob;
    Rgb result{};
    double weights=0;
    auto tap = [&](double ax, double ay, const Rgb& v) {
        ax -= x; ay -= y;
        double rx = (ax*dx + ay*dy)*lx;
        double ry = (-ax*dy + ay*dx)*ly;
        const double dist = std::min(rx*rx+ry*ry,cap);
        double win = lob*dist-1;
        double base = 0.4*dist-1;
        const double weight = ((25.0/16)*base*base-(25.0/16-1))*win*win;
        weights += weight;
        for (int channel=0;channel<3;++channel)
            result[channel] += weight*v[channel];
    };
    tap(0,-1,b); tap(1,-1,c); tap(-1,0,e); tap(0,0,f);
    tap(1,0,g); tap(2,0,h); tap(-1,1,i); tap(0,1,j);
    tap(1,1,k); tap(2,1,l); tap(0,2,n); tap(1,2,o);
    for (int channel=0;channel<3;++channel) {
        const double lo = std::min({f[channel],g[channel],j[channel],k[channel]});
        const double hi = std::max({f[channel],g[channel],j[channel],k[channel]});
        // The real EASU framebuffer is RGBA8.
        result[channel] = std::round(255*std::clamp(result[channel]/weights,lo,hi))/255;
    }
    return result;
}

Rgb rcas(const std::vector<Rgb>& img, int w, int h, int x, int y)
{
    auto at = [&](int dx,int dy) { return img[std::clamp(y+dy,0,h-1)*w+std::clamp(x+dx,0,w-1)]; };
    const Rgb b=at(0,-1),d=at(-1,0),e=at(0,0),f=at(1,0),z=at(0,1);
    double lobe = -0.1875;
    for (int c=0;c<3;++c) {
        const double mn=std::min({b[c],d[c],f[c],z[c]}), mx=std::max({b[c],d[c],f[c],z[c]});
        const double hitMin=mx>0 ? std::min(mn,e[c])/(4*mx) : 0;
        const double hitMax=mn<1 ? (1-std::max(mx,e[c]))/(4*mn-4) : 0;
        lobe=std::max(lobe,std::min(0.0,std::max(-hitMin,hitMax)));
    }
    lobe /= std::sqrt(2.0);
    Rgb result{};
    for (int c=0;c<3;++c)
        result[c] = clamp((lobe*(b[c]+d[c]+f[c]+z[c])+e[c])/(4*lobe+1));
    return result;
}

std::vector<u8> render(SDL_Renderer* renderer, PixelArt& art)
{
    int W,H;
    if (!SDL_GetRenderOutputSize(renderer,&W,&H))
        fail("output dimensions");
    if (!SDL_SetRenderDrawColor(renderer,0,0,0,255) || !SDL_RenderClear(renderer)
        || !updatePixelArt(art,source.data()) || !drawPixelArt(art))
        fail("FSR draw");
    auto read = reinterpret_cast<PFNGLREADPIXELSPROC>(SDL_GL_GetProcAddress("glReadPixels"));
    if (!read)
        fail("glReadPixels");
    std::vector<u8> pixels(static_cast<size_t>(W)*H*4);
    read(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    return pixels;
}

void check(SDL_Renderer* renderer, PixelArt& art)
{
    int W,H;
    SDL_FRect rect;
    if (!SDL_GetRenderOutputSize(renderer,&W,&H) || !SDL_GetRenderLogicalPresentationRect(renderer,&rect))
        fail("output dimensions");
    const int left=static_cast<int>(std::floor(rect.x)), top=static_cast<int>(std::floor(rect.y));
    const int w=static_cast<int>(rect.w), h=static_cast<int>(rect.h);
    if (w <= sw || h <= sh)
        fail("test must upscale");
    const std::vector<u8> pixels=render(renderer,art);

    std::vector<Rgb> reference(static_cast<size_t>(w)*h);
    for (int y=0;y<h;++y)
        for (int x=0;x<w;++x)
            reference[y*w+x]=easu((x+0.5)*sw/w-0.5, (y+0.5)*sh/h-0.5);
    int largest = 0;
    for (int y=0;y<H;++y)
        for (int x=0;x<W;++x) {
            const Rgb want = (x>=left && x<left+w && y>=top && y<top+h)
                ? rcas(reference,w,h,x-left,y-top) : Rgb{};
            for (int c=0;c<3;++c) {
                const int got = pixels[((H-1-y)*W+x)*4+c];
                const int error = std::abs(got-static_cast<int>(std::round(want[c]*255)));
                if (error > largest) {
                    largest = error;
                    if (error > 5)
                        std::fprintf(stderr,"mismatch %d,%d c%d got=%d expected=%d; rect %f,%f %f×%f, fit %d,%d %d×%d\n",
                            x,y,c,got,static_cast<int>(std::round(want[c]*255)),rect.x,rect.y,rect.w,rect.h,left,top,w,h);
                }
            }
        }
    std::printf("FSR %dx%d (%dx%d fitted), maximum per-channel byte error %d\n", W,H,w,h,largest);
    // Texture conversion and quantization may differ by a bit from the math.
    if (largest > 5)
        fail("FSR differs from reference");
}

void compareFresh(SDL_Renderer* renderer, PixelArt& cached, bool expectUnchanged)
{
    const std::vector<u8> actual = render(renderer,cached);
    const i32 touched = lastFsrFilteredPixels(cached);
    PixelArt* fresh = makePixelArt(renderer,sw,sh,PictureFilter::Fsr);
    if (!fresh)
        fail("fresh FSR");
    const std::vector<u8> expected=render(renderer,*fresh);
    const i32 full = lastFsrFilteredPixels(*fresh);
    destroyPixelArt(fresh);
    if (actual != expected)
        fail("incremental FSR differs from a full reconstruction");
    if (expectUnchanged ? touched != 0 : touched <= 0)
        fail("incorrect dirty region accounting");
    if (touched > full || full <= 0)
        fail("incorrect full FSR region accounting");
}

void checkCache(SDL_Renderer* renderer, PixelArt& cached)
{
    // Pure expose (no source update), then a small cursor-like change at
    // an edge: the GPU must do strictly less filtering than a full draw.
    compareFresh(renderer,cached,true);
    source[0]^=0xffff;
    const auto pixels = render(renderer,cached);
    const i32 touched=lastFsrFilteredPixels(cached);
    PixelArt* fresh=makePixelArt(renderer,sw,sh,PictureFilter::Fsr);
    if(!fresh)
        fail("fresh FSR");
    if(pixels != render(renderer,*fresh) || touched <= 0
        || touched >= lastFsrFilteredPixels(*fresh))
        fail("a local change should filter only its exact support");
    destroyPixelArt(fresh);

    // Opposite edges, disjoint updates before a draw, cursor old/new box,
    // and deterministic mixed one- or two-pixel changes across the screen.
    source[sw*sh-1]^=0xffff;
    if (!updatePixelArt(cached,source.data()))
        fail("first pending update");
    source[sw-1]^=0xf800;
    compareFresh(renderer,cached,false);
    u32 state=123456789;
    for (int i=0;i<24;++i) {
        state=state*1664525u+1013904223u;
        source[state % source.size()]^=static_cast<u16>(1u+(state>>16));
        if (i%3 == 0)
            source[(state>>8) % source.size()]^=0x07e0;
        compareFresh(renderer,cached,false);
        compareFresh(renderer,cached,true);
    }
    std::printf("Incremental FSR: local/full/unchanged pixel output identical.\n");
}

// Graphics preview holds the original FSR object while the native SDL
// texture path displays changed content. Reattaching it must not reuse a
// stale final FBO: compare the entire framebuffer to a fresh reconstruction.
void checkDormantPreview(SDL_Renderer* renderer, PixelArt& cached)
{
    const auto old = render(renderer,cached);
    SDL_Texture* alternate = SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,
        SDL_TEXTUREACCESS_STREAMING,sw,sh);
    if (!alternate || !SDL_SetTextureScaleMode(alternate,SDL_SCALEMODE_LINEAR))
        fail("alternate preview texture");
    source[0] ^= 0xffff;
    source[sw+1] ^= 0x07e0;
    source[3*sw+3] ^= 0xf800;
    if (!SDL_UpdateTexture(alternate,nullptr,source.data(),sw*2)
        || !SDL_SetRenderDrawColor(renderer,0,0,0,255) || !SDL_RenderClear(renderer)
        || !SDL_RenderTexture(renderer,alternate,nullptr,nullptr)
        || !SDL_FlushRenderer(renderer))
        fail("draw alternate preview");
    SDL_DestroyTexture(alternate);
    const auto restored = render(renderer,cached);
    const i32 touched = lastFsrFilteredPixels(cached);
    PixelArt* fresh = makePixelArt(renderer,sw,sh,PictureFilter::Fsr);
    if (!fresh)
        fail("fresh FSR after preview");
    const auto expected = render(renderer,*fresh);
    destroyPixelArt(fresh);
    if (restored == old || restored != expected || touched <= 0)
        fail("restored FSR cache contains stale preview pixels");
    std::printf("FSR dormant preview: changed frame is byte-identical to fresh reconstruction.\n");
}


}

int main()
{
    SDL_SetHint(SDL_HINT_RENDER_DRIVER,"opengles2");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("skipped: no SDL video backend: %s\n", SDL_GetError());
        return 77;
    }
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("FSR reference test",19,17,SDL_WINDOW_HIDDEN,&window,&renderer)
        || std::strcmp(SDL_GetRendererName(renderer), "opengles2") != 0) {
        std::printf("skipped: no SDL OpenGL ES 2 renderer: %s\n", SDL_GetError());
        SDL_Quit();
        return 77;
    }
    auto precision = reinterpret_cast<PFNGLGETSHADERPRECISIONFORMATPROC>(
        SDL_GL_GetProcAddress("glGetShaderPrecisionFormat"));
    if (precision) {
        GLint range[2], bits = 0;
        precision(GL_FRAGMENT_SHADER,GL_HIGH_FLOAT,range,&bits);
        if (!bits) {
            std::printf("skipped: fragment highp not supported\n");
            SDL_Quit();
            return 77;
        }
    }
    if (!SDL_SetRenderLogicalPresentation(renderer,sw,sh,SDL_LOGICAL_PRESENTATION_LETTERBOX))
        fail("logical presentation");
    PixelArt* art=makePixelArt(renderer,sw,sh,PictureFilter::Fsr);
    if (!art)
        fail("FSR construction");
    // Include high-contrast, mixed, flat black/white and asymmetric pixels.
    for (int y=0;y<sh;++y)
        for (int x=0;x<sw;++x)
            source[y*sw+x]=static_cast<u16>(((3*x+y*7)%32)<<11 | ((7*x+y*9)%64)<<5 | ((x*17+y*3)%32));
    source[0]=0xffff; source[sw]=0; source[sw+1]=0xffff;
    check(renderer,*art);
    // A different fitted size exercises reallocation of the intermediate
    // texture; SDL's offscreen driver does not resize a created EGL surface.
    if (!SDL_SetRenderLogicalPresentation(renderer,sw,sh,SDL_LOGICAL_PRESENTATION_STRETCH))
        fail("resize of logical destination");
    std::fill(source.begin(),source.end(),0x5aeb);
    check(renderer,*art);
    if (!SDL_SetRenderLogicalPresentation(renderer,sw,sh,SDL_LOGICAL_PRESENTATION_LETTERBOX))
        fail("restore letterbox");
    source[sw+2]=0xffff; source[3*sw+3]=0;
    check(renderer,*art);
    checkCache(renderer,*art);
    checkDormantPreview(renderer,*art);
    destroyPixelArt(art);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
