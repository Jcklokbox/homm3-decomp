#ifndef HOMM3_UILAYOUT_H
#define HOMM3_UILAYOUT_H
#include "fixed_ints.h"
#include <algorithm>
#include <array>
#include <cstddef>

namespace uilayout {

// Geometry only. All sizes are logical pixels before native screen margin
// or compositor scaling. Draw and input consume the same half-open boxes.
struct Rect {
    i32 x,y,width,height;
    constexpr bool contains(i32 px,i32 py) const {
        return px>=x && py>=y && px<x+width && py<y+height;
    }
};
struct Insets { i32 left,top,right,bottom; };
constexpr Rect inset(Rect r,Insets p) {
    const i32 l=std::clamp(p.left,0,std::max(0,r.width));
    const i32 t=std::clamp(p.top,0,std::max(0,r.height));
    return {r.x+l,r.y+t,std::max(0,r.width-l-std::max(0,p.right)),
                        std::max(0,r.height-t-std::max(0,p.bottom))};
}
enum class Align { Start, Center, End };
constexpr i32 offset(i32 room,Align align) {
    return align==Align::Center?room/2:align==Align::End?room:0;
}
constexpr Rect anchor(Rect area,i32 width,i32 height,Align horizontal,Align vertical) {
    width=std::clamp(width,0,std::max(0,area.width));
    height=std::clamp(height,0,std::max(0,area.height));
    return {area.x+offset(area.width-width,horizontal),
            area.y+offset(area.height-height,vertical),width,height};
}
// Intrinsic resources are measured by the native widget/skin adapter;
// layout receives only pixels, never resource handles.
struct Extent { i32 preferred; bool flexible; };
constexpr Extent fixed(i32 pixels) { return {pixels,false}; }
constexpr Extent intrinsic(i32 measuredPixels) { return fixed(measuredPixels); }
constexpr Extent fill(i32 minimum=0) { return {minimum,true}; }
enum class Axis { Row, Column };

// Measure preferred sizes + gaps, share surplus among flexible children,
// arrange from start. On overflow, sequentially clip to remaining area;
// callers can choose a separate compact layout rather than shrink content.
template<std::size_t N>
constexpr std::array<Rect,N> arrange(Rect area,Axis axis,
        const std::array<Extent,N>& sizes,i32 gap=0) {
    std::array<Rect,N> out{};
    constexpr i32 n=static_cast<i32>(N);
    const i32 length=std::max(0,axis==Axis::Row?area.width:area.height);
    const i32 actualGap=n>1?std::clamp(gap,0,length/(n-1)):0;
    i32 preferred=actualGap*std::max(0,n-1),flexCount=0;
    for (auto size:sizes) {
        preferred+=std::max(0,size.preferred);
        if (size.flexible) ++flexCount;
    }
    i32 extra=std::max(0,length-preferred),position=0;
    for (std::size_t i=0;i<N;++i) {
        i32 requested=std::max(0,sizes[i].preferred);
        if(sizes[i].flexible) {
            const i32 share=extra/flexCount--;
            extra-=share;
            requested+=share;
        }
        const i32 used=std::min(requested,length-position);
        out[i]=axis==Axis::Row?Rect{area.x+position,area.y,used,area.height}
                             :Rect{area.x,area.y+position,area.width,used};
        position=std::min(length,position+used+actualGap);
    }
    return out;
}
constexpr i32 capacity(i32 length,i32 cell,i32 gap) {
    return cell>0 && gap>=0 && length>=cell ? (length+gap)/(cell+gap):0;
}
// A uniform fixed-pitch strip is a special case of a row. It never gives
// leftover space to existing children or recenters after a child disappears.
constexpr Rect slot(Rect area,i32 cell,i32 gap,i32 index) {
    if(index<0 || index>=capacity(area.width,cell,gap)) return {area.x,area.y,0,0};
    return {area.x+index*(cell+gap),area.y,cell,area.height};
}
// Fixed rational pitch mapped to native integer pixel boundaries. Each cell
// retains the same native pixel size, independently of population or page.
// Rounding the cumulative position prevents spacing error from accumulating.
constexpr i32 pacedOffset(i32 index,i32 numerator,i32 denominator,i32 phase=0) {
    return static_cast<i32>((static_cast<i64>(index)*numerator+denominator/2+phase)/denominator);
}
constexpr i32 pacedCapacity(i32 length,i32 cell,i32 numerator,i32 denominator,i32 phase=0) {
    if(cell<=0 || denominator<=0 || numerator<static_cast<i64>(cell)*denominator || length<cell) return 0;
    i32 count=0;
    while(pacedOffset(count,numerator,denominator,phase)<=length-cell) ++count;
    return count;
}
constexpr Rect pacedSlot(Rect area,i32 cell,i32 numerator,i32 denominator,i32 index,i32 phase=0) {
    if(index<0 || index>=pacedCapacity(area.width,cell,numerator,denominator,phase))
        return {area.x,area.y,0,0};
    return {area.x+pacedOffset(index,numerator,denominator,phase),area.y,cell,area.height};
}

}
#endif
