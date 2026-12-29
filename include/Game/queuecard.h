#ifndef HOMM3_QUEUECARD_H
#define HOMM3_QUEUECARD_H

#include "fixed_ints.h"
#include "uilayout.h"
#include "nativespritepixels.h"
#include "Platform/Window.h"
#include "Platform/BattleLayer.h"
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
// The 2px top transition is neutral leather, not a second frame.
constexpr i32 referenceWidth=1460, nominalWidth=800;
constexpr i32 logical(i32 physical) {
    return (physical*nominalWidth+referenceWidth/2)/referenceWidth;
}
constexpr i32 queueHeight=logical(100);
constexpr i32 groupLeft=logical(battlelayer::left.x+battlelayer::left.width)-logical(battlelayer::left.x);
constexpr i32 groupRight=logical(battlelayer::right.x+battlelayer::right.width)-logical(battlelayer::right.x);
constexpr i32 cardPitchNumerator=3963,cardPitchDenominator=100,cardPitchPhase=55; // measured 72.33 / 1.825
constexpr BarLayout extendedLayout(Rect bar)
{
    using namespace uilayout;
    // Keep a full native pixel gap on both sides even when 1px/1.825 rounds
    // one of the edges to touch. Both groups retain their measured anchors.
    const Rect content=inset(bar,{logical(7),battlelayer::topClear,logical(7),logical(8)});
    const auto columns=arrange(content,Axis::Row,
        std::array{fixed(groupLeft),fill(),fixed(groupRight)},logical(1));
    const auto timeline=arrange(columns[1],Axis::Column,
        std::array{fixed(queueHeight),fill()},logical(2));
    const auto controls=[&](Rect group,int start) constexpr {
        std::array<Rect,4> result{};
        const auto base=battlelayer::hitCell(start);
        for(int k=0;k<4;++k) {
            auto cell=battlelayer::hitCell(start+k);
            const auto designGroup=start==0?battlelayer::left:battlelayer::right;
            cell.x=group.x+(base.x-logical(designGroup.x))+(cell.x-base.x);
            cell.y=group.y+(base.y-battlelayer::field)+(cell.y-base.y);
            // Additional logical height in nonstandard test layouts does
            // not resize the controls or collapse their intentional gap.
            result[k]=cell;
        }
        return result;
    };
    const auto left=controls(columns[0],0),right=controls(columns[2],4);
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

using nativesprite::Pixel;
using nativesprite::scaleCoverage;

} // namespace queuecard
#endif
