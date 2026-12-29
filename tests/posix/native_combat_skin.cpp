// Asset-free actual DEF raster regression: a unique icon and beveled
// native button frames are scaled once, never tiled in the middle.
#include "Game/nativecombatframe.h"
#include "Game/nativesprite.h"
#include "Game/battlebuttonskin.h"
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
    // New counterexample: one connected opaque cross touches all four
    // source edges, including the forbidden V20 two-pixel strips.
    CSprite crossing("cross.def",RType_interface,sw,sh);
    crossing.AllocateSeq(0,1);crossing.SetPalette(palette.Palette);
    std::vector<u8> cross(sw*sh,10);
    for(int y=0;y<sh;++y)for(int x=0;x<sw;++x)
        if((x>=22&&x<27)||(y>=16&&y<21))cross[y*sw+x]=14;
    auto crossFrame=std::make_unique<CSpriteFrame>("cross",sw,sh,cross.data(),cross.size());
    crossFrame->Encode(eEncodeGeneralRLE);crossing.AddFrame(0,crossFrame.get());
    for(i32 state=0;state<3;++state) {
        const auto a=battlelayer::gridCell(1);
        const uilayout::Rect dst{0,0,a.width,a.height};
        Bitmap16Bit tile(a.width,a.height);
        tile.FillRect(0,0,a.width,a.height,guard);
        check(battlebutton::draw(&sprite,state,nullptr,&tile,dst),"complete state frame");
        const auto whole=battlebutton::fitWhole({0,0,sw,sh},battlelayer::buttonContent(dst));
        check(*tile.GetMap(whole.x+5,whole.y)==palette.Palette[state==1?12:11] &&
              *tile.GetMap(whole.x+5,whole.y+whole.height-1)==palette.Palette[state==1?11:12],
              "only the baked DEF's own outer highlight and shadow are painted");
        if(whole.y>0)check(*tile.GetMap(whole.x+5,whole.y-1)==guard,"aspect padding is plain background, no second frame");
        tile.FillRect(0,0,a.width,a.height,guard);
        check(battlebutton::draw(&crossing,0,nullptr,&tile,dst),"edge-crossing frame");
        const auto fit=battlebutton::fitWhole({0,0,sw,sh},battlelayer::buttonContent(dst));
        const int x=fit.x+fit.width/2,y=fit.y+fit.height/2;
        for(int i=fit.y;i<fit.y+fit.height;++i)
            check(*tile.GetMap(x,i)==palette.Palette[14],"complete vertical icon to both edges, no torn tip");
        for(int i=fit.x;i<fit.x+fit.width;++i)
            check(*tile.GetMap(i,y)==palette.Palette[14],"complete horizontal icon to both edges, no torn sides");
        for(int j=0;j<a.height;++j)for(int i=0;i<a.width;++i)
            if(!fit.contains(i,j))check(*tile.GetMap(i,j)!=palette.Palette[14],"no art outside fitted image");
    }
    std::puts("Whole DEF in explicit content box: connected cross reaches all source edges and remains connected, normal/pressed/disabled states and contours passed");
}
void rail()
{
    auto layout=queuecard::layout(true);
    const auto theme=combatstyle::fromSelection(0xef8c);
    Bitmap16Bit b(800,platform::kBattleCanvasHeight);
    b.FillRect(0,0,800,platform::kBattleCanvasHeight,guard);
    // Real native frame renderer, then simulate foreground groups, cards
    // and a partial board repaint within its own 556px bounds.
    // No outer panel frame; only the separate groups own chrome.
    auto repaint=[&](uilayout::Rect r){ b.FillRect(r.x,r.y,r.width,r.height,0x5678); };
    for(auto r:{layout.leftGroup,layout.rightGroup,layout.queue,layout.log}) repaint(r);
    repaint({0,0,800,556});
    for(int x=4;x<796;++x){
        check(*b.GetMap(x,layout.bar.y)!=theme.gold,"no upper rail");
        check(*b.GetMap(x,layout.bar.y+layout.bar.height-1)==guard,"no gold shared lower rail");
    }
    check(layout.queue.y==layout.bar.y+battlelayer::topClear && layout.leftGroup.y==layout.queue.y &&
          layout.log.y+layout.log.height<=layout.bar.y+layout.bar.height-1,
          "foreground starts at the battlefield edge");
    std::puts("Independent group top clearance survives repaint");
}
}
int main(){wholeDef();rail();}
