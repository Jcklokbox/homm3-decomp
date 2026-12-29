#pragma once
#include "Game/uilayout.h"
#include <vector>
#include <cstdint>

// The DOM's border boxes are in design pixels. Keep these edges until the
// final output pass. The underlying game and its pointer use logical pixels.
namespace battlelayer {
using uilayout::Rect;
constexpr int W=1460,H=156, nativeW=800,nativeH=85,board=556,topClear=2,field=board+topClear;
// The battlefield supplies its own outer border. The control panel is
// three independent groups, with a narrow neutral gap above and below.
// Reclaim the removed decorative perimeter for real button area.
// Approved HTML box dimensions; the removed outer perimeter stays absent,
// but its surrounding empty margin is retained as neutral leather.
// One fixed-height, responsive control/fill/control layout. Coordinates
// in the high resolution raster are relative to the *available* canvas.
// Conversion rounds each edge once; logical hitboxes use the same edges.
constexpr int groupBorder=4,groupPadding=0,buttonGapX=2,buttonGapY=3;
constexpr int designFor(int width) {return (width*W+nativeW/2)/nativeW;}
struct Geometry {
    int width=nativeW,origin=0;
    constexpr int designWidth() const {return designFor(width);}
    constexpr auto columns() const {
        return uilayout::arrange({3,0,designWidth()-6,149},uilayout::Axis::Row,
            std::array{uilayout::fixed(183),uilayout::fill(),uilayout::fixed(183)},1);
    }
    constexpr auto center() const {
        return uilayout::arrange(columns()[1],uilayout::Axis::Column,
            std::array{uilayout::fixed(100),uilayout::fill()},2);
    }
    constexpr Rect left() const {return columns()[0];}
    constexpr Rect right() const {return columns()[2];}
    constexpr Rect queueBox() const {return center()[0];}
    constexpr Rect logBox() const {return center()[1];}
    constexpr Rect gridCell(int i) const {
        const Rect group=i<4?left():right();
        constexpr int inset=groupBorder+groupPadding;
        const int innerW=group.width-2*inset,innerH=group.height-2*inset;
        const int firstW=(innerW-buttonGapX+1)/2,firstH=(innerH-buttonGapY+1)/2;
        const bool lc=!(i%2),tc=i%4<2;
        return {group.x+inset+(lc?0:firstW+buttonGapX),group.y+inset+(tc?0:firstH+buttonGapY),
            lc?firstW:innerW-buttonGapX-firstW,tc?firstH:innerH-buttonGapY-firstH};
    }
    constexpr Rect card(int slot) const {
        return {queueBox().x+(48+slot*(72*64+21)+32)/64,0,72,100};
    }
    constexpr int capacity() const {
        int n=0;while(card(n).x+card(n).width<=queueBox().x+queueBox().width)++n;return n;
    }
    constexpr int px(int x) const {return (x*nativeW+W/2)/W;}
    constexpr Rect logical(Rect r) const {
        return {origin+px(r.x),field+px(r.y),px(r.x+r.width)-px(r.x),px(r.y+r.height)-px(r.y)};
    }
    constexpr Rect hitCell(int i) const {return logical(gridCell(i));}
    constexpr int nx(int x) const {return std::min(width-1,(2*x+1)*nativeW/(2*W));}
};
constexpr Geometry standard{};
constexpr Rect left=standard.left(),right=standard.right(),logBox=standard.logBox();
constexpr Rect gridCell(int i) {return standard.gridCell(i);}
constexpr Rect buttonContent(Rect cell) {return cell;}
constexpr Rect card(int slot) {return standard.card(slot);}
constexpr bool same(Rect a,Rect b) {
    return a.x==b.x && a.y==b.y && a.width==b.width && a.height==b.height;
}
constexpr Rect hitCell(int i) {return standard.hitCell(i);}
constexpr Rect art(int i) {return gridCell(i);}
constexpr int nx(int x) {return standard.nx(x);}
constexpr int ny(int y) { return (2*y+1)*nativeH/(2*H); }
constexpr u32 argb(u16 s) {
    return 0xff000000u | (((s>>11)*255u/31)<<16) | ((((s>>5)&63)*255u/63)<<8) | ((s&31)*255u/31);
}
struct Layer {
    std::vector<u32> paint, output;
    std::vector<u16> baseline;
    Geometry geometry{};
    int rasterWidth() const {return geometry.designWidth();}
    bool active=false,dirty=false;
    void clear() {active=false;}
    void fill(Rect r,u32 c) {
        for(int y=r.y;y<r.y+r.height;++y)
            std::fill_n(paint.data()+y*rasterWidth()+r.x,r.width,c);
        dirty=true;
    }
    template<std::size_t N> void trim(Rect r,const u32 (&colors)[N],bool bottomFirst=false) {
        const int k=static_cast<int>(N);
        for(int i=0;i<k;++i) {
            const u32 front=colors[i], back=colors[bottomFirst?k-1-i:i];
            fill({r.x+i,r.y+i,r.width-2*i,1},front);
            fill({r.x+i,r.y+i+1,1,r.height-2*i-2},front);
            fill({r.x+r.width-1-i,r.y+i+1,1,r.height-2*i-2},back);
            fill({r.x+i,r.y+r.height-1-i,r.width-2*i,1},back);
        }
    }
    // Snapshot only areas owned by a widget just drawn. A dialog, cursor,
    // fade, chat input or focus ring painted later must win at presentation.
    template<class Screen> void remember(Screen* screen,Rect r) {
        if(!active || r.x<geometry.origin || r.y<field || r.x+r.width>geometry.origin+geometry.width || r.y+r.height>field+nativeH) return;
        for(int y=r.y;y<r.y+r.height;++y)
            std::copy_n(screen->GetMap(r.x,y),r.width,baseline.data()+(y-field)*geometry.width+r.x-geometry.origin);
        dirty=true;
    }
    template<class Screen> void begin(Screen* screen,Geometry g={}) {
        geometry=g;
        active=true;
        paint.assign(rasterWidth()*H,0);
        output.resize(rasterWidth()*H);
        baseline.resize(geometry.width*nativeH);
        remember(screen,{geometry.origin,field,geometry.width,nativeH});
        // No enclosing frame: the underlying game owns the battlefield
        // perimeter. Only the independent widget groups have gold trim.
        const u32 bevel[]={0xff34291a,0xff806832,0xffc09f54,0xffe6cc88};
        for(auto group:{geometry.left(),geometry.right()}) {
            // Explicitly own the free spacing pixels too. Sampling the
            // untouched native leather before buttons draw prevents the
            // quantized logical fallback from bleeding into the narrow
            // physical gaps at noninteger scale (especially FSR).
            for(int y=group.y;y<group.y+group.height;++y)
                for(int x=group.x;x<group.x+group.width;++x)
                    paint[y*rasterWidth()+x]=argb(*screen->GetMap(geometry.origin+geometry.nx(x),field+ny(y)));
            trim(group,bevel,true);
            const int start=group.x==geometry.left().x?0:4;
            const auto a=geometry.gridCell(start),b=geometry.gridCell(start+1),c=geometry.gridCell(start+2);
            // One raised shared cross, not a second outline around artwork.
            const u32 railX[]={0xffd9c283,0xff716343};
            const u32 railY[]={0xff655a3b,0xffceb77c,0xff877952};
            for(int i=0;i<buttonGapX;++i)
                fill({a.x+a.width+i,a.y,1,c.y+c.height-a.y},railX[i]);
            for(int i=0;i<buttonGapY;++i)
                fill({a.x,a.y+a.height+i,b.x+b.width-a.x,1},railY[i]);
        }
    }
    void logTrim() {
        const u32 edge[]={0xff140f09,0xff8b7039,0xffd9c17d,0xffad9251,0xff34261a};
        trim(geometry.logBox(),edge);
    }
    void queue(int count) {
        fill(geometry.queueBox(),0);
        const u32 edge[]={0xff110e09,0xffb79c60,0xffd1b570,0xffc2ae77};
        for(int i=0;i<std::min(count,geometry.capacity());++i) {
            auto r=geometry.card(i);
            trim(r,edge);
            fill({r.x+4,95,64,1},0xffc5b67d);
        }
    }
    // Replace only the two innermost bevel pixels. Outer decorative gold
    // and every content pixel (portrait, health, text) are untouched.
    void cardHover(int slot,u16 color) {
        if(slot<0 || slot>=geometry.capacity()) return;
        const auto r=geometry.card(slot);
        const u32 edge[]={argb(color),argb(color)};
        trim({r.x+2,r.y+2,r.width-4,r.height-4},edge);
    }
    void health(int slot,int filled) {
        if(slot<0 || slot>=geometry.capacity()) return;
        auto r=geometry.card(slot);
        fill({r.x+4,67,64,1},0xff396733);
        fill({r.x+4,68,64,5},0xff533c24);
        const u32 green[]={0xff229d37,0xff1f9334,0xff1c8830,0xff187e2c,0xff247531};
        for(int i=0;i<5;++i) fill({r.x+4,68+i,std::clamp(filled,0,64),1},green[i]);
        fill({r.x+4,73,64,2},0xffd2ba77);
    }
    template<class Bitmap> void artwork(const Bitmap& bitmap,Rect r) {
        for(int y=r.y;y<r.y+r.height;++y) {
            auto row=bitmap.GetMap(0,y-r.y);
            for(int x=0;x<r.width;++x) paint[y*rasterWidth()+r.x+x]=argb(row[x]);
        }
        dirty=true;
    }
    // Component textures and alpha composition are RGB888, not a second
    // RGB565 quantisation. The normal logical backing is still copied below.
    bool artworkArgb(const std::vector<u32>& bitmap,Rect r) {
        if(r.x<0||r.y<0||r.width<=0||r.height<=0||r.x+r.width>rasterWidth()||r.y+r.height>H||
           bitmap.size()!=static_cast<size_t>(r.width)*r.height)return false;
        for(int row=0;row<r.height;++row)
            std::copy_n(bitmap.data()+row*r.width,r.width,paint.data()+(r.y+row)*rasterWidth()+r.x);
        dirty=true;return true;
    }
    template<class Screen> void copyTo(Screen* screen,Rect design) {
        const auto r=geometry.logical(design);
        for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x) {
            const int sx=design.x+std::min(design.width-1,(2*x+1)*design.width/(2*r.width));
            const int sy=design.y+std::min(design.height-1,(2*y+1)*design.height/(2*r.height));
            const u32 c=paint[sy*rasterWidth()+sx];
            if(c>>24)*screen->GetMap(r.x+x,r.y+y)=static_cast<u16>(((c>>19)&31)<<11|((c>>10)&63)<<5|((c>>3)&31));
        }
        remember(screen,r);
    }
    bool compose(const u16* source,int pitch) {
        bool changed=dirty;
        for(int y=0;y<H;++y) {
            const int row=ny(y);
            const auto* actual=source+row*pitch;
            const auto* expected=baseline.data()+row*geometry.width;
            for(int x=0;x<rasterWidth();++x) {
                const auto i=y*rasterWidth()+x;
                const int q=geometry.nx(x);
                const auto c=actual[q]==expected[q]?paint[i]:0u;
                changed|=output[i]!=c;
                output[i]=c;
            }
        }
        dirty=false;
        return changed;
    }
};
inline Layer& panel() {static Layer state;return state;}
}
