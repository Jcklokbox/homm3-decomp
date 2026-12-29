// Native radar marker resizing/clipping with synthetic transparent dash pixels.
#include "Game/radarmarker.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using radarmarker::Rect;
constexpr Rect source{3,5,13,11};
constexpr Rect clip{20,15,55,41};
constexpr int screenW=100,screenH=70;
constexpr u16 sentinel=0x0620, pink=0xf81f, red=0xf800;
void check(bool condition,const char* reason)
{
    if (!condition) { std::fprintf(stderr,"radar marker: %s\n",reason); std::exit(1); }
}
bool contains(Rect r,int x,int y)
{
    return x>=r.x && x<r.x+r.width && y>=r.y && y<r.y+r.height;
}
// Synthetic native-style marker: pink corners, alternating red/pink dashes,
// untouched transparent interior. The nonzero source crop offset matters.
u16 pixel(int x,int y)
{
    check(contains(source,x,y),"native source crop bounds");
    x-=source.x; y-=source.y;
    const bool edgeX=x==0 || x==source.width-1;
    const bool edgeY=y==0 || y==source.height-1;
    if (edgeX && edgeY) return pink;
    if (edgeX) return y%3 ? red : 0;
    if (edgeY) return x%3 ? pink : 0;
    return 0;
}
// Independent per-pixel nine-slice oracle (half-open, shrinking edges).
int original(int n,int srcSize,int dstSize,int edge)
{
    if (srcSize==dstSize) return n;
    const int native=std::min(edge,(srcSize-1)/2);
    const int left=std::min(native,(dstSize+1)/2);
    const int right=std::min(native,dstSize-left);
    if (n<left) return n;
    if (n>=dstSize-right) return n+srcSize-dstSize;
    return native+(n-left)%(srcSize-2*native);
}
using Call = std::array<int,6>; // source x,y,width,height and destination x,y
// Frozen reference of pre-refactor UpdateRadar/drawWideMarker (0051a12).
// Keep original float conversion order, including radar absolute X/Y, and
// historic clipping; compare all positive-area source/destination calls.
std::vector<Call> oldCalls(int ox,int oy,float scale,int sw,int sh,Rect radar,
                           int columns,int wideColumns,bool wide)
{
    int sx=ox<0 ? ox*(-scale) : 0;
    int sy=oy<0 ? oy*(-scale) : 0;
    int width=sw-sx, height=sh-sy;
    int x=ox<0 ? radar.x : ox*scale+radar.x;
    int y=oy<0 ? radar.y : oy*scale+radar.y;
    if (x+sw>radar.x+radar.width) width-=x+sw-(radar.x+radar.width);
    if (y+sh>radar.y+radar.height) height-=y+sh-(radar.y+radar.height);
    width=std::max(width,0); height=std::max(height,0);
    std::vector<Call> result;
    if (!wide) {
        if (width>0 && height>0) result.push_back({sx,sy,width,height,x,y});
        return result;
    }
    x=radar.x+static_cast<int>(ox*scale);
    const int half=static_cast<int>(columns/2*scale);
    const int added=static_cast<int>((wideColumns-columns)*scale);
    const int first=static_cast<int>(scale)+1;
    const int side=std::max(1,half-first);
    const int pieces=(added+side-1)/side;
    for (int i=0;i<pieces+2;++i) {
        int from=0,to=x,w=half;
        if (i>pieces) { from=half; to+=half+added; w=sw-half; }
        else if (i>0) { from=first; to+=half+(i-1)*side; w=std::min(side,added-(i-1)*side); }
        if (to<radar.x) { from+=radar.x-to; w-=radar.x-to; to=radar.x; }
        w=std::min(w,radar.x+radar.width-to);
        if (w>0 && height>0) result.push_back({from,sy,w,height,to,y});
    }
    return result;
}

void legacyParity()
{
    unsigned cases=0;
    constexpr std::array<int,15> origins={-40,-17,-9,-1,0,1,7,18,35,36,70,71,100,143,144};
    // 19 standard adventure columns, 23/27 wide, and additional sizes
    // covering the View World columns at its native tile scales.
    constexpr std::array<std::array<int,3>,10> layouts={{{19,19,0},{19,19,1},
        {19,23,1},{19,27,1},{25,33,1},{38,48,1},{76,96,1},{36,36,1},
        {18,26,1},{144,144,1}}};
    constexpr std::array<std::array<int,2>,3> dimensions={{{76,68},{144,144},{150,149}}};
    for (float scale:{1.0f,1.33f,2.0f,4.0f}) for (const auto& size:dimensions)
        for (int radarX:{630,710,760}) for (const auto& layout:layouts)
            for (int ox:origins) for (int oy:origins) {
                Rect radar{radarX,26,144,144};
                const bool wide=layout[2]!=0;
                const auto expected=oldCalls(ox,oy,scale,size[0],size[1],radar,
                                              layout[0],layout[1],wide);
                std::vector<Call> observed;
                radarmarker::forEachLegacyPiece(ox,oy,scale,size[0],size[1],radar,
                    layout[0],layout[1],wide,[&](Rect src,Rect dst){
                        check(src.width==dst.width && src.height==dst.height,
                              "legacy contract emits no resampling");
                        check(contains(radar,dst.x,dst.y) &&
                              contains(radar,dst.x+dst.width-1,dst.y+dst.height-1),
                              "legacy call within radar clip");
                        observed.push_back({src.x,src.y,src.width,src.height,dst.x,dst.y});
                    });
                check(expected==observed,"old native/wide/View World positive draw calls identical");
                ++cases;
            }
    std::printf("Legacy native/wide/View World draw calls identical: %u geometries\n",cases);
}

