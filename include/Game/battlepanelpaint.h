#pragma once
#include "Game/battlebuttonskin.h"
#include "Game/battlecomponents.h"
#include "Game/combatstyle.h"
#include "font.h"
#include <cstdio>

// Shared production rasterization. The caller supplies the actual battle
// entry or a representative diagnostic entry; geometry and rendering do
// not know which. A complete native DEF remains indivisible.
namespace battlepaint {
using uilayout::Rect;
struct Card {
    int frame=0,count=0,round=0,hp=0,maxHp=0;
    u16 team=0;
    bool current=false;
    const char* roundLabel="Round";
    const char* fallback=nullptr;
};
inline void text(Bitmap16Bit& tile,font* face,const char* value,Rect area,font::TColor color) {
    if(!face||!value||!*value||area.width<=0||area.height<=0)return;
    // Render one complete native text line before fitting. A small panel
    // box is not an appropriate clipping region for an unscaled font.
    // The previous 15px logical round box could omit a taller MEDFONT
    // digit entirely. Size the temporary raster from actual font metrics.
    const int w=std::max(1,face->LongestLineWidth(value)+2),h=std::max<int>(1,face->fs.height+2);
    Bitmap16Bit a(w,h),b(w,h);
    a.FillRect(0,0,w,h,0);b.FillRect(0,0,w,h,0xffff);
    for(auto* image:{&a,&b})
        face->DrawBoundedString(value,image,0,0,w,h,color,font::CENTER_JUSTIFIED|font::VERT_CENTER_JUSTIFIED);
    const auto wanted=uilayout::anchor(area,std::min(area.width,battlelayer::designFor(w)),
                                       std::min(area.height,battlelayer::designFor(h)),
                                       uilayout::Align::Center,uilayout::Align::Center);
    const auto dest=battlebutton::fitWhole({0,0,w,h},wanted);
    nativesprite::scaleCoverage(w,h,dest,
        [&](int x,int y){auto p=*a.GetMap(x,y);return nativesprite::Pixel{p,p==*b.GetMap(x,y)};},
        [&](int x,int y){return *tile.GetMap(x,y);},
        [&](int x,int y,u16 c){*tile.GetMap(x,y)=c;});
}
inline void begin(battlelayer::Layer& layer,Bitmap16Bit& screen,Bitmap816* leather,battlelayer::Geometry g) {
    drawFittedNativeBitmap(leather,&screen,{g.origin,battlelayer::board,g.width,battlelayer::nativeH+battlelayer::topClear},0,0);
    layer.begin(&screen,g);
}
inline bool buttonTile(battlelayer::Layer& layer,int slot,const CSprite* sprite,int frame,Bitmap816* leather) {
    const auto r=layer.geometry.gridCell(slot);
    std::vector<u32> components;
    if(battlecomponents::drawFromLocal(sprite,slot,frame,r.width,r.height,leather,components))
        return layer.artworkArgb(components,r);
    // Unknown/modified source editions or any failed extraction retain
    // the complete original protected whole-frame path from V24.
    Bitmap16Bit tile(r.width,r.height);
    if(!battlebutton::draw(sprite,frame,leather,&tile,{0,0,r.width,r.height},true,slot))return false;
    layer.artwork(tile,r);
    return true;
}
// The portrait occupies the entire independently-owned 64x63 inner raster.
// A small nonuniform resize preserves the complete native portrait without
// arbitrary cropping; transparent pixels retain the real leather.
inline bool portrait(CSprite* portraits,int frame,Bitmap16Bit& tile,Rect box,int sharedW=0,int sharedH=0) {
    if(!portraits||frame<0||frame>=portraits->GetNumFrames())return false;
    const auto* f=portraits->GetFrame(0,frame);
    const int w=sharedW?sharedW:f->GetWidth(),h=sharedH?sharedH:f->GetHeight();
    if(w<=0||h<=0)return false;
    std::vector<u16> a(static_cast<size_t>(w)*h,0),b(a.size(),0xffff);
    portraits->DrawInterface(frame,0,0,w,h,a.data(),0,0,w,h,w*2,false);
    portraits->DrawInterface(frame,0,0,w,h,b.data(),0,0,w,h,w*2,false);
    nativesprite::scaleCoverage(w,h,box,
        [&](int x,int y){const auto i=y*w+x;return nativesprite::Pixel{a[i],a[i]==b[i]};},
        [&](int x,int y){return *tile.GetMap(x,y);},[&](int x,int y,u16 c){*tile.GetMap(x,y)=c;});
    return true;
}
inline void card(battlelayer::Layer& layer,int slot,Bitmap816* leather,CSprite* portraits,
                 font* countFont,font* roundFont,const Card& e) {
    if(slot<0||slot>=layer.geometry.capacity())return;
    auto r=layer.geometry.card(slot);
    Bitmap16Bit tile(r.width,r.height);
    drawFittedNativeBitmap(leather,&tile,{0,0,r.width,r.height},0,0);
    if(e.round) {
        char number[16];std::snprintf(number,sizeof(number),"%d",e.round);
        text(tile,roundFont?roundFont:countFont,number,{4,9,64,43},font::HEADING);
        text(tile,countFont,e.roundLabel,{4,59,64,23},font::HEADING);
    } else {
        if(portrait(portraits,e.frame,tile,{4,4,64,63})) {
            if(e.current){const auto* f=portraits->GetFrame(0,e.frame);
                portrait(portraits,1,tile,{4,4,64,63},f->GetWidth(),f->GetHeight());}
        } else text(tile,countFont,e.fallback,{4,4,64,63},font::PRIMARY);
        for(int y=75;y<95;++y)for(int x=4;x<68;++x) {
            auto* px=tile.GetMap(x,y);*px=combatstyle::playerLeather(*px,e.team);
        }
        char number[16];
        if(e.count>=1000000)std::snprintf(number,sizeof(number),"%dm",e.count/1000000);
        else if(e.count>=10000)std::snprintf(number,sizeof(number),"%dk",e.count/1000);
        else std::snprintf(number,sizeof(number),"%d",e.count);
        text(tile,countFont,number,{4,75,64,20},font::WHITE);
    }
    layer.artwork(tile,r);
    const u32 edge[]={0xff110e09,0xffb79c60,0xffd1b570,0xffc2ae77};
    layer.trim(r,edge);
    layer.fill({r.x+4,95,64,1},0xffc5b67d);
    if(!e.round)layer.health(slot,combatstyle::healthWidth(e.hp,e.maxHp,64));
}
inline void log(battlelayer::Layer& layer, Bitmap816* leather,font* face,const char* value) {
    const auto r=layer.geometry.logBox();
    Bitmap16Bit tile(r.width,r.height);
    drawFittedNativeBitmap(leather,&tile,{0,0,r.width,r.height},0,0);
    text(tile,face,value,{6,5,r.width-12,r.height-10},font::PRIMARY);
    layer.artwork(tile,r);layer.logTrim();
}
}
