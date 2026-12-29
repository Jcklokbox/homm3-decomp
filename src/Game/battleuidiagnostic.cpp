#include "Game/battleuidiagnostic.h"
#include "Game/battlepanelpaint.h"
#include "Game/queuecard.h"
#include "resourcemanager.h"
#include "font.h"
#include "palette.h"
#include "csprite.h"
#include <SDL3/SDL.h>
#include "../Platform/Sdl3/BattlePass.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
namespace bl=battlelayer;
constexpr std::array<const char*,8> names{
    "icm001.def","icm002.def","icm003.def","icm004.def",nullptr,
    "icm005.def","icm006.def","icm007.def"};
void snapshot(Bitmap16Bit& sheet,const Bitmap16Bit& bitmap,int x,int y) {
    for(int row=0;row<bitmap.GetHeight();++row)
        std::copy_n(bitmap.GetMap(0,row),bitmap.GetWidth(),sheet.GetMap(x,y+row));
}
// Same final production SDL pass, at reference design scale. No map or
// battle is created. The panel contents are actual native resource frames.
SDL_Surface* present(Bitmap16Bit& native,bl::Layer& layer) {
    // Same complete host viewport as the live game. The logical panel
    // is centered inside the decorative margins, not stretched to them.
    const int w=bl::designFor(native.GetWidth()),height=bl::field+bl::nativeH;
    const int h=(height*w+native.GetWidth()/2)/native.GetWidth();
    SDL_Surface* canvas=SDL_CreateSurface(w,h,SDL_PIXELFORMAT_ARGB8888);
    if(!canvas)return nullptr;
    SDL_Renderer* renderer=SDL_CreateSoftwareRenderer(canvas);
    SDL_Surface* result=nullptr;
    SDL_Texture* base=renderer?SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STATIC,native.GetWidth(),height):nullptr;
    bl::Pass pass;
    if(base && SDL_SetRenderLogicalPresentation(renderer,native.GetWidth(),height,SDL_LOGICAL_PRESENTATION_STRETCH)
       && SDL_UpdateTexture(base,nullptr,native.GetMap(),native.GetPitch())
       && SDL_SetTextureScaleMode(base,SDL_SCALEMODE_NEAREST)
       && SDL_RenderTexture(renderer,base,nullptr,nullptr)
       && pass.draw(renderer,native.GetMap(),native.GetPitch()/2,0)) {
        const SDL_Rect crop{0,h-bl::H,w,bl::H};
        result=SDL_RenderReadPixels(renderer,&crop);
    }
    pass.close();
    if(base)SDL_DestroyTexture(base);
    if(renderer)SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(canvas);
    return result;
}
}

