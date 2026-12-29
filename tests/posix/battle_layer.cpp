#include "Platform/BattleLayer.h"
#include "Game/queuecard.h"
#include <cstdio>
#include <cstdlib>
using namespace battlelayer;
static void check(bool ok,const char *label) {
    if(!ok){std::fprintf(stderr,"Failure: %s\n",label);std::exit(1);}
}
struct Surface {
    std::vector<u16> data;
    int pitch;
    Surface(int w,int h,u16 color=0x41c3):data(w*h,color),pitch(w){}
    const u16* GetMap(int x,int y) const {return data.data()+pitch*y+x;}
};
int main() {
    Layer& l=panel();
    Surface native(800,field+nativeH);
    l.begin(&native);
    auto pixel=[&](int x,int y){return l.paint[y*W+x];};
    for(int x=0;x<W;++x) {
        check(bool(pixel(x,0))==((x>=left.x&&x<left.x+left.width)||(x>=right.x&&x<right.x+right.width)),"individual top borders, no extra rail");
        for(int y=148;y<156;++y)check(pixel(x,y)==0,"no enclosing bottom trim");
    }
    check(!pixel(186,100) && !pixel(186,101),"row gap");
    const auto b=queuecard::layout(true);
    const std::array regions{b.surrender,b.retreat,b.options,b.autoCombat,b.unusedControl,b.cast,b.wait,b.defend};
    std::size_t checked=0;
    for(int i=0;i<8;++i) {
        auto r=gridCell(i);
        check(r.width>=83 && r.height>=68,"contained button size");
        check(!art(i).contains(r.x+r.width,r.y),"art bounded");
        check(same(regions[i],hitCell(i)),"one grid for paint and hit testing");
        check(regions[i].contains(nx(r.x+r.width/2),field+ny(r.y+r.height/2)),"hit center");
        auto a=art(i);
        for(int y=a.y;y<a.y+a.height;++y)
            for(int col=a.x;col<a.x+a.width;++col) {
                check(pixel(col,y)==argb(0x41c3),"uncovered cell is plain native leather before content");
                ++checked;
            }
        Surface tile(a.width,a.height,0xffff);
        l.artwork(tile,a);
    }
    for(auto g:{left,right}) {
        int first=g.x==left.x?0:4;
        for(int y=g.y;y<g.y+g.height;++y)for(int x=g.x;x<g.x+g.width;++x) {
            bool border=x<g.x+groupBorder||x>=g.x+g.width-groupBorder||
                        y<g.y+groupBorder||y>=g.y+g.height-groupBorder;
            bool cell=false;for(int i=first;i<first+4;++i)cell|=gridCell(i).contains(x,y);
            if(!border&&!cell)check(pixel(x,y)==argb(0x41c3),"free padding and gaps remain untouched leather");
        }
        auto a=gridCell(first),next=gridCell(first+1),c=gridCell(first+2);
        check(next.x-(a.x+a.width)==buttonGap && c.y-(a.y+a.height)==buttonGap &&
              a.x-g.x-groupBorder==groupPadding && a.y-g.y-groupBorder==groupPadding,"real gap and free pad");
    }
    l.queue(15);
    l.logTrim();
    const int starts[]={187,259,331,404,476,548,621,693,765,838,910,982,1055,1127,1199};
    for(int i=0;i<15;++i) {
        auto r=card(i);
        check(r.x==starts[i],"card x");
        for(int y=0;y<100;++y)for(int x=0;x<72;++x)
            check(bool(pixel(r.x+x,y))==(x<4||x>=68||y<4||y>=95),"4/4/5/4 card trim");
        l.health(i,32);
        check(pixel(r.x+35,70)!=pixel(r.x+36,70),"half health");
    }
    for(int y=102;y<148;++y) for(int x=186;x<1273;++x)
        check(bool(pixel(x,y))==(x<191||x>=1268||y<107||y>=143),"5px log");
    l.queue(0);
    check(!pixel(187,0)&&!pixel(204,70),"no hidden queue frame");
    auto src=native.data.data()+field*800;
    check(l.compose(src,800)&&!l.compose(src,800),"stable UI cached");
    for(int y=0;y<H;++y)
        check(!l.output[y*W]&&!l.output[y*W+W-1],"no extra outer side trim");
    auto changed=ny(40)*800+nx(44);
    src[changed]^=0xffff;
    check(l.compose(src,800)&&!l.output[40*W+44],"pointer wins");
    src[changed]^=0xffff;
    check(l.compose(src,800)&&l.output[40*W+44],"pointer leaves");
    std::printf("%zu button pixels clear, 15 card borders, log, top, bottom, pointer, caching passed\n",checked);
}
