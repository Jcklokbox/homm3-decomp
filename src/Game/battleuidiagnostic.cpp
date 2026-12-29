#include "Game/battleuidiagnostic.h"
#include "Game/battlebuttonskin.h"
#include "Game/queuecard.h"
#include "resourcemanager.h"
#include "font.h"
#include "csprite.h"
#include <SDL3/SDL.h>
#include <array>
#include <cstdio>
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
}
int renderBattleUIDiagnostic(const char* output)
{
    // Exact same resource-manager path as EarlySetup, without loading
    // game state, preferences, sound, maps, or saves.
    ResourceManager::SetPath(".\\DATA\\");
    ResourceManager::SetPixelFormat(0xf800,0x07e0,0x001f);
    if(!ResourceManager::Open(true,true,nullptr)){
        std::fprintf(stderr,"Cannot read the installed Complete sprite/bitmap archives.\n");
        return 1;
    }
    std::array<CSprite*,8> sprites{};
    Bitmap816* leather=ResourceManager::GetBitmap816("diboxbck.pcx");
    bool complete=leather!=nullptr;
    for(std::size_t i=0;i<names.size();++i)if(names[i]) {
        sprites[i]=ResourceManager::GetSprite(names[i]);
        if(!sprites[i]||sprites[i]->GetNumFrames()<=0||sprites[i]->GetWidth()<=0||sprites[i]->GetHeight()<=0)complete=false;
        else std::printf("%s: %dx%d, %d frames\n",names[i],sprites[i]->GetWidth(),sprites[i]->GetHeight(),sprites[i]->GetNumFrames());
    }
    if(!complete){
        for(auto* sprite:sprites)ResourceManager::Dispose(sprite);
        ResourceManager::Dispose(leather);ResourceManager::Close();
        std::fprintf(stderr,"One or more of the seven native button resources were not loaded.\n");return 1;
    }
    // Labels are optional for a synthetic archive, always available in Complete.
    font* caption=nullptr;
    if(ResourceManager::PointToBitmapResource("smalfont.fnt")&&ResourceManager::PointToBitmapResource("game.pal"))
        caption=ResourceManager::GetFont("smalfont.fnt");
    const auto label=[&](Bitmap16Bit& b,const std::string& text,int x,int y){
        if(caption)caption->DrawString(text.c_str(),&b,x,y,font::WHITE);
    };
    // The top is the same exact design-pixel panel used by production:
    // seven actual resources, independent bounds and neutral placeholder
    // queue (no actual battle has been started).
    Bitmap16Bit native(800,bl::field+bl::nativeH);
    native.FillRect(0,0,800,native.GetHeight(),0x2104);
    drawFittedNativeBitmap(leather,&native,{0,bl::field,800,bl::nativeH},0,0);
    auto& layer=bl::panel();layer.begin(&native);
    for(int i=0;i<8;++i) {
        const auto r=bl::hitCell(i),a=bl::gridCell(i);
        if(!battlebutton::draw(sprites[i],0,leather,&native,r,false))return 1;
        Bitmap16Bit tile(a.width,a.height);
        if(!battlebutton::draw(sprites[i],0,leather,&tile,{0,0,a.width,a.height},true))return 1;
        layer.remember(&native,r);layer.artwork(tile,a);
    }
    layer.queue(15);layer.logTrim();
    layer.compose(native.GetMap(0,bl::field),native.GetPitch()/2);
    // Output one comparison PNG. Top row is final design belt; below:
    // normal / pressed / disabled / highlighted (only existing frames).
    // Each column shows the original pixel raster and the new composed box.
    constexpr int sheetW=1460,rowH=110,first=194,sheetH=first+4*rowH+12;
    Bitmap16Bit sheet(sheetW,sheetH);
    sheet.FillRect(0,0,sheetW,sheetH,0x2104);
    // The original retail texture is local-only, never shipped in our binary.
    drawFittedNativeBitmap(leather,&sheet,{0,0,sheetW,bl::H},0,0);
    for(int y=0;y<bl::H;++y)for(int x=0;x<bl::W;++x){
        const u32 px=layer.output[y*bl::W+x];
        if(px>>24)*sheet.GetMap(x,y)=static_cast<u16>((((px>>16)&255)>>3)<<11|((((px>>8)&255)>>2)<<5)|((px&255)>>3));
        else *sheet.GetMap(x,y)=*native.GetMap(bl::nx(x),bl::field+bl::ny(y));
    }
    label(sheet,"Final panel (local design raster, empty illustrative queue)",8,160);
    label(sheet,"Per button: original full frame at native size (left), fitted V21 button (right). Rows 0 normal / 1 press / 2 disabled / 3 highlight.",8,176);
    int column=0;
    for(int i=0;i<8;++i)if(sprites[i]){
        const int x=column++*208+4;
        const auto a=bl::gridCell(i);
        auto* s=sprites[i];
        for(int state=0;state<4;++state){
            const int y=first+state*rowH;
            label(sheet,std::string(names[i])+" / "+std::to_string(state),x+2,y);
            if(state>=s->GetNumFrames()){label(sheet,"Frame absent",x+3,y+32);continue;}
            Bitmap16Bit original(96,80);
            drawFittedNativeBitmap(leather,&original,{0,0,96,80},0,0);
            const auto source=uilayout::anchor({0,0,96,80},s->GetWidth(),s->GetHeight(),uilayout::Align::Center,uilayout::Align::Center);
            // Anchor clamps oversized assets. Show a complete frame even
            // when a localized resource is larger than the sheet's sample.
            if(!nativesprite::drawWhole(s,state,&original,source))return 1;
            Bitmap16Bit fitted(a.width,a.height);
            if(!battlebutton::draw(s,state,leather,&fitted,{0,0,a.width,a.height},true))return 1;
            snapshot(sheet,original,x,y+17);
            snapshot(sheet,fitted,x+106,y+17);
        }
    }
    SDL_Surface* image=SDL_CreateSurface(sheetW,sheetH,SDL_PIXELFORMAT_ARGB8888);
    bool saved=false;
    if(image){
        for(int y=0;y<sheetH;++y){
            auto* p=reinterpret_cast<u32*>(static_cast<u8*>(image->pixels)+y*image->pitch);
            for(int x=0;x<sheetW;++x)p[x]=bl::argb(*sheet.GetMap(x,y));
        }
        saved=SDL_SavePNG(image,output);SDL_DestroySurface(image);
    }
    layer.clear();
    ResourceManager::Dispose(caption);
    for(auto* sprite:sprites)ResourceManager::Dispose(sprite);
    ResourceManager::Dispose(leather);
    ResourceManager::Close();
    if(!saved){std::fprintf(stderr,"Could not write diagnostic PNG: %s\n",SDL_GetError());return 1;}
    std::printf("Local diagnostic PNG: %s\n",output);
    return 0;
}
