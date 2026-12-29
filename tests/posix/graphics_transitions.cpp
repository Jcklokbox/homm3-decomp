// Exercise the actual Window.cpp presentation draw on a rendered RGB565
// pattern, not only filter settings or CPU-side screen bytes. Every draw is
// read from the real backbuffer before swap (SDL_RenderPresent leaves it
// undefined). No proprietary game files are needed.
#include "Platform/Window.h"
#include "../../src/Platform/Host.h"
#include "../../src/Platform/Window.h"

#include <SDL3/SDL.h>
#ifndef SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#endif
#include <SDL3/SDL_opengles2.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {
using platform::GraphicsFilter;
using namespace platform::window;

constexpr std::array<GraphicsFilter,4> filters = {
    GraphicsFilter::Fsr, GraphicsFilter::PixelArt, GraphicsFilter::Linear, GraphicsFilter::Nearest
};
constexpr std::array<u16,4> colors0 = {0xf800,0x07e0,0x001f,0xffe0};
constexpr std::array<u16,4> colors1 = {0x07ff,0xf81f,0xffff,0x07e0};
constexpr std::array<const char*,4> names={"FSR","PixelArt","Linear","Nearest"};
const char* name(GraphicsFilter filter) {return names[static_cast<size_t>(filter)];}

struct Temporary {
    std::string path;
    Temporary() {
        std::string pattern=(std::filesystem::temp_directory_path()/"homm3-transitions-XXXXXX").string();
        if (char* result=::mkdtemp(pattern.data()))
            path=result;
    }
    ~Temporary() { std::error_code ignored; if (!path.empty()) std::filesystem::remove_all(path,ignored); }
};

bool check(bool yes, const char* task)
{
    if (!yes) std::fprintf(stderr,"FAIL: %s (%s)\n",task,SDL_GetError());
    return yes;
}

void pattern(bool phase)
{
    const auto& colors=phase?colors1:colors0;
    const int w=width();
    for (int y=0;y<kHeight;++y) {
        for (int x=0;x<w;++x) {
            const int quadrant=(x>=w/2?1:0)+(y>=kHeight/2?2:0);
            // Flat regions for robust color/orientation assertions, a thin
            // central cross with mixed texture to exercise filtered edges.
            u16 c=colors[quadrant];
            if (std::abs(x-w/2)<12 || std::abs(y-kHeight/2)<12)
                c=((x^y)&8) ? 0x39e7 : 0xffff;
            screen()[y*screenPitch()/2+x]=c;
        }
    }
    markDirty(w*kHeight);
}

struct Rgb {int r,g,b;};
using Corners=std::array<Rgb,4>;
std::array<std::array<Corners,2>,2> cleanNative{};
bool haveNativeBaseline=false;
int baselineWidth=0;
int framesChecked=0;
int barsChecked=0;
bool same(Rgb a,Rgb b) {return a.r==b.r && a.g==b.g && a.b==b.b;}
int nativeIndex(GraphicsFilter filter) {
    return filter==GraphicsFilter::Linear ? 0 : filter==GraphicsFilter::Nearest ? 1 : -1;
}
Rgb rgb(u16 c) { return {(c>>11)*255/31,((c>>5)&63)*255/63,(c&31)*255/31}; }

bool matches(Rgb actual,u16 expected)
{
    const Rgb want=rgb(expected);
    return std::abs(actual.r-want.r)<=24 && std::abs(actual.g-want.g)<=24
         && std::abs(actual.b-want.b)<=24;
}

