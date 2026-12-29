#include "Game/battlecomponents.h"
#include "battlecomponentmetadata.h"
#include "Game/nativebitmap.h"
#include "Game/battlebuttonskin.h"
#include "resourcemanager.h"
#include "csprite.h"
#include "bitmap16.h"
#include <zlib.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <numeric>
#include <vector>

namespace battlecomponents {
namespace {
namespace meta=battlecomponents_metadata;
constexpr int n=sourceW*sourceH,ts=textureSize,tn=ts*ts;
using Color=std::array<double,3>;
using Complex=std::complex<double>;
constexpr double pi=3.141592653589793238462643383279502884;
constexpr int pos(int y,int x){return y*sourceW+x;}
constexpr bool outer(int y,int x){return x<2||x>=46||y<2||y>=34;}
Color from565(u16 p){return {double(((p>>11)&31)*255/31),double(((p>>5)&63)*255/63),double((p&31)*255/31)};}
u32 argb(RGB p){return 0xff000000u|(u32(p.r)<<16)|(u32(p.g)<<8)|p.b;}
RGB rgb(const Color& v){return {static_cast<u8>(v[0]),static_cast<u8>(v[1]),static_cast<u8>(v[2])};}
double luma(const Color& v){return .299*v[0]+.587*v[1]+.114*v[2];}
double clipped(double x){return std::clamp(x,0.,255.);}
double median(std::vector<double>& a){
    std::sort(a.begin(),a.end());const auto k=a.size()/2;
    return a.size()%2?a[k]:(a[k-1]+a[k])*.5;
}
Color median(const std::vector<Color>& a){
    Color out{};for(int c=0;c<3;++c){
        std::vector<double> v;v.reserve(a.size());for(auto p:a)v.push_back(p[c]);
        out[c]=median(v);
    }
    return out;
}
double opacity(int icon,int y,int x){
    return y>=0&&y<sourceH&&x>=0&&x<sourceW?meta::alpha[icon][pos(y,x)]/255.:0.;
}
using Raw=std::vector<Color>; // state-major, then icon, row, column
const Color& at(const Raw& f,int state,int icon,int y,int x){return f[(state*7+icon)*n+pos(y,x)];}
struct Background {
    std::array<Color,4> fallback{};
    std::vector<Color> pooled=std::vector<Color>(4*n);
    const Color& at(int s,int y,int x)const{return pooled[s*n+pos(y,x)];}
};
Background estimate(const Raw& raw){
    Background b;
    for(int s=0;s<4;++s){
        std::vector<Color> swatches;
        for(int y=5;y<30;++y){
            for(int x=4;x<12;++x)swatches.push_back(at(raw,s,0,y,x));
            for(int x=37;x<44;++x)swatches.push_back(at(raw,s,0,y,x));
        }
        b.fallback[s]=median(swatches);
        const int off=s==1?1:0;
        for(int y=0;y<sourceH;++y)for(int x=0;x<sourceW;++x){
            std::vector<Color> samples;
            for(int i=0;i<7;++i)if(opacity(i,y-off,x-off)<=.08)samples.push_back(at(raw,s,i,y,x));
            b.pooled[s*n+pos(y,x)]=samples.empty()?b.fallback[s]:median(samples);
        }
    }
    return b;
}
void reconstruct(const Raw& raw,const Background& b,Atlas& atlas){
    for(int i=0;i<7;++i)for(int s=0;s<4;++s){
        auto& result=atlas.glyph[i][s];result.fill(RGBA{0,0,0,0});
        const int off=s==1?1:0;
        std::array<Color,n> aligned{};
        for(int y=0;y<sourceH-off;++y)for(int x=0;x<sourceW-off;++x)
            aligned[pos(y,x)]=at(raw,s,i,y+off,x+off);
        Color slope{1,1,1},intercept{};
        if(s)for(int c=0;c<3;++c){
            double sx=0,sy=0,sxx=0,sxy=0;int count=0;
            for(int y=0;y<sourceH-off;++y)for(int x=0;x<sourceW-off;++x){
                if(opacity(i,y,x)<.98||outer(y,x)||(s==3&&(x<3||x>=45||y<3||y>=33)))continue;
                const double a=at(raw,0,i,y,x)[c],v=aligned[pos(y,x)][c];
                if(a<=4||v>=248)continue;
                sx+=a;sy+=v;sxx+=a*a;sxy+=a*v;++count;
            }
            if(count>8){
                const double den=count*sxx-sx*sx;
                if(std::abs(den)>1e-9){slope[c]=(count*sxy-sx*sy)/den;intercept[c]=(sy-slope[c]*sx)/count;}
            }
        }
        for(auto r:meta::repairs)if(r.icon==i&&r.state==s)for(int c=0;c<3;++c)
            aligned[pos(r.y,r.x)][c]=clipped(slope[c]*at(raw,0,i,r.y,r.x)[c]+intercept[c]);
        for(int y=0;y<sourceH;++y)for(int x=0;x<sourceW;++x){
            const auto a=opacity(i,y,x);if(a==0)continue;
            Color base=y+off<sourceH&&x+off<sourceW?b.at(s,y+off,x+off):b.fallback[s];
            if(a<1&&!outer(y,x)){
                std::vector<Color> clean;
                for(int yy=std::max(0,y-4);yy<std::min(sourceH,y+5);++yy)
                    for(int xx=std::max(0,x-4);xx<std::min(sourceW,x+5);++xx)
                        if(opacity(i,yy,xx)<.05&&!outer(yy,xx))clean.push_back(aligned[pos(yy,xx)]);
                if(clean.size()>=4){const auto med=median(clean);for(int c=0;c<3;++c)base[c]=.45*base[c]+.55*med[c];}
            }
            Color out{};
            for(int c=0;c<3;++c)out[c]=std::nearbyint(clipped((aligned[pos(y,x)][c]-(1-a)*base[c])/std::max(a,.12)));
            result[(y+off)*canvasW+x+off]={static_cast<u8>(out[0]),static_cast<u8>(out[1]),static_cast<u8>(out[2]),meta::alpha[i][pos(y,x)]};
        }
    }
}
// Independent white field, not asset data. Decode exact little-endian IEEE
// float32 seed samples with the zlib already linked by the game.
bool whiteNoise(std::vector<double>& out){
    if(sizeof(float)!=4||!std::numeric_limits<float>::is_iec559)return false;
    std::vector<unsigned char> bytes(4*tn*4);uLongf count=bytes.size();
    if(uncompress(bytes.data(),&count,meta::gaussian_deflate,sizeof(meta::gaussian_deflate))!=Z_OK||count!=bytes.size())return false;
    out.resize(4*tn);
    for(size_t i=0;i<out.size();++i){
        const auto p=bytes.data()+4*i;
        const std::uint32_t v=std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);
        float f;std::memcpy(&f,&v,4);out[i]=f;
    }
    return true;
}
void fft(Complex* a,bool inverse){
    for(int i=1,j=0;i<ts;++i){int bit=ts>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(a[i],a[j]);}
    for(int len=2;len<=ts;len*=2){
        const double ang=(inverse?2.:-2.)*pi/len;const Complex root(std::cos(ang),std::sin(ang));
        for(int i=0;i<ts;i+=len){
            Complex w(1,0);
            for(int j=0;j<len/2;++j){
                const Complex u=a[i+j],v=a[i+j+len/2]*w;
                a[i+j]=u+v;a[i+j+len/2]=u-v;w*=root;
            }
        }
    }
    if(inverse)for(int i=0;i<ts;++i)a[i]/=ts;
}
void fft2(std::vector<Complex>& a,bool inverse){
    for(int y=0;y<ts;++y)fft(a.data()+y*ts,inverse);
    std::array<Complex,ts> col;
    for(int x=0;x<ts;++x){
        for(int y=0;y<ts;++y)col[y]=a[y*ts+x];
        fft(col.data(),inverse);for(int y=0;y<ts;++y)a[y*ts+x]=col[y];
    }
}
bool cleanPixel(int state,int icon,int y,int x){
    if(y<3||y>=33||x<3||x>=45)return false;
    if(icon==4&&y>=(state==1?32:31))return false;
    if(icon==2&&y>=(state==1?31:30)&&x>=28&&x<37)return false;
    const int off=state==1?1:0;
    for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx)
        if(std::abs(dy)+std::abs(dx)<=2&&opacity(icon,y+dy-off,x+dx-off)>.015)return false;
    return true;
}
bool textures(const Raw& raw,const std::vector<double>& noise,Atlas& atlas){
    for(int s=0;s<4;++s){
        std::vector<Color> samples;std::array<bool,7*n> mask{};std::array<double,7*n> v{};
        double sum=0;
        for(int i=0;i<7;++i)for(int y=0;y<sourceH;++y)for(int x=0;x<sourceW;++x){
            const int j=i*n+pos(y,x);v[j]=luma(at(raw,s,i,y,x));
            if(cleanPixel(s,i,y,x)){mask[j]=true;samples.push_back(at(raw,s,i,y,x));sum+=v[j];}
        }
        if(samples.size()<100)return false;
        const double mu=sum/samples.size();for(auto& z:v)z-=mu;
        std::vector<Complex> cov(tn),z(tn);
        const auto taper=[](int d){return std::abs(d)<=1?1.:(1+std::cos(pi*(std::abs(d)-1)/6.))*.5;};
        for(int dy=-6;dy<=6;++dy)for(int dx=-6;dx<=6;++dx){
            double value=0;int count=0;
            for(int i=0;i<7;++i)for(int y=std::max(0,-dy);y<sourceH-std::max(0,dy);++y)
                for(int x=std::max(0,-dx);x<sourceW-std::max(0,dx);++x){
                    const int a=i*n+pos(y,x),b=i*n+pos(y+dy,x+dx);
                    if(mask[a]&&mask[b]){value+=v[a]*v[b];++count;}
                }
            cov[((dy+ts)%ts)*ts+(dx+ts)%ts]=count>50?value/count*taper(dy)*taper(dx):0.;
        }
        for(int j=0;j<tn;++j)z[j]=noise[s*tn+j];
        fft2(cov,false);fft2(z,false);
        for(int j=0;j<tn;++j)z[j]*=std::sqrt(std::max(0.,cov[j].real()));
        fft2(z,true);
        std::stable_sort(samples.begin(),samples.end(),[](const Color& a,const Color& b){return luma(a)<luma(b);});
        std::vector<int> order(tn);std::iota(order.begin(),order.end(),0);
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return z[a].real()<z[b].real();});
        for(int j=0;j<tn;++j)atlas.texture[s][order[j]]=rgb(samples[static_cast<size_t>(j)*samples.size()/tn]);
    }
    return true;
}
// Pillow-style separable bilinear resize of native bevel strips. The
// approved prototype rounds its positive filter coefficients to 22 bits.
struct Filter {int first;std::vector<int> weight;};
std::vector<Filter> filters(int source,int dest){
    constexpr int precision=1<<22;
    const double scale=double(source)/dest,support=std::max(1.,scale);
    std::vector<Filter> result;result.reserve(dest);
    for(int i=0;i<dest;++i){
        const double center=(i+.5)*scale;
        const int first=std::max(0,static_cast<int>(center-support+.5));
        const int last=std::min(source,static_cast<int>(center+support+.5));
        std::vector<double> w;double sum=0;
        for(int j=first;j<last;++j){const double e=std::max(0.,1.-std::abs((j+.5-center)/support));w.push_back(e);sum+=e;}
        Filter f{first,{}};f.weight.reserve(w.size());
        for(double q:w)f.weight.push_back(static_cast<int>(q/sum*precision+.5));
        result.push_back(std::move(f));
    }
    return result;
}
int channel(RGB p,int c){return c==0?p.r:c==1?p.g:p.b;}
template<class Read>RGB resample(const Filter& f,Read read){
    std::array<int,3> sum{1<<21,1<<21,1<<21};
    for(size_t j=0;j<f.weight.size();++j){const auto p=read(f.first+static_cast<int>(j));for(int c=0;c<3;++c)sum[c]+=f.weight[j]*channel(p,c);}
    return {static_cast<u8>(std::clamp(sum[0]>>22,0,255)),static_cast<u8>(std::clamp(sum[1]>>22,0,255)),static_cast<u8>(std::clamp(sum[2]>>22,0,255))};
}
void bevelPart(const std::array<RGB,n>& edge,int sx,int sy,int sw,int sh,
                std::vector<RGB>& dest,int pitch,int dx,int dy,int dw,int dh){
    if(dw<=0||dh<=0)return;
    const auto fx=filters(sw,dw),fy=filters(sh,dh);
    std::vector<RGB> row(sh*dw);
    for(int y=0;y<sh;++y)for(int x=0;x<dw;++x)
        row[y*dw+x]=resample(fx[x],[&](int j){return edge[pos(sy+y,sx+j)];});
    for(int y=0;y<dh;++y)for(int x=0;x<dw;++x)
        dest[(dy+y)*pitch+dx+x]=resample(fy[y],[&](int j){return row[j*dw+x];});
}
int floorHalf(int v){return v>=0?v/2:(v-1)/2;}
}

