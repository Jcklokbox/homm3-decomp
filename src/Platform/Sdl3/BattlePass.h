#pragma once
#include "Platform/BattleLayer.h"

// Included after SDL.h. The game draws a normal 565 surface first. This
// additional pass is kept out of the map filters and honours letterboxing.
namespace battlelayer {
struct Pass {
    SDL_Texture* texture=nullptr;
    int textureWidth=0;
    void close() {
        if(texture) SDL_DestroyTexture(texture);
        texture=nullptr;textureWidth=0;
    }
    bool draw(SDL_Renderer* renderer,const u16* picture,int pitch,int margin) {
        auto& layer=panel();
        if(!layer.active) return true;
        if(textureWidth!=layer.rasterWidth())close();
        if(!texture) {
            texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,layer.rasterWidth(),H);
            if(!texture) return false;
            if(!SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND) ||
               !SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_LINEAR)) {
                close();return false;
            }
            textureWidth=layer.rasterWidth();layer.dirty=true;
        }
        if(layer.compose(picture+field*pitch+margin+layer.geometry.origin,pitch) &&
           !SDL_UpdateTexture(texture,nullptr,layer.output.data(),layer.rasterWidth()*sizeof(u32))) {
            layer.dirty=true;
            return false;
        }
        const SDL_FRect dest{static_cast<float>(margin+layer.geometry.origin),static_cast<float>(field),
                              static_cast<float>(layer.geometry.width),static_cast<float>(nativeH)};
        return SDL_RenderTexture(renderer,texture,nullptr,&dest);
    }
};
}
