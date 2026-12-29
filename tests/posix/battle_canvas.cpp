// Real SDL framebuffer and input regression for the battle-only height.
#include "Platform/Window.h"
#include "Platform/Surface.h"
#include "Platform/Input.h"
#include "Platform/BattleLayer.h"
#include "../../src/Platform/Host.h"
#include "../../src/Platform/System.h"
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
#include <fstream>
#include <string>
using namespace platform::window;

namespace {
using platform::GraphicsFilter;
void check(bool value,const char* what) {
    if(!value) { std::fprintf(stderr,"battle canvas: %s (%s)\n",what,SDL_GetError()); std::exit(1); }
}
struct Temp {
    std::string path;
    Temp() {
        std::string pattern=(std::filesystem::temp_directory_path()/"homm3-battle-canvas-XXXXXX").string();
        if(char* p=::mkdtemp(pattern.data())) path=p;
    }
    ~Temp() { std::error_code ignored; if(!path.empty()) std::filesystem::remove_all(path,ignored); }
};
using RGB=std::array<u8,3>;
bool matches(RGB pixel, RGB ideal) {
    for(size_t c=0;c<3;++c)
        if(std::abs(static_cast<int>(pixel[c])-ideal[c])>28) return false;
    return true;
}
RGB read(SDL_Renderer* renderer,bool gpu,float sx,float sy) {
    SDL_FRect viewport{};
    i32 ow=0,oh=0;
    check(SDL_GetRenderLogicalPresentationRect(renderer,&viewport)
        && SDL_GetRenderOutputSize(renderer,&ow,&oh),"actual logical output rectangle");
    const float fx=sx/width(),fy=sy/height();
    if(gpu) {
        auto readPixel=reinterpret_cast<PFNGLREADPIXELSPROC>(SDL_GL_GetProcAddress("glReadPixels"));
        check(readPixel!=nullptr,"GL readPixels");
        std::array<u8,4> px{};
        readPixel(static_cast<i32>(viewport.x+viewport.w*fx),oh-1-static_cast<i32>(viewport.y+viewport.h*fy),1,1,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
        return {px[0],px[1],px[2]};
    }
    SDL_Surface* image=SDL_RenderReadPixels(renderer,nullptr);
    check(image!=nullptr,"software readback");
    const bool full=image->w==ow && image->h==oh;
    i32 x=static_cast<i32>((full?viewport.x:0)+(full?viewport.w:image->w)*fx);
    i32 y=static_cast<i32>((full?viewport.y:0)+(full?viewport.h:image->h)*fy);
    u8 r=0,g=0,b=0,a=0;
    check(SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a),"software sample");
    SDL_DestroySurface(image);
    return {r,g,b};
}
void frame(SDL_Renderer* renderer,bool gpu,bool extended) {
    check(height()==(extended?kBattleHeight:kHeight),"expected physical height");
    markDirty(width()*height());
    check(drawForTest(),"actual presentation draw");
    // Sample interior points within the offscreen EGL drawable; its
    // reported fullscreen extent may exceed the drawable near outer edges.
    for(float x : {width()/4.0f,width()/3.0f}) {
        check(matches(read(renderer,gpu,x,150),{255,0,0}),"top legacy board remains red");
        check(matches(read(renderer,gpu,x,575),{0,255,0}),"original lower rows remain green");
        if(extended)
            check(matches(read(renderer,gpu,x,632),{0,0,255}),"new band actually rendered blue");
    }
    check(SDL_RenderPresent(renderer),"present after readback");
}
void eventAt(SDL_Renderer* renderer,SDL_Window* win,i32 expectedY) {
    float wx=0,wy=0;
    check(SDL_RenderCoordinatesToWindow(renderer,margin()+400.0f,static_cast<float>(expectedY),&wx,&wy),"convert logical extended point");
    SDL_Event e{};
    e.type=SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID=SDL_GetWindowID(win);
    e.motion.x=wx-0.5f; e.motion.y=wy-0.5f;
    check(SDL_PushEvent(&e),"push SDL motion");
    e={}; e.type=SDL_EVENT_MOUSE_BUTTON_DOWN; e.button.windowID=SDL_GetWindowID(win);
    e.button.button=SDL_BUTTON_LEFT; e.button.down=true;
    e.button.x=wx-0.5f; e.button.y=wy-0.5f;
    check(SDL_PushEvent(&e),"push SDL press");
    e.type=SDL_EVENT_MOUSE_BUTTON_UP; e.button.down=false;
    check(SDL_PushEvent(&e),"push SDL release");
    e={}; e.type=SDL_EVENT_MOUSE_WHEEL; e.wheel.windowID=SDL_GetWindowID(win);
    e.wheel.y=1; e.wheel.mouse_x=wx-0.5f; e.wheel.mouse_y=wy-0.5f;
    check(SDL_PushEvent(&e),"push SDL wheel");
    bool moved=false,down=false,up=false,wheel=false;
    for(int i=0;i<100&&!(up&&wheel);++i) {
        platform::InputEvent actual{};
        // Host event pumping is intentionally throttled. A tight empty
        // loop can finish before the next pump on fast SDL backends.
        if(!pollInput(actual)) { SDL_Delay(1); continue; }
        if(actual.kind==platform::inputPointerMove && std::abs(actual.y-expectedY)<=1) moved=true;
        if(actual.kind==platform::inputLeftDown) {
            check(std::abs(actual.y-expectedY)<=1 && std::abs(actual.x-400)<=1,"actual SDL press maps through height");
            down=true;
        }
        if(actual.kind==platform::inputPointerWheel) {
            check(std::abs(actual.y-expectedY)<=1 && actual.wheelSteps==1,"actual extended SDL wheel");
            wheel=true;
        }
        if(actual.kind==platform::inputLeftUp) {
            check(std::abs(actual.y-expectedY)<=1,"actual SDL release maps through height");
            up=true;
        }
    }
    check(moved&&down&&up&&wheel,"extended pointer/mouse events reach game");
}
// An actual 1920x1200 viewport reproduces the user's screenshot. A
// legacy 960x600 source becomes 1028x643 in Auto, but the battle's
// panel and board remain one fixed central 800-wide content rectangle.
void autoBattle(SDL_Renderer* renderer,SDL_Window* win){
    check(SDL_SetWindowSize(win,1920,1200),"resize physical viewport to user screenshot");
    SDL_SyncWindow(win);SDL_PumpEvents();SDL_Delay(15);
    i32 ow=0,oh=0;
    check(SDL_GetRenderOutputSize(renderer,&ow,&oh)&&ow==1920&&oh==1200,"actual 1920x1200 output");
    check(marginForHeight(1920,1200,kHeight)==80&&marginForHeight(1920,1200,kBattleHeight)==114,
          "exact 960/1028 legacy and battle Auto widths");
    check(platform::setGraphicsWidthSetting(0),"select Auto");takeMargin();
    check(width()==960&&height()==kHeight&&margin()==80,"legacy Auto source");
    const i32 legacy=width(),oldMargin=margin();
    const auto pattern=[](int x,int y){return static_cast<u16>(0x2104+((x*5+y*11)&0x3fff));};
    for(int y=0;y<kHeight;++y)for(int x=0;x<legacy;++x)screen()[y*legacy+x]=pattern(x-oldMargin,y);
    auto back=platform::createSurface(legacy,kHeight);
    auto old=platform::surfacePixels(back);
    for(int y=0;y<kHeight;++y)std::copy_n(screen()+y*legacy,legacy,reinterpret_cast<u16*>(old.pixels)+y*old.pitch/2);
    const int planned=platform::windowWidthForHeight(kBattleHeight);
    check(planned==1028,"plan battle width before back buffer allocation");
    auto next=platform::createSurface(planned,kBattleHeight);
    const int dx=(planned-legacy)/2;
    RECT sr{0,0,legacy,kHeight},dr{dx,0,dx+legacy,kHeight};
    platform::blitSurface(next,dr,back,sr);
    check(platform::setGraphicsFilter(GraphicsFilter::Fsr),"requested FSR Auto");
    const auto before=lastPresentedPictureTime();
    check(platform::setWindowHeight(kBattleHeight,planned),"atomic Auto width and height");
    check(lastPresentedPictureTime()==before,"no incomplete frame presented");
    check(width()==1028&&height()==643&&margin()==114&&!marginWaits(),"actual Auto combat geometry");
    for(int y:{0,100,555,599})for(int x:{0,1,400,798,799})
        check(screen()[y*width()+margin()+x]==pattern(x,y),"centered front rows preserved");
    auto now=platform::surfacePixels(next);
    check(now.width==1028&&now.height==643,"planned back buffer matches front");
    for(int y:{0,100,555,599})for(int x:{0,1,400,798,799})
        check(reinterpret_cast<u16*>(now.pixels)[y*now.pitch/2+margin()+x]==pattern(x,y),"centered back rows preserved");
    SDL_FRect viewport{};
    check(SDL_GetRenderLogicalPresentationRect(renderer,&viewport),"actual Auto combat viewport");
    check(viewport.x<=1.5f&&viewport.y<=1.5f&&viewport.w>=1917.f&&viewport.h>=1199.f,
          "no 64px letterbox bars");
    std::printf("Auto combat: %dx%d source, actual viewport %.2f %.2f %.2f %.2f on 1920x1200\n",width(),height(),viewport.x,viewport.y,viewport.w,viewport.h);
    // An actual overlay using the production BattlePass: leather remains
    // outside BOTH the board and panel, never painted as clickable UI.
    constexpr u16 leather=0x49a4,board=0xf800;
    std::fill_n(screen(),width()*height(),leather);
    for(int y=0;y<battlelayer::board;++y)std::fill_n(screen()+y*width()+margin(),800,board);
    struct CentralScreen {
        u16* GetMap(int x,int y)const{return screen()+y*width()+margin()+x;}
    } centered;
    auto& layer=battlelayer::panel();layer.begin(&centered,battlelayer::Geometry{800,0});
    layer.fill({0,0,battlelayer::W,battlelayer::H},0xff0000ff);
    markDirty(width()*height());check(drawForTest(),"actual centered BattlePass presentation");
    check(matches(read(renderer,false,margin()-8,100),{74,52,33})&&
          matches(read(renderer,false,margin()-8,600),{74,52,33}),"left decorative margin outside board and panel");
    check(matches(read(renderer,false,margin()+808,100),{74,52,33})&&
          matches(read(renderer,false,margin()+808,600),{74,52,33}),"right decorative margin outside board and panel");
    check(matches(read(renderer,false,margin()+10,100),{255,0,0})&&
          matches(read(renderer,false,margin()+10,600),{0,0,255}),"same central field and panel left edge");
    check(matches(read(renderer,false,margin()+790,100),{255,0,0})&&
          matches(read(renderer,false,margin()+790,600),{0,0,255}),"same central field and panel right edge");
    eventAt(renderer,win,632);layer.clear();
    // The map's future width can change while combat owns its stable
    // dimensions, but the old 960px allocation returns first.
    check(SDL_SetWindowSize(win,1800,1200),"resize host during combat");SDL_SyncWindow(win);SDL_PumpEvents();SDL_Delay(10);
    check(platform::setGraphicsWidthSetting(0),"queue new legacy Auto width");
    check(!marginWaits()&&width()==1028,"no geometry drift during active battle");
    // Direct scenario handoff: publish no map or black/partial frame even
    // though the old buffer/texture dimensions must return during cleanup.
    const auto shownBefore=lastPresentedPictureTime();
    static int presented=0;presented=0;
    platform::system::pictureShown=[] {++presented;};
    platform::holdScenePresentation(true);
    check(platform::setWindowHeight(kHeight,platform::windowWidthForHeight(kHeight)),"return exact legacy canvas");
    check(width()==960&&margin()==80&&height()==600&&marginWaits(),"old map width restored, pending resize retained");
    check(platform::surfacePixels(back).width==960&&platform::surfacePixels(back).height==600,"original map back buffer unchanged");
    std::fill_n(screen(),width()*height(),0x07e0);markDirty(width()*height());
    SDL_Delay(6);present();
    check(!presented&&lastPresentedPictureTime()==shownBefore,"no map frame submitted during handoff");
    takeMargin();check(width()==900&&height()==600,"deferred new Auto width applies only after battle");
    SDL_Delay(6);present();
    check(!presented&&lastPresentedPictureTime()==shownBefore,"no partial resize frame submitted");
    std::fill_n(screen(),width()*height(),0x001f);markDirty(width()*height());
    platform::holdScenePresentation(false);
    for(int attempt=0;attempt<40&&!presented;++attempt){ SDL_Delay(5);present(); }
    check(presented==1&&lastPresentedPictureTime()!=shownBefore,"only complete destination submitted");
    SDL_Delay(5);present();check(presented==1,"clean destination not repeatedly presented");
    platform::system::pictureShown=nullptr;
    std::puts("Direct scene handoff: 0 intermediate presents, 1 complete destination");
    platform::releaseSurface(next);platform::releaseSurface(back);
}
void bmpHeight(const std::string& path,i32 expected) {
    check(saveScreen(path),"save actual source BMP");
    std::ifstream file(path,std::ios::binary);
    file.seekg(22);
    std::array<u8,4> bytes{};
    file.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
    check(file.good() && (bytes[0]+256*bytes[1]+65536*bytes[2]+16777216*bytes[3])==expected,"BMP height");
}
}
int main(int argc,char** argv) {
    const char* driver=argc>1?argv[1]:"opengles2";
    const bool gpu=std::strcmp(driver,"software")!=0;
    const bool recorded=argc>2 && std::strcmp(argv[2],"recorded")==0;
    Temp tmp;
    check(!tmp.path.empty(),"temp directory");
    setenv("HOMM3_DATA",tmp.path.c_str(),1);
    setenv("HOMM3_USER_DATA",(tmp.path+"/user").c_str(),1);
    if(recorded) unsetenv("HOMM3_INPUT_RECORD");
    else setenv("HOMM3_INPUT_RECORD","off",1);
    setenv("HOMM3_SCREEN_WIDTH","800",1);
    setenv("HOMM3_SCALE","nearest",1);
    unsetenv("HOMM3_INPUT_REPLAY");
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,driver,SDL_HINT_OVERRIDE);
    if(!platform::host::startup()) return 77;
    platform::WindowSetup setup{}; setup.title="Battle canvas regression"; setup.fullScreen=gpu && !recorded && !(argc>2 && std::strcmp(argv[2],"native")==0);
    if(!platform::openWindow(setup)) { platform::host::shutdown(); return 77; }
    int count=0; SDL_Window** wins=SDL_GetWindows(&count);
    SDL_Window* win=count==1?wins[0]:nullptr;
    SDL_free(wins);
    SDL_Renderer* renderer=win?SDL_GetRenderer(win):nullptr;
    if(!renderer || std::strcmp(SDL_GetRendererName(renderer),driver)!=0) { platform::host::shutdown(); return 77; }
    platform::ColorMasks masks{};
    platform::Surface front=platform::openScreen(&masks);
    if(argc>2&&std::strcmp(argv[2],"auto")==0) {
        autoBattle(renderer,win);
        platform::releaseSurface(front);platform::host::shutdown();
        std::puts("Auto height-adjusted source, centered panel, preserved legacy buffer and input passed");
        return 0;
    }
    if(recorded) {
        check(std::filesystem::exists(tmp.path+"/user/sessions"),"session logging actually enabled");
        check(platform::setGraphicsFilter(GraphicsFilter::Fsr),"recorded FSR filter");
        for (bool extended:{false,true,false}) {
            std::fill_n(screen(),width()*height(),0xf800);
            markDirty(width()*height());
            SDL_Delay(25); // pending frame is eligible for an immediate real present
            const auto before=lastPresentedPictureTime();
            platform::host::log("recorded resize: pending dirty frame");
            check(lastPresentedPictureTime()==before,"session logging cannot present a frame");
            check(platform::setWindowHeight(extended?kBattleHeight:kHeight),"recorded resize with a pending frame");
            check(lastPresentedPictureTime()==before,"height transaction cannot present midway");
            if (extended)
                std::fill_n(screen()+width()*kHeight,width()*(height()-kHeight),0x001f);
            check(drawForTest(),"complete geometry is renderable");
            check(SDL_RenderPresent(renderer),"present complete framebuffer");
        }
        platform::releaseSurface(front);
        platform::host::shutdown();
        std::puts("Recorded dirty-frame FSR resize: logging remains passive and both canvas sizes render");
        return 0;
    }
    check(!platform::setWindowHeight(700),"invalid source height rejected");
    for(i32 sourceWidth:{800,960,1060}) {
#if HOMM3_WIDE_SCREEN
        check(platform::setGraphicsWidthSetting(sourceWidth),"choose width");
        takeMargin();
#else
        if(sourceWidth!=800) continue;
#endif
        check(width()==sourceWidth && height()==kHeight,"legacy source extents");
        auto previous=platform::surfacePixels(front);
        check(previous.width==sourceWidth&&previous.height==kHeight,"front surface legacy measurement");
        for(const auto filter:{GraphicsFilter::Linear,GraphicsFilter::Fsr,GraphicsFilter::PixelArt,GraphicsFilter::Nearest}) {
            check(platform::setGraphicsFilter(filter),"initial requested filter");
            std::fill_n(screen(),width()*556,0xf800);
            std::fill_n(screen()+width()*556,width()*(kHeight-556),0x07e0);
            frame(renderer,gpu,false);
            {
                platform::GraphicsFilterPreview preview;
                check(preview.active() && !platform::setWindowHeight(kBattleHeight),"active preview blocks height rebuild");
                check(preview.cancel(),"preview cancel");
            }
            SDL_Event stale{};
            stale.type=SDL_EVENT_MOUSE_BUTTON_DOWN; stale.button.windowID=SDL_GetWindowID(win);
            stale.button.button=SDL_BUTTON_LEFT; stale.button.x=200; stale.button.y=200;
            check(SDL_PushEvent(&stale),"old-geometry event queued");
            check(platform::setWindowHeight(kBattleHeight),"enter battle height");
            // Give the actual host event pump time to run before deciding
            // the old press was discarded. Release the stale physical
            // button as well, if a backend tracked it as held.
            platform::InputEvent old{};
            for (int pump=0;pump<10;++pump) {
                while(pollInput(old))
                    check(old.kind!=platform::inputLeftDown,"old-space press discarded");
                SDL_Delay(1);
            }
            stale.type=SDL_EVENT_MOUSE_BUTTON_UP; stale.button.down=false;
            check(SDL_PushEvent(&stale),"old-space release");
            for (int pump=0;pump<10;++pump) {
                while(pollInput(old))
                    check(old.kind!=platform::inputLeftDown,"old release cannot click");
                SDL_Delay(1);
            }
            check(width()==sourceWidth && !marginWaits(),"width unchanged and adoption deferred");
            check(platform::graphicsFilter()==filter,"requested filter retained");
            auto extended=platform::surfacePixels(front);
            check(extended.width==sourceWidth&&extended.height==kBattleHeight&&extended.pitch==width()*2,"front measures actual extended canvas");
            check(screen()[10*width()+10]==0xf800 && screen()[575*width()+10]==0x07e0,"top rows preserved at height switch");
            check(screen()[632*width()+10]==0,"new rows initially blank");
            std::fill_n(screen()+width()*kHeight,width()*(kBattleHeight-kHeight),0x001f);
            frame(renderer,gpu,true);
            eventAt(renderer,win,632);
            bmpHeight(tmp.path+"/extended.bmp",kBattleHeight);
            {
                platform::GraphicsFilterPreview preview;
                check(preview.active() && preview.preview(GraphicsFilter::Nearest),"live filter preview extended");
                frame(renderer,gpu,true);
                check(!platform::setWindowHeight(kHeight),"no height switch during preview");
                check(preview.cancel(),"restore extended filter");
            }
            frame(renderer,gpu,true);
#if HOMM3_WIDE_SCREEN
            const i32 pendingWidth=sourceWidth==800?960:800;
            check(platform::setGraphicsWidthSetting(pendingWidth),"stage width under combat");
            takeMargin();
            check(width()==sourceWidth && !marginWaits(),"width remains deferred throughout battle");
#endif
            check(platform::setWindowHeight(kHeight),"return legacy height");
#if HOMM3_WIDE_SCREEN
            check(marginWaits(),"pending width survives return");
            check(platform::setGraphicsWidthSetting(sourceWidth),"reset test width preference");
#endif
            check(width()==sourceWidth && height()==kHeight && platform::pointerPosition().y<kHeight,"legacy dimensions and pointer clamp");
            check(platform::surfacePixels(front).height==kHeight,"front remeasures legacy");
            frame(renderer,gpu,false);
        }
        bmpHeight(tmp.path+"/legacy.bmp",kHeight);
    }
    platform::releaseSurface(front);
    platform::host::shutdown();
    std::puts("Battle canvas: repeated 600/643/600, source width, pixel readback, input, preview and BMP pass");
}