void fixture(Rect target,int edge)
{
    std::vector<u16> framebuffer(screenW*screenH,sentinel);
    std::vector<unsigned> writes(screenW*screenH,0);
    int count=0;
    check(radarmarker::forEachPiece(source,target,clip,edge,[&](Rect s,Rect d){
        ++count;
        check(s.width==d.width && s.height==d.height && s.width>0 && s.height>0,
              "no stretch or empty pieces");
        for (int y=0;y<d.height;++y) for (int x=0;x<d.width;++x) {
            const int dx=d.x+x,dy=d.y+y;
            check(contains(clip,dx,dy) && contains(target,dx,dy),"screen/radar/target bounds");
            const int at=dy*screenW+dx;
            check(++writes[at]==1,"pieces never overlap");
            const auto color=pixel(s.x+x,s.y+y);
            if (color) framebuffer[at]=color;
        }
    }),"valid marker geometry accepted");
    if (target.width==source.width && target.height==source.height &&
        contains(clip,target.x,target.y) && contains(clip,target.x+target.width-1,target.y+target.height-1))
        check(count==1,"native dimensions use one unchanged source copy");
    for (int y=0;y<screenH;++y) for (int x=0;x<screenW;++x) {
        const size_t at=y*screenW+x;
        const bool inside=contains(clip,x,y) && contains(target,x,y);
        u16 expected=sentinel;
        if (inside) {
            const int sx=original(x-target.x,source.width,target.width,edge)+source.x;
            const int sy=original(y-target.y,source.height,target.height,edge)+source.y;
            if (const auto color=pixel(sx,sy)) expected=color;
        }
        check(writes[at]==(inside?1u:0u),"every visible pixel covered once and only once");
        check(framebuffer[at]==expected,"native colors/transparency/dash phase match unclipped reference");
    }
    // A clipped true left or top edge must disappear, not become a new
    // vertical/horizontal line painted along the minimap edge.
    if (target.x<clip.x && target.x+target.width>clip.x+1 &&
        target.y+1>=clip.y && target.y+target.height-2<clip.y+clip.height && target.height>=3)
        for (int y=target.y+1;y<target.y+target.height-1;++y)
            check(framebuffer[y*screenW+clip.x]==sentinel,"no artificial vertical frame at clipped left");
    if (target.y<clip.y && target.y+target.height>clip.y+1 &&
        target.x+1>=clip.x && target.x+target.width-2<clip.x+clip.width && target.width>=3)
        for (int x=target.x+1;x<target.x+target.width-1;++x)
            check(framebuffer[clip.y*screenW+x]==sentinel,"no artificial horizontal frame at clipped top");
}
}

int main()
{
    legacyParity();
    for (int edge:{2,3,5}) for (int width:{1,2,5,9,13,17,29,80})
        for (int height:{1,2,4,8,11,19,61})
            for (const auto& pos:std::array<std::array<int,2>,10>{{{24,18},{20,15},{17,20},
                 {25,12},{-8,-4},{63,40},{74,55},{80,60},{-100,-100},{19,14}}})
                fixture({pos[0],pos[1],width,height},edge);
    const Rect padded{1,2,19,18};
    auto opaque=[](int x,int y) { return contains(source,x,y) && pixel(x,y)!=0; };
    const Rect trimmed=radarmarker::trimTransparent(padded,[&](int x,int y){
        check(contains(padded,x,y),"trim only reads declared source bounds");
        return opaque(x,y);
    });
    check(trimmed.x==source.x && trimmed.y==source.y && trimmed.width==source.width &&
          trimmed.height==source.height,"transparent margins removed without losing corners");
    const Rect empty=radarmarker::trimTransparent(padded,[](int,int){ return false; });
    check(empty.width==0 && empty.height==0,"all-transparent frame stays empty");
    const Rect point=radarmarker::trimTransparent(padded,[](int x,int y){ return x==5 && y==7; });
    check(point.x==5 && point.y==7 && point.width==1 && point.height==1,"single opaque pixel kept");
    int calls=0;
    auto draw=[&](Rect,Rect){ ++calls; };
    check(!radarmarker::forEachPiece(source,{20,15,0,11},clip,3,draw),"zero-width marker rejected");
    check(!radarmarker::forEachPiece(source,{20,15,13,11},clip,-1,draw),"negative slice edge rejected");
    check(calls==0,"invalid geometry never invokes the renderer");
    std::puts("Radar native dash crop, corners, palette and clip regression passed (1680 geometries)");
}