bool frame(SDL_Renderer* renderer,bool shaderBackend,bool phase,const char* step,
           GraphicsFilter from,GraphicsFilter to,bool changeSource,Corners* capture=nullptr)
{
    if (changeSource) pattern(phase);
    if (!check(drawForTest(),"production presentation draw+flush")) return false;
    const auto& expect=phase?colors1:colors0;
    int outputW=0,outputH=0;
    SDL_FRect area{};
    if (!check(SDL_GetRenderOutputSize(renderer,&outputW,&outputH)
        && SDL_GetRenderLogicalPresentationRect(renderer,&area),"output rectangle")) return false;
    std::array<Rgb,4> got{};
    bool barsOk=true;
    // In a letterboxed target the active rectangle is colored, but a
    // point deep in each surrounding bar must stay black.
    auto checkBars=[&](auto read) {
        const auto black=[&](int x,int y) {
            const Rgb pixel=read(x,y);
            ++barsChecked;
            barsOk=(pixel.r<=5 && pixel.g<=5 && pixel.b<=5) && barsOk;
        };
        if (area.x>=4) black(1,outputH/2);
        if (outputW-area.x-area.w>=4) black(outputW-2,outputH/2);
        if (area.y>=4) black(outputW/2,1);
        if (outputH-area.y-area.h>=4) black(outputW/2,outputH-2);
    };
    if (shaderBackend) {
        // Read the GPU's real framebuffer including the raw shader path,
        // whose pixels are not queued as an SDL_RenderTexture command.
        auto read=reinterpret_cast<PFNGLREADPIXELSPROC>(SDL_GL_GetProcAddress("glReadPixels"));
        if (!check(read!=nullptr,"glReadPixels entry point")) return false;
        auto readPixel=[&](int x,int y) -> Rgb {
            std::array<u8,4> pixel{};
            read(x,outputH-1-y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel.data());
            return {pixel[0],pixel[1],pixel[2]};
        };
        for (int i=0;i<4;++i) {
            const int x=static_cast<int>(area.x+area.w*(i%2?0.75:0.25));
            const int y=static_cast<int>(area.y+area.h*(i/2?0.75:0.25));
            got[i]=readPixel(x,y);
        }
        checkBars(readPixel);
    } else {
        SDL_Surface* image=SDL_RenderReadPixels(renderer,nullptr);
        if (!check(image!=nullptr,"software renderer backbuffer read")) return false;
        // SDL returns the current viewport, clipped to that viewport.
        // If letterbox bars are included, use the logical presentation rect;
        // otherwise sample the returned viewport itself.
        const bool full=image->w==outputW && image->h==outputH;
        for (int i=0;i<4;++i) {
            const int x=static_cast<int>((full?area.x:0)+(full?area.w:image->w)*(i%2?0.75:0.25));
            const int y=static_cast<int>((full?area.y:0)+(full?area.h:image->h)*(i/2?0.75:0.25));
            u8 r=0,g=0,b=0,a=0;
            if (!SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a)) {
                SDL_DestroySurface(image);
                return check(false,"read software pixel");
            }
            got[i]={r,g,b};
        }
        if (full) {
            checkBars([&](int x,int y)->Rgb {
                u8 r=0,g=0,b=0,a=0;
                if (!SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a))
                    return {255,255,255};
                return {r,g,b};
            });
        }
        SDL_DestroySurface(image);
    }
    ++framesChecked;
    bool ok=barsOk;
    const int native=nativeIndex(platform::effectiveGraphicsFilter());
    for (size_t i=0;i<got.size();++i) {
        ok=matches(got[i],expect[i]) && ok;
        if (haveNativeBaseline && native>=0 && width()==baselineWidth)
            ok=same(got[i],cleanNative[native][phase?1:0][i]) && ok;
    }
    if (capture) *capture=got;
    if (!ok) {
        std::fprintf(stderr,"%s %s -> %s (effective %s), %s source, output %dx%d rect %.1f %.1f %.1f %.1f:",
            step,name(from),name(to),name(platform::effectiveGraphicsFilter()),phase?"changed":"initial",
            outputW,outputH,area.x,area.y,area.w,area.h);
        for (const auto c:got) std::fprintf(stderr," (%d,%d,%d)",c.r,c.g,c.b);
        std::fprintf(stderr,"; letterbox bars %s\n",barsOk?"black":"incorrect");
    }
    // Also perform the actual swap after inspecting the frame; the next
    // draw must survive the state SDL retains across presents.
    if (!check(SDL_RenderPresent(renderer),"presentation swap")) return false;
    return ok;
}

bool effective(GraphicsFilter requested,bool shaderBackend)
{
    const auto actual=platform::effectiveGraphicsFilter();
    if (platform::graphicsFilter()!=requested) return false;
    if (shaderBackend || requested==GraphicsFilter::Linear || requested==GraphicsFilter::Nearest)
        return actual==requested;
    // Software cannot run either shader; the request must truthfully fall
    // back to Linear rather than claim FSR/pixel art is active.
    return actual==GraphicsFilter::Linear;
}