int renderBattleUIDiagnostic(const char* output)
{
    ResourceManager::SetPath(".\\DATA\\");
    ResourceManager::SetPixelFormat(0xf800,0x07e0,0x001f);
    if(!ResourceManager::Open(true,true,nullptr)){
        std::fprintf(stderr,"Cannot read the installed Complete sprite/bitmap archives.\n");return 1;
    }
    std::array<CSprite*,8> sprites{};
    Bitmap816* leather=ResourceManager::GetBitmap816("diboxbck.pcx");
    CSprite* portraits=ResourceManager::PointToSpriteResource("twcrport.def")?ResourceManager::GetSprite("twcrport.def"):nullptr;
    bool complete=leather&&portraits&&portraits->GetNumFrames()>2;
    for(std::size_t i=0;i<names.size();++i)if(names[i]) {
        sprites[i]=ResourceManager::GetSprite(names[i]);
        if(!sprites[i]||sprites[i]->GetNumFrames()<4||sprites[i]->GetWidth()<=0||sprites[i]->GetHeight()<=0)complete=false;
        else std::printf("%s: %dx%d, %d frames\n",names[i],sprites[i]->GetWidth(),sprites[i]->GetHeight(),sprites[i]->GetNumFrames());
    }
    if(!complete){std::fprintf(stderr,"Required native button or twcrport.def portrait resources missing.\n");return 1;}
    const auto getFont=[](const char* name)->font*{
        return ResourceManager::PointToBitmapResource(name)&&ResourceManager::PointToBitmapResource("game.pal")?ResourceManager::GetFont(name):nullptr;
    };
    font* caption=getFont("smalfont.fnt"),*count=getFont("tiny.fnt"),*round=getFont("medfont.fnt");
    TPalette16* teams=ResourceManager::PointToBitmapResource("Players.pal")?ResourceManager::GetPalette("Players.pal"):nullptr;
    int width=960;
    if(const auto* value=std::getenv("HOMM3_PREVIEW_WIDTH"))width=std::clamp(std::atoi(value),800,1200);
    const bl::Geometry g{bl::nativeW,(width-bl::nativeW)/2};
    std::printf("Logical viewport %dx%d; centered battle %d pixels, design %dx%d; %d slots; portraits %d frames; %s fonts.\n",width,bl::field+bl::nativeH,g.width,bl::designFor(width),bl::H,g.capacity(),portraits->GetNumFrames(),count&&round&&caption?"native":"unavailable");
    Bitmap16Bit native(width,bl::field+bl::nativeH);
    native.FillRect(0,0,width,native.GetHeight(),0x2104);
    drawFittedNativeBitmap(leather,&native,{0,bl::board,width,bl::nativeH+bl::topClear},0,0);
    auto& layer=bl::panel();
    battlepaint::begin(layer,native,leather,g);
    for(int i=0;i<8;++i) {
        // Disabled is one real action state; slot 4 has no action at all.
        const int state=i==5||i==0?2:0;
        if(!battlepaint::buttonTile(layer,i,sprites[i],state,leather))return 1;
        layer.copyTo(&native,g.gridCell(i));
    }
    layer.queue(g.capacity());
    for(int i=0;i<g.capacity();++i) {
        // Only actual standard town creatures, not the unused placeholder
        // frames present later in the original asset.
        constexpr int types[]={7,19,25,34,48,53,61,74,81,92,100,111,117,12,22,32,42,52,62,72};
        const int frame=2+types[i%20]%(portraits->GetNumFrames()-2);
        const auto* f=portraits->GetFrame(0,frame);
        std::printf("Slot %d: frame %d, %dx%d\n",i,frame,f->GetWidth(),f->GetHeight());
        const auto team=teams?teams->Palette[(i%3)*32+15]:combatstyle::rgb(145,60,28);
        battlepaint::Card e{frame,1+i*11,i==8?2:0,5+i%6,10,team,i==0,"Round",nullptr};
        battlepaint::card(layer,i,leather,portraits,count,round,e);
        layer.copyTo(&native,g.card(i));
    }
    battlepaint::log(layer,leather,caption,"Native preview - representative roster, no battle or save");
    layer.copyTo(&native,g.logBox());
    SDL_Surface* panel=present(native,layer);
    if(!panel){std::fprintf(stderr,"SDL production pass failed: %s\n",SDL_GetError());return 1;}
    // Actual complete panel above; all 28 full native frames and newly
    // rendered independent buttons below. No image from the reference.
    constexpr int rowH=110,first=194,sheetH=first+4*rowH+12;
    const int sheetW=bl::designFor(width);
    Bitmap16Bit sheet(sheetW,sheetH);
    sheet.FillRect(0,0,sheetW,sheetH,0x2104);
    const auto label=[&](const std::string& text,int x,int y){if(caption)caption->DrawString(text.c_str(),&sheet,x,y,font::WHITE);};
    label("Actual native panel through production SDL composition; representative roster (not a played battle).",8,160);
    label("Normal / pressed / disabled / highlighted; full source at left, complete new button at right.",8,176);
    int column=0;
    for(int i=0;i<8;++i)if(sprites[i]){
        const int x=column++*208+4;
        const auto a=g.gridCell(i);
        auto* s=sprites[i];
        for(int state=0;state<4;++state){
            const int y=first+state*rowH;
            label(std::string(names[i])+" / "+std::to_string(state),x+2,y);
            Bitmap16Bit original(96,80);
            drawFittedNativeBitmap(leather,&original,{0,0,96,80},0,0);
            const auto source=uilayout::anchor({0,0,96,80},s->GetWidth(),s->GetHeight(),uilayout::Align::Center,uilayout::Align::Center);
            if(!nativesprite::drawWhole(s,state,&original,source))return 1;
            Bitmap16Bit fitted(a.width,a.height);
            std::vector<u32> components;
            if(battlecomponents::drawFromLocal(s,i,state,a.width,a.height,leather,components)) {
                for(int yy=0;yy<a.height;++yy)for(int xx=0;xx<a.width;++xx){
                    const u32 c=components[yy*a.width+xx];
                    *fitted.GetMap(xx,yy)=static_cast<u16>(((c>>19)&31)<<11|((c>>10)&63)<<5|((c>>3)&31));
                }
            } else if(!battlebutton::draw(s,state,leather,&fitted,{0,0,a.width,a.height},true,i))return 1;
            snapshot(sheet,original,x,y+17);snapshot(sheet,fitted,x+106,y+17);
        }
    }
    SDL_Surface* image=SDL_CreateSurface(sheetW,sheetH,SDL_PIXELFORMAT_ARGB8888);
    bool saved=false;
    if(image){
        for(int y=0;y<sheetH;++y){
            auto* p=reinterpret_cast<u32*>(static_cast<u8*>(image->pixels)+y*image->pitch);
            for(int x=0;x<sheetW;++x)p[x]=bl::argb(*sheet.GetMap(x,y));
        }
        saved=SDL_BlitSurface(panel,nullptr,image,nullptr)&&SDL_SavePNG(image,output);
        SDL_DestroySurface(image);
    }
    SDL_DestroySurface(panel);layer.clear();
    for(auto* f:{caption,count,round})ResourceManager::Dispose(f);
    for(auto* s:sprites)ResourceManager::Dispose(s);
    ResourceManager::Dispose(teams);ResourceManager::Dispose(portraits);ResourceManager::Dispose(leather);
    ResourceManager::Close();
    if(!saved){std::fprintf(stderr,"Could not write diagnostic PNG: %s\n",SDL_GetError());return 1;}
    std::printf("Local diagnostic PNG: %s\n",output);return 0;
}
