#include "Platform/BattleLayer.h"
#include "Game/queuecard.h"
#include <cstdio>
#include <cstdlib>
using namespace battlelayer;
static void check(bool ok,const char *label) {if(!ok){std::fprintf(stderr,"Failure: %s\n",label);std::exit(1);}}
struct Surface {
    std::vector<u16> data; int pitch,origin;
    Surface(int w,int h,int x,u16 color=0x41c3):data(w*h,color),pitch(w),origin(x){}
    u16* GetMap(int x,int y){return data.data()+pitch*y+x-origin;}
    const u16* GetMap(int x,int y) const{return data.data()+pitch*y+x-origin;}
};
int main() {
    for(int width:{800,960,1060,1200}){
        const Geometry g{width,(800-width)/2};
        Surface s(width,field+nativeH,g.origin);
        Layer l;l.begin(&s,g);
        const auto bar=queuecard::extendedLayout({g.origin,board,width,nativeH+topClear});
        const std::array cells{bar.surrender,bar.retreat,bar.options,bar.autoCombat,bar.unusedControl,bar.cast,bar.wait,bar.defend};
        auto pixel=[&](int x,int y){return l.paint[y*l.rasterWidth()+x];};
        check(g.left().x==3&&g.right().x+g.right().width==g.designWidth()-3&&g.left().width==183&&g.left().height==149,"approved group dimensions and whole viewport inset");
        for(int i=0;i<8;++i){
            const auto a=g.gridCell(i);check(same(cells[i],g.hitCell(i)),"same arranged control and hitbox");
            check(a.width==(i%2?86:87)&&a.height==69,"exact approved individual button boxes");
            check(cells[i].contains(g.origin+g.nx(a.x+a.width/2),field+ny(a.y+a.height/2)),"hit center");
            Surface tile(a.width,a.height,0,0xffff);l.artwork(tile,a);l.copyTo(&s,a);
        }
        for(int first:{0,4}){
            const auto a=g.gridCell(first),b=g.gridCell(first+1),c=g.gridCell(first+2);
            check(b.x-a.x-a.width==buttonGapX&&c.y-a.y-a.height==buttonGapY,"fixed positive shared gap");
            check(pixel(a.x+a.width,a.y+8)==0xffd9c283,"vertical gold rail");
            check(pixel(a.x+8,a.y+a.height+1)==0xffceb77c,"horizontal gold rail");
            check(pixel(a.x,a.y-1)!=argb(0x41c3),"outer bezel directly adjoins cell with no leather moat");
        }
        check(g.capacity()==(width==800?15:width==960?19:width==1060?21:25),"maximum fixed-card capacity at common resolutions");
        for(int i=0;i<g.capacity();++i){
            const auto c=g.card(i);check(c.x+c.width<=g.queueBox().x+g.queueBox().width,"card stays in available fill");
            check(c.width==72&&c.height==100,"fixed card at every viewport");
        }
        check(g.card(g.capacity()).x+72>g.queueBox().x+g.queueBox().width,"capacity is maximal");
        l.queue(g.capacity());l.logTrim();
        // Assert exact changed pixels: only the hovered card's two inner
        // frame rings, never adjacent cards or the content box.
        const auto baseline=l.paint;
        const auto c=g.card(1);
        l.cardHover(1,0x27fa);
        int changed=0;
        for(int y=0;y<H;++y)for(int x=0;x<l.rasterWidth();++x) {
            const int dx=x-c.x,dy=y-c.y;
            const bool inside=dx>=2&&dy>=2&&dx<c.width-2&&dy<c.height-2;
            const bool content=dx>=4&&dy>=4&&dx<c.width-4&&dy<c.height-4;
            if(inside&&!content) {
                check(pixel(x,y)==argb(0x27fa),"inner hover ring exact color");
                ++changed;
            } else check(pixel(x,y)==baseline[y*l.rasterWidth()+x],"all other pixels unchanged");
        }
        check(changed==640,"exact two-ring footprint");
        l.queue(g.capacity());
        check(l.paint==baseline,"clear restores original card frame");
        auto* src=s.GetMap(g.origin,field);
        check(l.compose(src,width)&&!l.compose(src,width),"cache stable");
        check(!l.output[0]&&!l.output[l.rasterWidth()-1],"no outer perimeter");
        const auto a=g.gridCell(0);s.GetMap(g.origin+g.nx(a.x+4),field+ny(a.y+4))[0]^=0xffff;
        check(l.compose(src,width)&&!l.output[(a.y+4)*l.rasterWidth()+a.x+4],"foreground wins");
        std::printf("%d: %d fixed cards, signed hit/paint, rails, free padding, compositing\n",width,g.capacity());
    }
}
