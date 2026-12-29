#pragma once
#include "fixed_ints.h"
#include <array>
#include <vector>
#include <cstdint>
class CSprite;
class Bitmap816;
namespace battlecomponents {
constexpr int sourceW=48,sourceH=36,canvasW=50,canvasH=38,textureSize=128;
using Frame=std::array<u16,sourceW*sourceH>;
using Frames=std::array<std::array<Frame,7>,4>; // state, icon
struct RGB {u8 r,g,b;};
struct RGBA {u8 r,g,b,a;};
struct Atlas {
    // In-memory generated layers only; never ship source texture/glyph RGB.
    std::array<std::array<RGB,textureSize*textureSize>,4> texture;
    std::array<std::array<RGB,sourceW*sourceH>,4> edge;
    std::array<std::array<std::array<RGBA,canvasW*canvasH>,4>,7> glyph;
    bool build(const Frames& raw,bool requireFingerprint=true);
    // Reusable state-aware native component. Scale is UI raster scale,
    // not size of the button. A bigger button never enlarges the glyph.
    bool render(int icon,int state,int width,int height,double scale,bool darkOutline,
                std::vector<u32>& pixels,double glyphScale=0) const;
};
std::uint64_t fingerprint(const Frame& f);
bool knownFrames(const Frames& f);
bool decodeFrame(const CSprite*,int state,Bitmap816* leather,Frame&);
bool drawFromLocal(const CSprite*,int slot,int state,int width,int height,Bitmap816* leather,
                   std::vector<u32>& pixels);
}