std::uint64_t fingerprint(const Frame& f){
    std::uint64_t h=14695981039346656037ULL;
    for(auto v:f){h=(h^(v&255))*1099511628211ULL;h=(h^(v>>8))*1099511628211ULL;}return h;
}
bool knownFrames(const Frames& f){
    for(int s=0;s<4;++s)for(int i=0;i<7;++i)if(fingerprint(f[s][i])!=meta::fingerprints[s][i])return false;
    return true;
}
bool Atlas::build(const Frames& source,bool requireFingerprint){
    if(requireFingerprint&&!knownFrames(source))return false;
    Raw raw;raw.reserve(4*7*n);
    for(auto& s:source)for(auto& button:s)for(auto c:button)raw.push_back(from565(c));
    const auto b=estimate(raw);
    reconstruct(raw,b,*this);
    for(int s=0;s<4;++s)for(int j=0;j<n;++j)edge[s][j]=rgb(b.pooled[s*n+j]);
    std::vector<double> noise;if(!whiteNoise(noise))return false;
    return textures(raw,noise,*this);
}
bool Atlas::render(int icon,int state,int width,int height,double scale,bool darkOutline,std::vector<u32>& pixels,double glyphScale)const{
    if(icon<-1||icon>=7||state<0||state>=4||width<=0||height<=0||scale<=0||scale>4)return false;
    const int inset=darkOutline?1:0,w=width-2*inset,h=height-2*inset,e=state==0?2:3;
    const int b=std::max(1,static_cast<int>(std::floor(e*scale+.5)));
    if(w<=2*b||h<=2*b)return false;
    std::vector<RGB> field(w*h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)
        field[y*w+x]=texture[state][(static_cast<int>(y/scale)%ts)*ts+static_cast<int>(x/scale)%ts];
    const auto part=[&](int sx,int sy,int sw,int sh,int dx,int dy,int dw,int dh){bevelPart(edge[state],sx,sy,sw,sh,field,w,dx,dy,dw,dh);};
    part(0,0,e,e,0,0,b,b);part(48-e,0,e,e,w-b,0,b,b);
    part(0,36-e,e,e,0,h-b,b,b);part(48-e,36-e,e,e,w-b,h-b,b,b);
    part(e,0,48-2*e,e,b,0,w-2*b,b);part(e,36-e,48-2*e,e,b,h-b,w-2*b,b);
    part(0,e,e,36-2*e,0,b,b,h-2*b);part(48-e,e,e,36-2*e,w-b,b,b,h-2*b);
    if(icon>=0){
        const double gs=glyphScale>0?glyphScale:scale;
        if(gs>4)return false;
        const int gw=static_cast<int>(std::floor(canvasW*gs+.5)),gh=static_cast<int>(std::floor(canvasH*gs+.5));
        if(gw<=0||gh<=0)return false;
        const int ox=floorHalf(w-gw),oy=floorHalf(h-gh);
        constexpr i64 total=static_cast<i64>(canvasW)*canvasH*255;
        // Exact source-area coverage in premultiplied colour. At 2x this
        // equals the approved nearest pixel-art composition exactly;
        // noninteger UI scales avoid uneven nearest steps and matte halos.
        for(int y=0;y<gh;++y)for(int x=0;x<gw;++x){
            const i64 top=static_cast<i64>(y)*canvasH,bottom=top+canvasH;
            const i64 left=static_cast<i64>(x)*canvasW,right=left+canvasW;
            i64 a=0,r=0,g=0,b0=0;
            for(int yy=static_cast<int>(top/gh);yy<=static_cast<int>((bottom-1)/gh);++yy){
                const i64 wy=std::min(bottom,static_cast<i64>(yy+1)*gh)-std::max(top,static_cast<i64>(yy)*gh);
                for(int xx=static_cast<int>(left/gw);xx<=static_cast<int>((right-1)/gw);++xx){
                    const i64 wx=std::min(right,static_cast<i64>(xx+1)*gw)-std::max(left,static_cast<i64>(xx)*gw);
                    const auto p=glyph[icon][state][yy*canvasW+xx];const i64 weight=wx*wy*p.a;
                    a+=weight;r+=weight*p.r;g+=weight*p.g;b0+=weight*p.b;
                }
            }
            if(!a)continue;
            const int dx=ox+x,dy=oy+y;
            // Transparent margins may extend outside the inner box, not
            // even a fractional nonzero glyph or shadow pixel.
            if(dx<0||dy<0||dx>=w||dy>=h)return false;
            auto& d=field[dy*w+dx];const i64 rest=total-a;
            d={static_cast<u8>((r+rest*d.r+total/2)/total),
               static_cast<u8>((g+rest*d.g+total/2)/total),
               static_cast<u8>((b0+rest*d.b+total/2)/total)};
        }
    }
    pixels.resize(width*height);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)pixels[(y+inset)*width+x+inset]=argb(field[y*w+x]);
    if(darkOutline){
        const auto light=battlelayer::argb(battlebutton::outlineLit),shadow=battlelayer::argb(battlebutton::outlineShadow);
        for(int x=0;x<width;++x){pixels[x]=light;pixels[(height-1)*width+x]=shadow;}
        for(int y=0;y<height;++y){pixels[y*width]=y==height-1?shadow:light;pixels[y*width+width-1]=shadow;}
    }
    return true;
}
bool decodeFrame(const CSprite* sprite,int state,Bitmap816* leather,Frame& result){
    if(!sprite||!leather||sprite->GetWidth()!=sourceW||sprite->GetHeight()!=sourceH||
       state<0||state>=sprite->GetNumFrames())return false;
    Bitmap16Bit tile(96,80);
    drawFittedNativeBitmap(leather,&tile,{0,0,96,80},0,0);
    sprite->DrawInterface(state,0,0,sourceW,sourceH,&tile,24,22,false);
    for(int y=0;y<sourceH;++y)std::copy_n(tile.GetMap(24,22+y),sourceW,result.data()+y*sourceW);
    return true;
}
bool drawFromLocal(const CSprite* sprite,int slot,int state,int width,int height,Bitmap816* leather,std::vector<u32>& pixels){
    if(slot<0||slot>=8||state<0||state>=4||!leather)return false;
    static bool attempted=false;
    static std::unique_ptr<Atlas> atlas;
    struct Cache {int slot,state,width,height;std::vector<u32> raster;};
    static std::vector<Cache> cache;
    if(!attempted){
        attempted=true;
        auto raw=std::make_unique<Frames>();bool valid=true;
        for(int i=0;i<7;++i){
            char name[20];std::snprintf(name,sizeof(name),"icm%03d.def",i+1);
            CSprite* s=ResourceManager::PointToSpriteResource(name)?ResourceManager::GetSprite(name):nullptr;
            for(int st=0;st<4;++st)if(!decodeFrame(s,st,leather,(*raw)[st][i]))valid=false;
            ResourceManager::Dispose(s);
        }
        if(valid&&knownFrames(*raw)){
            auto result=std::make_unique<Atlas>();
            if(result->build(*raw))atlas=std::move(result);
        }
        std::printf("Combat button components: %s\n",atlas?"native verified masks and covariance texture C":"local assets differ; complete native DEF fallback");
    }
    if(!atlas)return false;
    const int icon=slot<4?slot:slot==4?-1:slot-1;
    if(icon>=0){
        // Localized/replaced resources may change even after atlas creation.
        // A mismatching state always uses the full original button.
        Frame f;if(!decodeFrame(sprite,state,leather,f)||fingerprint(f)!=meta::fingerprints[state][icon])return false;
    } else if(sprite)return false;
    const int s=icon<0?2:state;
    for(const auto& c:cache)if(c.slot==slot&&c.state==s&&c.width==width&&c.height==height){pixels=c.raster;return true;}
    if(!atlas->render(icon,s,width,height,1.75,true,pixels,1.72))return false;
    cache.push_back({slot,s,width,height,pixels});
    return true;
}
}
