#ifndef HOMM3_NATIVESPRITEPIXELS_H
#define HOMM3_NATIVESPRITEPIXELS_H
#include "uilayout.h"

namespace nativesprite {
using uilayout::Rect;
// Actual sprite drawing first resolves its palette and transparency into
// RGB565 + coverage. Downsample by exact source-pixel overlap and composite
// transparent coverage over the native card background. No invented matte
// color, no interpolation of palette indices, no clipping of sprite edges.
struct Pixel { u16 color; bool opaque; };
template<class Read,class Background,class Write>
void scaleCoverage(i32 sourceWidth,i32 sourceHeight,Rect dest,
                   Read read,Background background,Write write)
{
    if (sourceWidth<=0 || sourceHeight<=0 || dest.width<=0 || dest.height<=0) return;
    const i64 total=static_cast<i64>(sourceWidth)*sourceHeight;
    for (i32 y=0;y<dest.height;++y) {
        const i64 top=static_cast<i64>(y)*sourceHeight,bottom=top+sourceHeight;
        for (i32 x=0;x<dest.width;++x) {
            const i64 left=static_cast<i64>(x)*sourceWidth,right=left+sourceWidth;
            i64 r=0,g=0,b=0,opaqueWeight=0;
            for (i32 sy=static_cast<i32>(top/dest.height);sy<=(bottom-1)/dest.height;++sy) {
                const i64 wy=std::min(bottom,static_cast<i64>(sy+1)*dest.height)
                            -std::max(top,static_cast<i64>(sy)*dest.height);
                for (i32 sx=static_cast<i32>(left/dest.width);sx<=(right-1)/dest.width;++sx) {
                    const i64 wx=std::min(right,static_cast<i64>(sx+1)*dest.width)
                                -std::max(left,static_cast<i64>(sx)*dest.width);
                    const auto p=read(sx,sy);
                    if (!p.opaque) continue;
                    const i64 weight=wx*wy;
                    opaqueWeight+=weight;
                    r+=(p.color>>11)*weight;
                    g+=((p.color>>5)&63)*weight;
                    b+=(p.color&31)*weight;
                }
            }
            if (!opaqueWeight) continue;
            if (opaqueWeight<total) {
                const u16 bg=background(dest.x+x,dest.y+y);
                const i64 rest=total-opaqueWeight;
                r+=(bg>>11)*rest; g+=((bg>>5)&63)*rest; b+=(bg&31)*rest;
            }
            const u16 pixel=static_cast<u16>(((r+total/2)/total<<11)
                 | ((g+total/2)/total<<5) | ((b+total/2)/total));
            write(dest.x+x,dest.y+y,pixel);
        }
    }
}

} // namespace nativesprite
#endif
