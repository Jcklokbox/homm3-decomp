#ifndef HOMM3_QUEUECARD_H
#define HOMM3_QUEUECARD_H

#include "fixed_ints.h"
#include "uilayout.h"
#include "Platform/Window.h"
#include <algorithm>

namespace queuecard {

using uilayout::Rect;

// The original 600px screen remains an explicit compact fallback. The
// extended battle canvas reserves a genuine extra strip below the unchanged
// 556px battlefield. All coordinates here are logical game coordinates.
struct BarLayout {
    bool extended;
    Rect bar,queue,log,logUp,logDown;
    Rect surrender,retreat,options,autoCombat,cast,wait,defend;
    Rect placementNext,placementEnd;
    Rect leftGroup,rightGroup,unusedControl;
};
// Approved HTML at 1460x156 physical pixels, nominal source width 800.
// Use measured edges rather than ratios of the previous V16 layout.
// Native geometry is rounded once; 85px band is the nearest logical height.
constexpr i32 referenceWidth=1460, nominalWidth=800;
constexpr i32 logical(i32 physical) {
    return (physical*nominalWidth+referenceWidth/2)/referenceWidth;
}
constexpr i32 queueHeight=logical(100);
constexpr i32 groupLeft=logical(185)-logical(7);
constexpr i32 groupRight=logical(1453)-logical(1274);
constexpr i32 cardPitchNumerator=3963,cardPitchDenominator=100,cardPitchPhase=55; // measured 72.33 / 1.825
constexpr BarLayout extendedLayout(Rect bar)
{
    using namespace uilayout;
    // y=0 group/card top; the reference base has no horizontal top inset.
    // Keep a full native pixel gap on both sides even when 1px/1.825 rounds
    // one of the edges to touch. Both groups retain their measured anchors.
    const Rect content=inset(bar,{logical(7),0,logical(7),logical(8)});
    const auto columns=arrange(content,Axis::Row,
        std::array{fixed(groupLeft),fill(),fixed(groupRight)},logical(1));
    const auto timeline=arrange(columns[1],Axis::Column,
        std::array{fixed(queueHeight),fill()},logical(2));
    const auto controls=[&](Rect group) constexpr {
        const auto rows=arrange(inset(group,{logical(4),logical(4),logical(4),logical(4)}),
            Axis::Column,std::array{fill(),fill()},logical(1));
        auto top=arrange(rows[0],Axis::Row,std::array{fill(),fill()},0);
        auto bottom=arrange(rows[1],Axis::Row,std::array{fill(),fill()},0);
        return std::array{top[0],top[1],bottom[0],bottom[1]};
    };
    const auto left=controls(columns[0]),right=controls(columns[2]);
    const auto placement=anchor(bar,408,36,Align::Center,Align::Center);
    const auto placementButtons=arrange(placement,Axis::Row,std::array{fixed(198),fixed(198)},12);
    return {true,bar,timeline[0],timeline[1],
        {bar.x,bar.y,0,0},{bar.x,bar.y,0,0},
        left[0],left[1],left[2],left[3],right[1],right[2],right[3],
        placementButtons[0],placementButtons[1],columns[0],columns[2],right[0]};
}
constexpr BarLayout layout(bool extended,i32 width=800,i32 actualHeight=0)
{
    if (!extended)
        return {false,{0,556,800,platform::kLegacyCanvasHeight-556},{214,563,400,32},{214,563,400,32},
            {624,561,18,17},{624,580,18,17},
            {54,561,48,36},{105,561,48,36},{3,561,48,36},{156,561,48,36},
            {645,561,48,36},{696,561,48,36},{747,561,48,36},
            {213,560,198,36},{419,560,198,36},{0,0,0,0},{0,0,0,0},{0,0,0,0}};
    return extendedLayout({0,556,width,(actualHeight?actualHeight:platform::kBattleCanvasHeight)-556});
}

constexpr i32 cardWidth(bool extended) { return extended?logical(72):65; }
// The extended slot pitch is fractional in logical coordinates; the
// compact layout retains its original integer gap.
constexpr i32 cardGap(bool extended) { return extended?0:2; }
constexpr i32 maxSlots(bool extended,Rect region) {
    return extended?uilayout::pacedCapacity(region.width,cardWidth(true),cardPitchNumerator,cardPitchDenominator,cardPitchPhase)
                   :uilayout::capacity(region.width,cardWidth(false),cardGap(false));
}
constexpr i32 maxSlots(bool extended) { return maxSlots(extended,layout(extended).queue); }
constexpr i32 pageStart(bool extended,Rect region,i32 requested,i32 count) {
    return std::clamp(requested,0,std::max(0,count-maxSlots(extended,region)));
}
constexpr i32 pageStart(bool extended,i32 requested,i32 count) {
    return pageStart(extended,layout(extended).queue,requested,count);
}

struct Cards {
    bool extended;
    Rect region;
    i32 start,count,width,firstX;
    constexpr i32 gap() const { return cardGap(extended); }
    constexpr Rect card(i32 slot) const {
        return extended?uilayout::pacedSlot(region,width,cardPitchNumerator,cardPitchDenominator,slot,cardPitchPhase)
                       :uilayout::slot(region,width,gap(),slot);
    }
    constexpr Rect portrait(i32 slot) const {
        const Rect c=card(slot);
        return extended ? Rect{c.x+2,c.y+2,c.width-4,logical(67)-logical(4)}
                        : Rect{c.x+2,c.y+1,32,c.height-2};
    }
    constexpr Rect flagBox(i32 slot) const {
        const Rect c=card(slot);
        return extended ? Rect{c.x+2,c.y+logical(75),0,0}
                        : Rect{c.x+35,c.y+1,c.width-37,18};
    }
    constexpr Rect healthBox(i32 slot) const {
        const Rect c=card(slot);
        return extended?Rect{c.x+2,c.y+logical(67),c.width-4,logical(75)-logical(67)}
                       :Rect{c.x,c.y,0,0};
    }
    constexpr Rect countBox(i32 slot) const {
        const Rect c=card(slot);
        return extended ? Rect{c.x+2,c.y+logical(75),c.width-4,logical(95)-logical(75)}
                        : Rect{c.x+35,c.y+20,c.width-37,11};
    }
};

// A slot always has the same native pitch at a given layout. The compositor
// alone scales the UI to the user's display. Advancing turns cannot resize it.
constexpr Cards cards(bool extended,Rect region,i32 itemCount,i32 page)
{
    const i32 start=pageStart(extended,region,page,itemCount);
    const i32 count=std::clamp(itemCount-start,0,maxSlots(extended,region));
    if (!count) return {extended,region,start,0,0,region.x};
    return {extended,region,start,count,cardWidth(extended),region.x};
}
constexpr Cards cards(bool extended,i32 itemCount,i32 page) {
    return cards(extended,layout(extended).queue,itemCount,page);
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
