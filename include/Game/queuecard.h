#ifndef HOMM3_QUEUECARD_H
#define HOMM3_QUEUECARD_H

#include "fixed_ints.h"
#include "Platform/Window.h"
#include <algorithm>

namespace queuecard {

struct Rect {
    i32 x,y,width,height;
    constexpr bool contains(i32 px,i32 py) const {
        return px>=x && py>=y && px<x+width && py<y+height;
    }
};

// The original 600px screen remains an explicit compact fallback. The
// extended battle canvas reserves a genuine extra strip below the unchanged
// 556px battlefield. All coordinates here are logical game coordinates.
struct BarLayout {
    bool extended;
    Rect bar,queue,log,logUp,logDown,queueUp,queueDown;
    Rect surrender,retreat,options,autoCombat,cast,wait,defend;
    Rect placementNext,placementEnd;
};
constexpr BarLayout layout(bool extended)
{
    if (!extended)
        return {false,{0,556,800,platform::kLegacyCanvasHeight-556},{214,563,400,32},{214,563,400,32},
            {624,561,18,17},{624,580,18,17},{0,0,0,0},{0,0,0,0},
            {54,561,48,36},{105,561,48,36},{3,561,48,36},{156,561,48,36},
            {645,561,48,36},{696,561,48,36},{747,561,48,36},
            {213,560,198,36},{419,560,198,36}};
    return {true,{0,556,800,platform::kBattleCanvasHeight-556},{110,562,560,60},{110,626,558,32},
        {672,625,18,17},{672,643,18,17},{672,566,18,17},{672,588,18,17},
        {5,569,48,36},{56,569,48,36},{5,615,48,36},{56,615,48,36},
        {721,569,48,36},{696,615,48,36},{747,615,48,36},
        {196,591,198,36},{406,591,198,36}};
}

constexpr i32 maxSlots(bool extended) { return extended ? 14 : 6; }
constexpr i32 pageStart(bool extended,i32 requested,i32 count) {
    return std::clamp(requested,0,std::max(0,count-maxSlots(extended)));
}

struct Cards {
    bool extended;
    Rect region;
    i32 start,count,width,firstX;
    static constexpr i32 gap=2;
    constexpr Rect card(i32 slot) const { return {firstX+slot*(width+gap),region.y,width,region.height}; }
    constexpr Rect portrait(i32 slot) const {
        const Rect c=card(slot);
        return extended ? Rect{c.x+2,c.y+2,c.width-4,c.height-19}
                        : Rect{c.x+2,c.y+1,32,c.height-2};
    }
    constexpr Rect flagBox(i32 slot) const {
        const Rect c=card(slot);
        return extended ? Rect{c.x+2,c.y+c.height-16,12,14}
                        : Rect{c.x+35,c.y+1,c.width-37,18};
    }
    constexpr Rect countBox(i32 slot,bool hasFlag) const {
        const Rect c=card(slot);
        return extended ? Rect{c.x+(hasFlag?15:2),c.y+c.height-16,c.width-(hasFlag?17:4),14}
                        : Rect{c.x+35,c.y+20,c.width-37,11};
    }
};

// Balance the *visible* page rather than packing portraits into the left
// edge of the bar. Large pages fill the available row; very short pages
// remain a centered run of sensible-sized cards rather than giant tiles.
constexpr Cards cards(bool extended,i32 itemCount,i32 page)
{
    const Rect region=layout(extended).queue;
    const i32 start=pageStart(extended,page,itemCount);
    const i32 count=std::clamp(itemCount-start,0,maxSlots(extended));
    if (!count) return {extended,region,start,0,0,region.x};
    const i32 width=std::min(extended?42:76,(region.width-Cards::gap*(count-1))/count);
    const i32 used=width*count+Cards::gap*(count-1);
    return {extended,region,start,count,width,region.x+(region.width-used)/2};
}
constexpr i32 slotAt(const Cards& c,i32 x,i32 y)
{
    for (i32 slot=0;slot<c.count;++slot)
        if (c.card(slot).contains(x,y)) return slot;
    return -1;
}

// Fit the actual native frame canvas into a portrait/flag rectangle without
// enlargement, clipping or changing its aspect ratio. Use a direct native
// DrawInterface for equal-size fits; only smaller fits need reconstruction.
constexpr Rect fit(Rect source,Rect box)
{
    if (source.width<=0 || source.height<=0 || box.width<=0 || box.height<=0)
        return {box.x,box.y,0,0};
    i32 w=source.width,h=source.height;
    if (w>box.width || h>box.height) {
        if (static_cast<i64>(w)*box.height>static_cast<i64>(h)*box.width) {
            h=std::max<i32>(1,static_cast<i32>((static_cast<i64>(h)*box.width+w/2)/w));
            w=box.width;
        } else {
            w=std::max<i32>(1,static_cast<i32>((static_cast<i64>(w)*box.height+h/2)/h));
            h=box.height;
        }
    }
    return {box.x+(box.width-w)/2,box.y+(box.height-h)/2,w,h};
}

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

} // namespace queuecard
#endif