bool transitions(SDL_Renderer* renderer,bool shaderBackend)
{
    bool result=true;
    // Capture the backend's native colors before ANY shader is constructed
    // or drawn. Later native frames at this source size must exactly match
    // this clean baseline, in addition to the independent RGB565 oracle.
    baselineWidth=width();
    for (auto mode:{GraphicsFilter::Linear,GraphicsFilter::Nearest}) {
        if (!check(platform::setGraphicsFilter(mode),"clean native baseline mode")) return false;
        for (bool phase:{false,true})
            result=frame(renderer,shaderBackend,phase,"clean native baseline",mode,mode,true,
                &cleanNative[nativeIndex(mode)][phase?1:0])&&result;
    }
    haveNativeBaseline=true;
    for (const auto from:filters) {
        for (const auto to:filters) {
            if (from==to) continue;
            if (!check(platform::setGraphicsFilter(from) && effective(from,shaderBackend),"starting filter")) return false;
            result=frame(renderer,shaderBackend,false,"before",from,to,true)&&result;
            {
                platform::GraphicsFilterPreview preview;
                if (!check(preview.active() && preview.preview(to) && effective(to,shaderBackend),"begin preview")) return false;
                result=frame(renderer,shaderBackend,false,"preview",from,to,false)&&result;
                result=frame(renderer,shaderBackend,true,"preview changed pixels",from,to,true)&&result;
                if (!check(preview.cancel() && effective(from,shaderBackend),"cancel preview")) return false;
                result=frame(renderer,shaderBackend,true,"cancel restore",to,from,false)&&result;
            }
            {
                platform::GraphicsFilterPreview preview;
                if (!check(preview.active() && preview.preview(to) && effective(to,shaderBackend),"second preview")) return false;
                result=frame(renderer,shaderBackend,true,"second preview",from,to,false)&&result;
                if (!check(preview.commit() && effective(to,shaderBackend),"commit preview")) return false;
                result=frame(renderer,shaderBackend,false,"commit changed pixels",from,to,true)&&result;
            }
        }
    }
    // Change the source resolution, rebuilding native and shader textures.
    // Offscreen EGL may not resize its physical surface, but the source
    // texture really becomes 960/1060 pixels wide and its logical viewport
    // must still render with correct colors/orientation.
#if HOMM3_WIDE_SCREEN
    for (int requestedWidth:{960,1060,800}) {
        if (!check(platform::setGraphicsWidthSetting(requestedWidth),"request source width")) return false;
        takeMargin();
        if (!check(width()==requestedWidth,"source width applied")) return false;
        for (const auto mode:filters) {
            if (!check(platform::setGraphicsFilter(mode) && effective(mode,shaderBackend),"filter after resize")) return false;
            result=frame(renderer,shaderBackend,requestedWidth!=800,"resized source",mode,mode,true)&&result;
        }
    }
#endif
    return result;
}

} // namespace

int main(int argc,char** argv)
{
    const char* driver=argc>1?argv[1]:"opengles2";
    const bool shaderBackend=std::strcmp(driver,"software")!=0;
    Temporary tmp;
    if (!check(!tmp.path.empty(),"isolated test directory")) return 1;
    setenv("HOMM3_DATA",tmp.path.c_str(),1);
    setenv("HOMM3_USER_DATA",(tmp.path+"/user").c_str(),1);
    setenv("HOMM3_INPUT_RECORD","off",1);
    setenv("HOMM3_SCREEN_WIDTH","800",1);
    setenv("HOMM3_SCALE","nearest",1);
    unsetenv("HOMM3_INPUT_REPLAY");
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,driver,SDL_HINT_OVERRIDE);
    if (!platform::host::startup()) {
        std::printf("skipped: platform startup failed: %s\n",SDL_GetError());
        return 77;
    }
    platform::WindowSetup setup={};
    setup.title="Graphics transition regression";
    setup.fullScreen=shaderBackend && !(argc>2 && std::strcmp(argv[2],"native")==0);
    if (!platform::openWindow(setup)) {
        std::printf("skipped: no requested renderer %s: %s\n",driver,SDL_GetError());
        platform::host::shutdown();
        return 77;
    }
    int count=0;
    SDL_Window** windows=SDL_GetWindows(&count);
    SDL_Renderer* renderer=count==1?SDL_GetRenderer(windows[0]):nullptr;
    SDL_free(windows);
    if (!renderer || std::strcmp(SDL_GetRendererName(renderer),driver)!=0) {
        std::printf("skipped: no requested renderer %s\n",driver);
        platform::host::shutdown();
        return 77;
    }
    int outW=0,outH=0;
    SDL_GetRenderOutputSize(renderer,&outW,&outH);
    std::printf("Testing %s %dx%d output, source %dx%d\n",driver,outW,outH,width(),kHeight);
    if (shaderBackend && setup.fullScreen && (outW<=width() || outH<=kHeight)) {
        std::printf("skipped: fullscreen backend does not provide an upscaled target\n");
        platform::host::shutdown();
        return 77;
    }
    const bool result=transitions(renderer,shaderBackend);
    platform::host::shutdown();
    if (result) std::printf("All 12 ordered transitions, cancel/commit, changed source and resize pass: %d real frames, %d bar samples.\n",
                           framesChecked,barsChecked);
    return result?0:1;
}
