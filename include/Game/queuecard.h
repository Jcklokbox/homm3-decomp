#ifndef HOMM3_QUEUECARD_H
#define HOMM3_QUEUECARD_H

#include "fixed_ints.h"
#include "uilayout.h"
#include "nativespritepixels.h"
#include "Platform/Window.h"
#include "ResourceManager/screen.h"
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
    const battlelayer::Geometry geometry{bar.width,bar.x};
    const auto l=geometry.logical(geometry.left()),r=geometry.logical(geometry.right());
    const auto queue=geometry.logical(geometry.queueBox()),log=geometry.logical(geometry.logBox());
    const std::array left{geometry.hitCell(0),geometry.hitCell(1),geometry.hitCell(2),geometry.hitCell(3)};
    const std::array right{geometry.hitCell(4),geometry.hitCell(5),geometry.hitCell(6),geometry.hitCell(7)};
    const auto placement=anchor(bar,408,36,Align::Center,Align::Center);
    const auto placementButtons=arrange(placement,Axis::Row,std::array{fixed(198),fixed(198)},12);
    return {true,bar,queue,log,
        {bar.x,bar.y,0,0},{bar.x,bar.y,0,0},
        left[0],left[1],left[2],left[3],right[1],right[2],right[3],
        placementButtons[0],placementButtons[1],l,r,right[0]};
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

inline BarLayout screenLayout(bool extended,i32 width=800,i32 height=0) {
    // The control strip is the same content rectangle as the battle
    // window, not the decorative leather margins of the host canvas.
    return layout(extended,width,height);
}

constexpr i32 cardWidth(bool extended) { return extended?logical(72):65; }
// The extended slot pitch is fractional in logical coordinates; the
// compact layout retains its original integer gap.
constexpr i32 cardGap(bool extended) { return extended?0:2; }
constexpr i32 maxSlots(bool extended,Rect region) {
    return extended?uilayout::pacedCapacity(region.width,cardWidth(true),cardPitchNumerator,cardPitchDenominator,cardPitchPhase)
                   :uilayout::capacity(region.width,cardWidth(false),cardGap(false));
}
constexpr i32 maxSlots(bool extended) { return extended?battlelayer::standard.capacity():maxSlots(false,layout(false).queue); }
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
    battlelayer::Geometry geometry{};
    constexpr i32 gap() const { return cardGap(extended); }
    constexpr Rect card(i32 slot) const {
        return extended?geometry.logical(geometry.card(slot))
                       :uilayout::slot(region,width,gap(),slot);
    }
    constexpr Rect portrait(i32 slot) const {
        const Rect c=card(slot);
        return extended ? geometry.logical({geometry.card(slot).x+4,4,64,63})
                        : Rect{c.x+2,c.y+1,32,c.height-2};
    }
    constexpr Rect flagBox(i32 slot) const {
        const Rect c=card(slot);
        return extended ? geometry.logical({geometry.card(slot).x+4,75,0,0})
                        : Rect{c.x+35,c.y+1,c.width-37,18};
    }
    constexpr Rect healthBox(i32 slot) const {
        const Rect c=card(slot);
        return extended?geometry.logical({geometry.card(slot).x+4,67,64,8})
                       :Rect{c.x,c.y,0,0};
    }
    constexpr Rect countBox(i32 slot) const {
        const Rect c=card(slot);
        return extended ? geometry.logical({geometry.card(slot).x+4,75,64,20})
                        : Rect{c.x+35,c.y+20,c.width-37,11};
    }
};

// A slot always has the same native pitch at a given layout. The compositor
// alone scales the UI to the user's display. Advancing turns cannot resize it.
constexpr Cards cards(battlelayer::Geometry g,i32 itemCount,i32 page) {
    const i32 start=std::clamp(page,0,std::max(0,itemCount-g.capacity()));
    const i32 count=std::clamp(itemCount-start,0,g.capacity());
    const auto q=g.logical(g.queueBox());
    return {true,q,start,count,count?cardWidth(true):0,q.x,g};
}
constexpr Cards cards(bool extended,Rect region,i32 itemCount,i32 page)
{
    if(extended) {
        // Convenience for old callers providing just the queue region;
        // production uses the explicit geometry overload above.
        const auto fixed=nominalWidth-battlelayer::standard.logical(battlelayer::standard.queueBox()).width;
        const i32 width=region.width+fixed;
        const i32 origin=region.x-battlelayer::standard.logical(battlelayer::standard.queueBox()).x;
        return cards(battlelayer::Geometry{width,origin},itemCount,page);
    }
    const i32 start=pageStart(false,region,page,itemCount);
    const i32 count=std::clamp(itemCount-start,0,maxSlots(false,region));
    return {false,region,start,count,count?cardWidth(false):0,region.x,{}};
}
constexpr Cards cards(bool extended,i32 itemCount,i32 page) {
    return extended?cards(battlelayer::standard,itemCount,page):cards(false,layout(false).queue,itemCount,page);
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
