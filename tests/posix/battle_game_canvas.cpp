// Exercise actual game buffer references and the scene switch, not just SDL.
#include "bitmap16.h"
#include "mousemgr.h"
#include "screen.h"
#include "winmgr.h"
#include "wingraph.h"
#include "Platform/Window.h"
#include "Platform/Surface.h"
#include "../../src/Platform/Host.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace {
void check(bool ok,const char* what) {
    if(!ok) { std::fprintf(stderr,"battle game canvas: %s\n",what); std::exit(1); }
}
}
int main() {
    // The alternate-main runner gives this fixture a disposable working dir.
    const std::string cwd=std::filesystem::current_path().string();
    setenv("HOMM3_DATA",cwd.c_str(),1);
    setenv("HOMM3_USER_DATA",(cwd+"/user").c_str(),1);
    setenv("HOMM3_INPUT_RECORD","off",1);
    setenv("HOMM3_SCREEN_WIDTH","960",1);
    setenv("HOMM3_SCALE","nearest",1);
    unsetenv("HOMM3_INPUT_REPLAY");
    check(platform::host::startup(),"platform startup");
    platform::WindowSetup setup{};
    setup.title="Battle game canvas fixture";
    check(platform::openWindow(setup),"open asset-free window");
    heroWindowManager manager;
    mouseManager mouse;
    gpWindowManager=&manager;
    gpMouseManager=&mouse;
    manager.screenBitmap=new Bitmap16Bit(0,0);
    manager.status=baseManager::STATUS_ACTIVE;
    mouse.Reset();
    InitGraphics();
    check(canvasHeight()==SCREEN_HEIGHT && canvasWidth()==960,"legacy dimensions");
    const auto legacy=lpBackBuffer;
    const auto pixels=platform::surfacePixels(legacy);
    check(pixels.height==SCREEN_HEIGHT && pixels.width==canvasWidth(),"legacy backbuffer actual dimensions");
    auto* original=pixels.pixels;
    const i32 w=canvasWidth(),margin=screenMargin();
    for(i32 y=0;y<SCREEN_HEIGHT;++y)
        for(i32 x=0;x<w;++x) original[y*w+x]=static_cast<u16>((x*13+y*61)&0xffff);
    check(InitWin.GetMap()==original+margin && manager.screenBitmap->GetMap()==original+margin,"both legacy references");
    for(int cycle=0;cycle<3;++cycle) {
        check(manager.SetBattleCanvas(true),"enter visible combat extent");
        check(canvasHeight()==platform::kBattleCanvasHeight && canvasWidth()==w,"battle geometry");
        check(lpBackBuffer!=legacy,"independent extended backbuffer");
        const auto expanded=platform::surfacePixels(lpBackBuffer);
        check(expanded.height==platform::kBattleCanvasHeight && InitWin.GetHeight()==expanded.height
              && manager.screenBitmap->GetHeight()==expanded.height,"game references actual extended dimensions");
        check(InitWin.GetMap()==expanded.pixels+margin && manager.screenBitmap->GetMap()==expanded.pixels+margin,"extended references rebound");
        check(std::equal(original,original+w*SCREEN_HEIGHT,expanded.pixels),"entire legacy canvas incl margins retained");
        check(std::all_of(expanded.pixels+w*SCREEN_HEIGHT,expanded.pixels+w*expanded.height,
            [](u16 v){return v==0;}),"new band initially blank");
        // Writes through the actual engine bitmap to the final row go to
        // the enlarged buffer and present through the physical front.
        manager.screenBitmap->FillRect(10,600,30,64,0xf800);
        RECT region{10,600,40,664};
        RobAppBlit(&region);
        const auto front=platform::surfacePixels(lpFrontBuffer);
        check(front.height==platform::kBattleCanvasHeight && front.pixels[663*w+margin+20]==0xf800,
              "actual game blit reaches last battle row");
        manager.screenBitmap->FillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,0);
        check(original[margin+20]==static_cast<u16>((margin+20)*13),"battle cannot modify saved map buffer");
        check(manager.SetBattleCanvas(false),"restore legacy extent");
        check(lpBackBuffer==legacy && platform::surfacePixels(lpBackBuffer).pixels==original,
              "no-allocation restore uses exact original surface");
        check(canvasHeight()==SCREEN_HEIGHT && platform::surfacePixels(lpFrontBuffer).height==SCREEN_HEIGHT
              && InitWin.GetHeight()==SCREEN_HEIGHT && manager.screenBitmap->GetHeight()==SCREEN_HEIGHT,
              "all restored dimensions legacy");
        check(InitWin.GetMap()==original+margin && manager.screenBitmap->GetMap()==original+margin,
              "original game references restored");
        for(i32 y=0;y<SCREEN_HEIGHT;++y)
            for(i32 x=0;x<w;++x) check(original[y*w+x]==static_cast<u16>((x*13+y*61)&0xffff),"entire legacy canvas unchanged");
    }
    manager.Close();
    CleanUpWinGraphics();
    gpWindowManager=nullptr;
    gpMouseManager=nullptr;
    platform::host::shutdown();
    std::puts("Actual game backbuffer and both Bitmap16Bit references, final battle row blit, exact legacy restoration passed");
}
