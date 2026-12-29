// Original invented texture/palette fixture. No retail pixel data.
#include "Game/battlecomponents.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include <array>
#include <limits>
using namespace battlecomponents;
namespace {
void check(bool c,const char* message){if(!c){std::fprintf(stderr,"components: %s\n",message);std::exit(1);}}
std::array<int,4> alphaBounds(const std::array<RGBA,canvasW*canvasH>& g){
    std::array<int,4> b{canvasW,canvasH,-1,-1};
    for(int y=0;y<canvasH;++y)for(int x=0;x<canvasW;++x)if(g[y*canvasW+x].a){
        if(x<b[0])b[0]=x;if(y<b[1])b[1]=y;
        if(x>b[2])b[2]=x;if(y>b[3])b[3]=y;
    }
    return b;
}
}
int main(){
    const auto f=std::make_unique<Frames>();
    for(int s=0;s<4;++s)for(int i=0;i<7;++i)for(int y=0;y<36;++y)for(int x=0;x<48;++x){
        const int n=(x*11+y*13+i*7+s*3)%17;
        (*f)[s][i][y*48+x]=static_cast<u16>((8+n%6)<<11|(10+n)<<5|(2+n%7));
    }
    auto a=std::make_unique<Atlas>();
    check(!knownFrames(*f)&&!a->build(*f),"unknown source fingerprint must not apply retail masks");
    // Pure mathematical implementation on an invented test material;
    // runtime never disables the fingerprint requirement.
    check(a->build(*f,false),"mathematical construction on synthetic material");
    for(int i=0;i<7;++i){
        const auto n=alphaBounds(a->glyph[i][0]),p=alphaBounds(a->glyph[i][1]),d=alphaBounds(a->glyph[i][2]),h=alphaBounds(a->glyph[i][3]);
        check(p[0]==n[0]+1&&p[1]==n[1]+1&&p[2]==n[2]+1&&p[3]==n[3]+1,"press translates the same complete alpha support");
        check(d==n&&h==n,"disabled and highlight preserve the same alpha support");
        for(int s=0;s<4;++s){
            for(int width:{86,87,108,138,184}){
                int height=width<90?69:width==108?84:width==138?102:116;
                std::vector<u32> out;
                check(a->render(i,s,width,height,width<90?1.75:2.,width<90,out,width<90?1.72:2.),"all states at real and enlarged sizes fit without glyph clipping");
                check(out.size()==static_cast<size_t>(width)*height,"complete component raster");
                for(auto q:out)check((q>>24)==255,"no holes in the skin");
            }
        }
    }
    std::vector<u32> empty;check(a->render(-1,2,87,69,1.75,true,empty,1.72),"inactive blank shares the state skin");
    check(!a->render(6,0,20,20,1.75,true,empty,1.72),"too-small box rejects a clipped glyph");
    std::puts("Component skin/glyph separation, state/press support, unknown asset fallback, 28 states x five sizes passed.");
}
