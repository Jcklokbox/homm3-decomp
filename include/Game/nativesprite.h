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
        box.width<=0 || box.height<=0 || box.x<-dest->GetMargin() || box.y<0 ||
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
}
#endif
