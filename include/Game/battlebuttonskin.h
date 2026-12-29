// Shared by live game, diagnostic and captured-frame comparison. Preserve
// every source pixel; never classify, cut or tile a baked glyph.
#pragma once
#include "Platform/BattleLayer.h"
#include "Game/nativesprite.h"
#include "Game/nativebitmap.h"
#include <array>
namespace battlebutton {
using uilayout::Rect;
constexpr Rect fitWhole(Rect source,Rect content) {
    if(source.width<=0||source.height<=0||content.width<=0||content.height<=0)return {content.x,content.y,0,0};
    i32 w=content.width,h=content.height;
    if(static_cast<i64>(w)*source.height>static_cast<i64>(h)*source.width)
        w=std::max<i32>(1,h*source.width/source.height);
    else h=std::max<i32>(1,w*source.height/source.width);
    return uilayout::anchor(content,w,h,uilayout::Align::Center,uilayout::Align::Center);
}
// Measured broad glyphs (swords, book) are slightly narrower in HotA.
// Preserve native aspect for every resource, not a distorted extraction.
constexpr bool broad(int slot) {return slot==3||slot==5;}
constexpr Rect artworkBox(Rect cell,bool design,int slot=-1) {
    auto r=uilayout::anchor(cell,design?(broad(slot)?80:84):(broad(slot)?44:46),
                              design?(broad(slot)?60:63):(broad(slot)?33:35),
                              uilayout::Align::Center,uilayout::Align::Center);
    // Leave more air beneath the shield and hourglass, as measured.
    if(design)r.y-=std::clamp(r.y-cell.y-1,0,2);
    return r;
}
inline u16 median(std::vector<u16> values) {
    const auto mid=values.size()/2;
    std::array<std::vector<int>,3> channels;
    for(auto v:values){channels[0].push_back((v>>11)&31);channels[1].push_back((v>>5)&63);channels[2].push_back(v&31);}
    for(auto& c:channels)std::nth_element(c.begin(),c.begin()+mid,c.end());
    return static_cast<u16>(channels[0][mid]<<11|channels[1][mid]<<5|channels[2][mid]);
}
// The fitted bitmap carries its native raised and shadowed edge. Extend
// only the surrounding edge colour into spare cell pixels, rather than
// placing a second framed picture on a brown moat. The edge uses a
// robust median per side; it cannot reproduce an edge-touching glyph's
// shape. No original pixel inside the fitted raster is changed.
constexpr u16 shade565(u16 c,int percent) {
    const int r=std::min(31,int((c>>11)&31)*percent/100);
    const int g=std::min(63,int((c>>5)&63)*percent/100);
    const int b=std::min(31,int(c&31)*percent/100);
    return static_cast<u16>(r<<11|g<<5|b);
}
// An unsupported slot is a recessed inactive field, not a black hole,
// clickable action or borrowed icon. This uses the same native material.
inline void emptyCell(Bitmap16Bit& dest,Rect cell) {
    for(int y=cell.y;y<cell.y+cell.height;++y)for(int x=cell.x;x<cell.x+cell.width;++x) {
        auto* p=dest.GetMap(x,y);*p=shade565(*p,78);
    }
    constexpr u16 top=0x9cb1,shadow=0x1882;
    dest.FillRect(cell.x,cell.y,cell.width,1,top);
    dest.FillRect(cell.x,cell.y,1,cell.height,shade565(top,70));
    dest.FillRect(cell.x,cell.y+cell.height-1,cell.width,1,shadow);
    dest.FillRect(cell.x+cell.width-1,cell.y,1,cell.height,shadow);
}
inline void joinEdges(Bitmap16Bit& dest,Rect fit,Rect cell) {
    std::vector<u16> top,bottom,left,right;
    for(int x=fit.x;x<fit.x+fit.width;++x) {
        top.push_back(*dest.GetMap(x,fit.y));bottom.push_back(*dest.GetMap(x,fit.y+fit.height-1));
    }
    for(int y=fit.y;y<fit.y+fit.height;++y) {
        left.push_back(*dest.GetMap(fit.x,y));right.push_back(*dest.GetMap(fit.x+fit.width-1,y));
    }
    const u16 t=median(top),b=median(bottom),l=median(left),r=median(right);
    for(int y=cell.y;y<cell.y+cell.height;++y)
        for(int x=cell.x;x<cell.x+cell.width;++x) {
            if(fit.contains(x,y))continue;
            // Corners use native top/bottom colour; no independent border
            // or gold stroke is drawn around the content.
            // A narrow relief transition rather than a broad flat
            // grey/black bar. At the joint use the actual edge hue;
            // toward the shared rail darken the lit side and lift the
            // shadow very slightly, preserving its native hue.
            u16 color;
            if(y<fit.y)color=shade565(t,std::max(52,100-26*(fit.y-y)));
            else if(y>=fit.y+fit.height)color=shade565(b,std::min(170,100+14*(y-(fit.y+fit.height)+1)));
            else if(x<fit.x)color=shade565(l,std::max(55,100-23*(fit.x-x)));
            else color=shade565(r,std::min(155,100+13*(x-(fit.x+fit.width)+1)));
            *dest.GetMap(x,y)=color;
        }
}
template<class Read> inline bool paintFrame(int w,int h,Read read,Bitmap16Bit& dest,Rect cell,bool design,int slot) {
    if(w<=0||h<=0||cell.width<=0||cell.height<=0||cell.x<-dest.GetMargin()||cell.y<0||
       cell.x+cell.width>dest.GetWidth()+dest.GetMargin()||cell.y+cell.height>dest.GetHeight())return false;
    const auto fit=fitWhole({0,0,w,h},artworkBox(cell,design,slot));
    if(fit.width<=0||fit.height<=0)return false;
    nativesprite::scaleCoverage(w,h,fit,read,
        [&](int x,int y){return *dest.GetMap(x,y);},
        [&](int x,int y,u16 c){*dest.GetMap(x,y)=c;});
    joinEdges(dest,fit,cell);
    return true;
}
inline bool draw(const CSprite* sprite,i32 state,Bitmap816* leather,Bitmap16Bit* dest,
                 Rect cell, bool design=false,int slot=-1)
{
    if(!dest||cell.width<=0||cell.height<=0||cell.x<-dest->GetMargin()||cell.y<0||
       cell.x+cell.width>dest->GetWidth()+dest->GetMargin()||cell.y+cell.height>dest->GetHeight())return false;
    if(leather)drawFittedNativeBitmap(leather,dest,{cell.x,cell.y,cell.width,cell.height},0,0);
    if(!sprite) {
        // A clearly inactive slot, not a fake action. Its neutral bevel is
        // shared with the group but no unsupported action is introduced.
        emptyCell(*dest,cell);
        return true;
    }
    if(state<0||state>=sprite->GetNumFrames())return false;
    const int w=sprite->GetWidth(),h=sprite->GetHeight();
    if(w<=0||h<=0)return false;
    std::vector<u16> black(static_cast<size_t>(w)*h,0),white(black.size(),0xffff);
    sprite->DrawInterface(state,0,0,w,h,black.data(),0,0,w,h,w*2,false);
    sprite->DrawInterface(state,0,0,w,h,white.data(),0,0,w,h,w*2,false);
    return paintFrame(w,h,[&](int x,int y){const auto i=y*w+x;return nativesprite::Pixel{black[i],black[i]==white[i]};},
                     *dest,cell,design,slot);
}
}
