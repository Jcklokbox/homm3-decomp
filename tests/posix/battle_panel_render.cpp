// Actual presentation with a synthetic encoded DEF, no commercial data.
// The production SDL pass and logical hit geometry render the same frame.
#include "Platform/Window.h"
#include "Platform/Surface.h"
#include "../../src/Platform/Host.h"
#include "../../src/Platform/Window.h"
#include "Game/queuecard.h"
#include "Game/nativesprite.h"
#include "Game/battlebuttonskin.h"
#include "Game/battlepanelpaint.h"
#include "cspriteframe.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <string>
using namespace platform::window;
namespace bl=battlelayer;
namespace {
void check(bool c,const char* m){if(!c){std::fprintf(stderr,"Panel render: %s (%s)\n",m,SDL_GetError());std::exit(1);}}
struct Temp {
 std::string p;
 Temp(){std::string n=(std::filesystem::temp_directory_path()/"homm3-panel-XXXXXX").string();if(char*s=::mkdtemp(n.data()))p=s;}
 ~Temp(){std::error_code ec;if(!p.empty())std::filesystem::remove_all(p,ec);}
};
constexpr u16 leather=0x49a4,board=0x2164,highlight=0xffc0,shadow=0x0821,head=0xf800,foot=0x07e0;
}
int main(int argc,char**){
 const bool fsr=argc>1;
 Temp t;if(t.p.empty())return 77;
 setenv("HOMM3_DATA",t.p.c_str(),1);setenv("HOMM3_USER_DATA",(t.p+"/user").c_str(),1);
 setenv("HOMM3_INPUT_RECORD","off",1);setenv("HOMM3_SCREEN_WIDTH","800",1);setenv("HOMM3_SCALE","nearest",1);
 SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,fsr?"opengles2":"software",SDL_HINT_OVERRIDE);
 if(!platform::host::startup())return 77;
 platform::WindowSetup setup{};setup.title="Synthetic combat panel";
 if(!platform::openWindow(setup)){platform::host::shutdown();return 77;}
 int count=0;SDL_Window** wins=SDL_GetWindows(&count);SDL_Window* win=count==1?wins[0]:nullptr;SDL_free(wins);
 SDL_Renderer* renderer=win?SDL_GetRenderer(win):nullptr;
 if(!renderer){platform::host::shutdown();return 77;}
 platform::ColorMasks masks{};auto front=platform::openScreen(&masks);
 check(platform::setWindowHeight(kBattleHeight),"enter combat");
 if(fsr) check(platform::setGraphicsFilter(platform::GraphicsFilter::Fsr) && platform::effectiveGraphicsFilter()==platform::GraphicsFilter::Fsr,"active FSR renderer");
 if(!fsr) check(SDL_SetWindowSize(win,1460,1173),"size physical output");
 SDL_PumpEvents();SDL_Delay(10);
 // A genuine native font taller than the old logical round-number box.
 // Prove the glyph is visible without any commercial font bytes.
 font::TFontSpec spec{};spec.height=23;spec.abc['2'].abcB=7;
 std::vector<u8> glyph(7*23,0);
 for(int y=1;y<22;++y)for(int x=1;x<6;++x)if(y<4||y>18||x==3)glyph[y*7+x]=255;
 font tall("fixture.fnt",spec,glyph.size(),glyph.data());
 TPalette16 fp;for(auto& c:fp.Palette)c=0xffdf;tall.SetPalette(fp);
 Bitmap16Bit number(72,100);number.FillRect(0,0,72,100,0x41c3);
 battlepaint::text(number,&tall,"2",{4,9,64,43},font::HEADING);
 int visible=0;
 for(int y=0;y<100;++y)for(int x=0;x<72;++x)if(*number.GetMap(x,y)!=0x41c3){
    check(x>=4&&x<68&&y>=9&&y<52,"complete text stays in allocated raster");++visible;
 }
 check(visible>60,"tall round number is rendered, not omitted");
 Bitmap16Bit native(800,kBattleHeight);
 native.FillRect(0,0,800,kBattleHeight,leather);
 native.FillRect(0,0,800,bl::board,board);
 // Original synthetic native button skin: two frame pixels, unique red
 // crown and green foot near their respective art edges, no duplicated art.
 TPalette16 palette;for(auto& c:palette.Palette)c=0;
 palette.Palette[10]=leather;palette.Palette[11]=highlight;palette.Palette[12]=shadow;
 palette.Palette[13]=head;palette.Palette[14]=foot;
 std::vector<u8> raw(48*36,10);
 for(int y=0;y<36;++y)for(int x=0;x<48;++x){
  if(y<2||x<2)raw[y*48+x]=11;
  else if(y>=34||x>=46)raw[y*48+x]=12;
  else if(x>=15&&x<33&&y>=3&&y<7)raw[y*48+x]=13;
  else if(x>=15&&x<33&&y>=29&&y<33)raw[y*48+x]=14;
  // One connected cross touches every edge and is intentionally painted
  // after the bevel, so the V20 split would tear it apart.
  if((x>=22&&x<27)||(y>=16&&y<21))raw[y*48+x]=14;
 }
 CSprite sprite("synthetic.def",RType_interface,48,36);sprite.AllocateSeq(0,1);sprite.SetPalette(palette.Palette);
 auto frame=std::make_unique<CSpriteFrame>("test",48,36,raw.data(),raw.size());
 frame->Encode(eEncodeGeneralRLE);sprite.AddFrame(0,frame.get());
 auto& layer=bl::panel();layer.begin(&native);
 for(int i=0;i<8;++i){
  const auto r=bl::hitCell(i),a=bl::art(i);
  const CSprite* chosen=i==4?nullptr:&sprite;
  check(battlebutton::draw(chosen,0,nullptr,&native,r),"native DEF");
  Bitmap16Bit physical(a.width,a.height);physical.FillRect(0,0,a.width,a.height,leather);
  check(battlebutton::draw(chosen,0,nullptr,&physical,{0,0,a.width,a.height},true,i),"physical DEF");
  layer.remember(&native,r);layer.artwork(physical,a);
 }
 const auto q=queuecard::cards(true,15,0);
 for(int i=0;i<q.count;++i){auto p=q.portrait(i),n=q.countBox(i);native.FillRect(p.x,p.y,p.width,p.height,0x295f);native.FillRect(n.x,n.y,n.width,n.height,0x8880);}
 const auto layout=queuecard::layout(true);layer.remember(&native,layout.queue);
 layer.queue(15);for(int i=0;i<15;++i)layer.health(i,50);
 layer.logTrim();
 for(int y=0;y<height();++y)std::copy_n(native.GetMap(0,y),800,screen()+y*width());
 check(drawForTest(),"production presentation");
 SDL_Surface* image=SDL_RenderReadPixels(renderer,nullptr);check(image!=nullptr,"physical readback");
 if(const char* out=std::getenv("HOMM3_PANEL_TEST_BMP"))check(SDL_SaveBMP(image,out),"save actual synthetic render");
 SDL_FRect viewport{};int ow=0,oh=0;check(SDL_GetRenderLogicalPresentationRect(renderer,&viewport)&&SDL_GetRenderOutputSize(renderer,&ow,&oh),"viewport");
 const bool full=image->w==ow && image->h==oh;
 auto sample=[&](float x,float y){
  const float fx=x/width(),fy=y/height();
  int ix=static_cast<int>((full?viewport.x:0)+(full?viewport.w:image->w)*fx);
  int iy=static_cast<int>((full?viewport.y:0)+(full?viewport.h:image->h)*fy);
  ix=std::clamp(ix,0,image->w-1);iy=std::clamp(iy,0,image->h-1);
  u8 r,g,b,a;check(SDL_ReadSurfacePixel(image,ix,iy,&r,&g,&b,&a),"read pixel");
  return (u32(r)<<16)|(u32(g)<<8)|b;
 };
 auto physical=[&](int x,int y){return sample((x+.5f)*bl::nativeW/bl::W,bl::field+(y+.5f)*bl::nativeH/bl::H);};
 auto gold=[](u32 c){int r=(c>>16)&255,g=(c>>8)&255,b=c&255;return r>140&&g>110&&g>b+30;};
 auto close=[](u32 a,u32 b){for(int i=0;i<3;++i)if(std::abs(int((a>>(8*i))&255)-int((b>>(8*i))&255))>32)return false;return true;};
 check(close(sample(400,bl::board+.7f),bl::argb(leather)),"neutral top clearance is visible");
 auto goldNear=[&](int x,int y){return gold(physical(x,y-1))||gold(physical(x,y))||gold(physical(x,y+1));};
 check(goldNear(200,2)&&goldNear(40,2)&&goldNear(1400,2),"both sides and top card bevel intact");
 check(!gold(physical(0,50))&&!gold(physical(1459,50))&&!gold(physical(730,155)),"no shared side/bottom frame");
 check(goldNear(100,147)&&goldNear(1400,147),"both bottom group frames rendered, no black half");
 const auto a=bl::gridCell(1);
 const auto f=battlebutton::fitWhole({0,0,48,36},battlebutton::artworkBox(a,true,1));
 for(int slot=0;slot<8;++slot) {
    const auto cell=bl::gridCell(slot);
    const auto fit=battlebutton::fitWhole({0,0,48,36},battlebutton::artworkBox(cell,true,slot));
    const int expected=battlebutton::broad(slot)?80:slot%2?83:84;
    check(fit.width==expected&&fit.height==expected*36/48,"unchanged V23 DEF artwork dimensions");
    check(fit.x>cell.x&&fit.y>cell.y&&fit.x+fit.width<cell.x+cell.width&&fit.y+fit.height<cell.y+cell.height,
          "the individual dark contour owns separate pixels");
    check(layer.output[cell.y*bl::W+cell.x+1]==bl::argb(battlebutton::outlineLit),"exact dark top edge");
    check(layer.output[(cell.y+cell.height-1)*bl::W+cell.x+1]==bl::argb(battlebutton::outlineShadow),"exact dark bottom edge");
 }
 auto green=[](u32 c){int r=(c>>16)&255,g=(c>>8)&255,b=c&255;return g>125&&g>r+50&&g>b+50;};
 // Cross continuity after actual presentation, not presence of two pieces.
 const int x=f.x+f.width/2,y=f.y+f.height/2;
 for(int j=f.y+1;j<f.y+f.height-1;++j)check(green(physical(x,j)),"whole vertical stroke");
 for(int i=f.x+1;i<f.x+f.width-1;++i)check(green(physical(i,y)),"whole horizontal stroke");
 auto first=bl::gridCell(0),down=bl::gridCell(2);
 // One design-pixel gap may fall below a physical pixel on the
 // low-resolution offscreen FSR target; inspect its actual layer value
 // and verify the rendered normal-size screenshot separately.
 check(layer.output[y*bl::W+first.x+first.width]!=bl::argb(leather),"vertical gap owns gold rail");
 check(layer.output[(first.y+first.height)*bl::W+first.x+first.width/2]!=bl::argb(leather),"horizontal gap owns gold rail");
 check(down.y-first.y-first.height==bl::buttonGapY,"gap owned by group background");
 check(layer.output[(bl::left.y+bl::groupBorder-1)*bl::W+first.x+first.width/2]!=bl::argb(leather),
       "outer frame directly touches the complete button cell");
 for(int yy=a.y;yy<a.y+a.height;++yy)for(int xx=a.x;xx<a.x+a.width;++xx)
    if(!f.contains(xx,yy))check(!green(layer.output[yy*bl::W+xx]),"edge extension never duplicates a unique glyph");
 if(f.y>a.y)check(!green(layer.output[a.y*bl::W+a.x+a.width/2]),"content stays inside full frame, no extra border");
 if(const char* out=std::getenv("HOMM3_PANEL_TEST_BMP"))check(SDL_SaveBMP(image,out),"save actual synthetic render");
 std::printf("Production SDL frame %dx%d: top clearance, independent borders, flush shared rails and connected edge-crossing DEF (%dx%d) passed\n",image->w,image->h,f.width,f.height);
 SDL_DestroySurface(image);layer.clear();check(platform::setWindowHeight(kHeight),"exit battle");
 platform::releaseSurface(front);platform::host::shutdown();return 0;
}
