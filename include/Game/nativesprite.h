#ifndef HOMM3_NATIVESPRITE_H
#define HOMM3_NATIVESPRITE_H
#include "nativespritepixels.h"
#include "bitmap16.h"
#include "csprite.h"
#include <vector>

namespace nativesprite {
// For sprites containing unique artwork, resample the entire decoded DEF
// frame exactly once, rather than using nine-slice tiling (appropriate only
// for reusable texture/bevel strips). Decode the palette first, preserve
// transparent coverage and all four bevel edges. Rasterization is local
// to the supplied arranged rectangle and cannot draw into neighboring UI.
inline bool drawWhole(const CSprite* sprite,i32 frame,Bitmap16Bit* dest,Rect box)
{
    if (!sprite || !dest || frame<0 || frame>=sprite->GetNumFrames() ||
        box.width<=0 || box.height<=0 || box.x<0 || box.y<0 ||
        box.x+box.width>dest->GetWidth()+dest->GetMargin() || box.y+box.height>dest->GetHeight())
        return false;
    const i32 w=sprite->GetWidth(),h=sprite->GetHeight();
    if(w<=0 || h<=0) return false;
    if(w==box.width && h==box.height) {
        sprite->DrawInterface(frame,0,0,w,h,dest,box.x,box.y,false);
        return true;
    }
    const auto count=static_cast<std::size_t>(w)*h;
    std::vector<u16> black(count,0),white(count,0xffff);
    sprite->DrawInterface(frame,0,0,w,h,black.data(),0,0,w,h,w*2,false);
    sprite->DrawInterface(frame,0,0,w,h,white.data(),0,0,w,h,w*2,false);
    scaleCoverage(w,h,box,
        [&](i32 x,i32 y){const auto i=static_cast<std::size_t>(y)*w+x;return Pixel{black[i],black[i]==white[i]};},
        [&](i32 x,i32 y){return *dest->GetMap(x,y);},
        [&](i32 x,i32 y,u16 color){*dest->GetMap(x,y)=color;});
    return true;
}
// Unlike the old fitted/tiled skin, this rescales each genuine bevel
// strip only once, keeps its physical thickness fixed and resamples the
// unique center artwork at one uniform scale. The extra aspect padding
// comes from the same sprite's inner corner (no invented texture or icon).
inline bool drawBeveledButton(const CSprite* sprite,i32 frame,Bitmap16Bit* dest,Rect box,i32 bevel)
{
    if(!sprite || !dest || frame<0 || frame>=sprite->GetNumFrames() ||
       box.width<=2*bevel || box.height<=2*bevel || bevel<1 || box.x<0 || box.y<0 ||
       box.x+box.width>dest->GetWidth()+dest->GetMargin() || box.y+box.height>dest->GetHeight())
        return false;
    const i32 w=sprite->GetWidth(),h=sprite->GetHeight();
    if(w<=4 || h<=4) return drawWhole(sprite,frame,dest,box);
    constexpr i32 edge=2;
    const auto n=static_cast<std::size_t>(w)*h;
    std::vector<u16> black(n,0),white(n,0xffff);
    sprite->DrawInterface(frame,0,0,w,h,black.data(),0,0,w,h,w*2,false);
    sprite->DrawInterface(frame,0,0,w,h,white.data(),0,0,w,h,w*2,false);
    const auto blit=[&](Rect src,Rect dst) {
        if(src.width<=0 || src.height<=0 || dst.width<=0 || dst.height<=0) return;
        scaleCoverage(src.width,src.height,dst,
            [&](i32 x,i32 y){const auto i=static_cast<std::size_t>(src.y+y)*w+src.x+x;
                return Pixel{black[i],black[i]==white[i]};},
            [&](i32 x,i32 y){return *dest->GetMap(x,y);},
            [&](i32 x,i32 y,u16 c){*dest->GetMap(x,y)=c;});
    };
    // Use independent corner/side strips; never repeat any center pixels.
    const i32 sx[]={0,edge,w-edge,w},sy[]={0,edge,h-edge,h};
    const i32 dx[]={box.x,box.x+bevel,box.x+box.width-bevel,box.x+box.width};
    const i32 dy[]={box.y,box.y+bevel,box.y+box.height-bevel,box.y+box.height};
    for(i32 y=0;y<3;++y)for(i32 x=0;x<3;++x) {
        if(x==1 && y==1) continue;
        blit({sx[x],sy[y],sx[x+1]-sx[x],sy[y+1]-sy[y]},
             {dx[x],dy[y],dx[x+1]-dx[x],dy[y+1]-dy[y]});
    }
    const Rect source{edge,edge,w-2*edge,h-2*edge};
    const Rect interior{dx[1],dy[1],dx[2]-dx[1],dy[2]-dy[1]};
    i32 iw=interior.width,ih=interior.height;
    if(static_cast<i64>(iw)*source.height>static_cast<i64>(ih)*source.width)
        iw=std::max<i32>(1,ih*source.width/source.height);
    else ih=std::max<i32>(1,iw*source.height/source.width);
    const auto fitted=uilayout::anchor(interior,iw,ih,uilayout::Align::Center,uilayout::Align::Center);
    // Fill just the extra breathing room with small native interior corner
    // samples, then draw the icon-bearing rectangle once (no tiled icons).
    blit({edge,edge,2,2},{interior.x,interior.y,interior.width,fitted.y-interior.y});
    blit({edge,h-edge-2,2,2},{interior.x,fitted.y+fitted.height,interior.width,
            interior.y+interior.height-fitted.y-fitted.height});
    blit({edge,edge,2,2},{interior.x,fitted.y,fitted.x-interior.x,fitted.height});
    blit({w-edge-2,edge,2,2},{fitted.x+fitted.width,fitted.y,
            interior.x+interior.width-fitted.x-fitted.width,fitted.height});
    blit(source,fitted);
    return true;
}

}
#endif
