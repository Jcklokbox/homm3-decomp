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
constexpr Rect left{2,0,183,154}, right{1274,0,184,154}, logBox{186,102,1087,52};
constexpr Rect gridCell(int i) {
    const Rect group=i<4?left:right;
    const int a=group.x+4, b=group.x+group.width-4, mid=(a+b+1)/2;
    constexpr int edge=4,gap=1;
    const int innerHeight=group.height-2*edge;
    const int top=(innerHeight-gap+1)/2;
    const bool first=i%4<2;
    return {i%2?mid:a,first?edge:edge+top+gap,
            i%2?b-mid:mid-a,first?top:innerHeight-gap-top};
}
constexpr Rect card(int slot) {
    // Chromium stores the .33 gap as 21/64 of a pixel.
    return {186+(48+slot*(72*64+21)+32)/64,0,72,100};
}
constexpr bool same(Rect a,Rect b) {
    return a.x==b.x && a.y==b.y && a.width==b.width && a.height==b.height;
}
constexpr Rect hitCell(int i) {
    const auto r=gridCell(i);
    const auto px=[](int x){return (x*nativeW+W/2)/W;};
    const auto py=px; // uniform game scaling, round at the outer edge only
    return {px(r.x),field+py(r.y),px(r.x+r.width)-px(r.x),py(r.y+r.height)-py(r.y)};
}
constexpr Rect art(int i) {
    auto r=gridCell(i);
    // A single shared vertical separator, inside the first column's end.
    // The horizontal separator already owns a row in the grid.
    if(!(i%2)) --r.width;
    return r;
}
constexpr int nx(int x) { return (2*x+1)*nativeW/(2*W); }
constexpr int ny(int y) { return (2*y+1)*nativeH/(2*H); }
constexpr u32 argb(u16 s) {
    return 0xff000000u | (((s>>11)*255u/31)<<16) | ((((s>>5)&63)*255u/63)<<8) | ((s&31)*255u/31);
}
struct Layer {
    std::vector<u32> paint, output;
    std::vector<u16> baseline;
    bool active=false,dirty=false;
    void clear() {active=false;}
    void fill(Rect r,u32 c) {
        for(int y=r.y;y<r.y+r.height;++y)
            std::fill_n(paint.data()+y*W+r.x,r.width,c);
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
        if(!active || r.x<0 || r.y<field || r.x+r.width>nativeW || r.y+r.height>field+nativeH) return;
        for(int y=r.y;y<r.y+r.height;++y)
            std::copy_n(screen->GetMap(r.x,y),r.width,baseline.data()+(y-field)*nativeW+r.x);
        dirty=true;
    }
    template<class Screen> void begin(Screen* screen) {
        active=true;
        paint.assign(W*H,0);
        output.resize(W*H);
        baseline.resize(nativeW*nativeH);
        remember(screen,{0,field,nativeW,nativeH});
        // No enclosing frame: the underlying game owns the battlefield
        // perimeter. Only the independent widget groups have gold trim.
        const u32 bevel[]={0xff423619,0xffa78942,0xffd2b460,0xffe1c982};
        for(auto group:{left,right}) {
            trim(group,bevel,true);
            const int x=gridCell(group.x==left.x?1:5).x;
            const auto top=gridCell(group.x==left.x?0:4);
            fill({x-1,4,1,group.height-8},0xffc9b176);
            fill({group.x+4,top.y+top.height,group.width-8,1},0xffc9b176);
        }
    }
    void logTrim() {
        const u32 edge[]={0xff140f09,0xff8b7039,0xffd9c17d,0xffad9251,0xff34261a};
        trim(logBox,edge);
    }
    void queue(int count) {
        fill({186,0,1087,100},0);
        const u32 edge[]={0xff110e09,0xffb79c60,0xffd1b570,0xffc2ae77};
        for(int i=0;i<std::min(count,15);++i) {
            auto r=card(i);
            trim(r,edge);
            fill({r.x+4,95,64,1},0xffc5b67d);
        }
    }
    void health(int slot,int filled) {
        if(slot<0 || slot>=15) return;
        auto r=card(slot);
        fill({r.x+4,67,64,1},0xff396733);
        fill({r.x+4,68,64,5},0xff533c24);
        const u32 green[]={0xff229d37,0xff1f9334,0xff1c8830,0xff187e2c,0xff247531};
        for(int i=0;i<5;++i) fill({r.x+4,68+i,std::clamp(filled,0,64),1},green[i]);
        fill({r.x+4,73,64,2},0xffd2ba77);
    }
    template<class Bitmap> void artwork(const Bitmap& bitmap,Rect r) {
        for(int y=r.y;y<r.y+r.height;++y) {
            auto row=bitmap.GetMap(0,y-r.y);
            for(int x=0;x<r.width;++x) paint[y*W+r.x+x]=argb(row[x]);
        }
        dirty=true;
    }
    bool compose(const u16* source,int pitch) {
        bool changed=dirty;
        for(int y=0;y<H;++y) {
            const int row=ny(y);
            const auto* actual=source+row*pitch;
            const auto* expected=baseline.data()+row*nativeW;
            for(int x=0;x<W;++x) {
                const auto i=y*W+x;
                const int q=nx(x);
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
