// Asset-free actual DEF raster regression: a unique icon and beveled
// native button frames are scaled once, never tiled in the middle.
#include "Game/nativecombatframe.h"
#include "Game/nativesprite.h"
#include "Game/queuecard.h"
#include "Game/nativeskin.h"
#include "cspriteframe.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <memory>

namespace {
void check(bool ok,const char* msg) {
    if(!ok){std::fprintf(stderr,"native combat skin: %s\n",msg);std::exit(1);}
}
constexpr int sw=48,sh=36;
constexpr u16 guard=0x1234;
void wholeDef()
{
    TPalette16 palette;
    for(auto& p:palette.Palette) p=0;
    palette.Palette[10]=0x4208; // leather
    palette.Palette[11]=0xffc0; // raised highlight
    palette.Palette[12]=0x0821; // shadow
    palette.Palette[13]=0xf800; // unique upper mark
    palette.Palette[14]=0x07e0; // unique lower foot
    palette.Palette[15]=0x001f; // pressed state icon
    std::vector<std::unique_ptr<CSpriteFrame>> frames;
    CSprite sprite("test-button.def",RType_interface,sw,sh);
    sprite.AllocateSeq(0,3); sprite.SetPalette(palette.Palette);
    for(int state=0;state<3;++state) {
        std::vector<u8> raw(sw*sh,10);
        for(int y=0;y<sh;++y) for(int x=0;x<sw;++x) {
            if(y<2 || x<2) raw[y*sw+x]=state==1?12:11;
            else if(y>=sh-2 || x>=sw-2) raw[y*sw+x]=state==1?11:12;
        }
        // Upper mark lies inside the portion a 9-slice extension repeats
        // under the central body. Lower foot is near the bottom, not bevel.
        for(int y=3;y<7;++y) for(int x=15;x<27;++x) raw[y*sw+x]=state==1?15:13;
        for(int y=29;y<33;++y) for(int x=15;x<27;++x) raw[y*sw+x]=14;
        auto frame=std::make_unique<CSpriteFrame>("test-frame.def",sw,sh,raw.data(),raw.size());
        frame->Encode(eEncodeGeneralRLE);sprite.AddFrame(0,frame.get());frames.push_back(std::move(frame));
    }
    // Demonstrate the actual old operation duplicates the upper red
    // mark at the bottom when fitting 48x36 into 46x38.
    const uilayout::Rect box{5,4,46,38};
    Bitmap16Bit old(64,48),canvas(64,48);
    old.FillRect(0,0,64,48,guard);
    nativeskin::forEachSlice({0,0,sw,sh},{box.x,box.y,box.width,box.height},3,3,
        [&](nativeskin::Rect a,nativeskin::Rect b){
            sprite.DrawInterface(0,a.x,a.y,a.width,a.height,&old,b.x,b.y,false);
        });
    bool duplicate=false;
    for(int y=box.y+29;y<box.y+box.height;++y)
        for(int x=box.x;x<box.x+box.width;++x)
            duplicate|=*old.GetMap(x,y)==palette.Palette[13];
    check(duplicate,"old nine-slice repeats unique painted pixels near bottom");
    for(int state=0;state<3;++state){
        canvas.FillRect(0,0,64,48,guard);
        check(nativesprite::drawWhole(&sprite,state,&canvas,box),"actual native DEF render");
        for(int y=0;y<48;++y) for(int x=0;x<64;++x)
            if(!box.contains(x,y)) check(*canvas.GetMap(x,y)==guard,"no paint outside arranged hit rect");
        check(*canvas.GetMap(box.x+3,box.y)==palette.Palette[state==1?12:11],
              "top native bevel survives normal/pressed state");
        check(*canvas.GetMap(box.x+3,box.y+box.height-1)==palette.Palette[state==1?11:12],
              "bottom native bevel survives normal/pressed state");
        bool head=false,foot=false,repeat=false;
        for(int y=box.y;y<box.y+box.height;++y) for(int x=box.x;x<box.x+box.width;++x) {
            const auto color=*canvas.GetMap(x,y);
            if(y<box.y+10 && color==palette.Palette[state==1?15:13]) head=true;
            if(y>box.y+28 && color==palette.Palette[14]) foot=true;
            if(y>box.y+20 && color==palette.Palette[state==1?15:13]) repeat=true;
        }
        check(head&&foot&&!repeat,"complete unique icon top/bottom rendered once");
    }
    std::puts("Old fitted DEF duplication reproduced; whole DEF and raised/pressed/disabled bevels pass");
}
void rail()
{
    auto layout=queuecard::layout(true);
    const auto theme=combatstyle::fromSelection(0xef8c);
    Bitmap16Bit b(800,platform::kBattleCanvasHeight);
    b.FillRect(0,0,800,platform::kBattleCanvasHeight,guard);
    // Real native frame renderer, then simulate foreground groups, cards
    // and a partial board repaint within its own 556px bounds.
    combatstyle::drawFrame(&b,layout.bar,theme,false,3);
    auto repaint=[&](uilayout::Rect r){ b.FillRect(r.x,r.y,r.width,r.height,0x5678); };
    for(auto r:{layout.leftGroup,layout.rightGroup,layout.queue,layout.log}) repaint(r);
    repaint({0,0,800,556});
    for(int x=1;x<799;++x){
        check(*b.GetMap(x,layout.bar.y)==theme.outline,"upper outer trim retained");
        check(*b.GetMap(x,layout.bar.y+1)==theme.gold,"gold top rail survives foreground");
        check(*b.GetMap(x,layout.bar.y+layout.bar.height-2)==theme.gold,"gold lower rail retained");
    }
    check(layout.queue.y==layout.bar.y+2 && layout.leftGroup.y==layout.queue.y &&
          layout.log.y+layout.log.height<=layout.bar.y+layout.bar.height-4,
          "rail space is outside all content and input");
    std::puts("Native top/bottom rails survive independent board/UI foreground repaint");
}
}
int main(){wholeDef();rail();}
