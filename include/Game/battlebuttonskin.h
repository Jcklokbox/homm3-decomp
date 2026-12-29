// Shared by the live game and the local asset diagnostic. No sprite pixels
// are classified as bevel, background or icon: a DEF is a single image.
#pragma once
#include "Platform/BattleLayer.h"
#include "Game/nativesprite.h"
#include "Game/nativebitmap.h"
namespace battlebutton {
using uilayout::Rect;
constexpr Rect fitWhole(Rect source,Rect content) {
    if(source.width<=0||source.height<=0||content.width<=0||content.height<=0)return {content.x,content.y,0,0};
    i32 w=content.width,h=content.height;
    if(static_cast<i64>(w)*source.height>static_cast<i64>(h)*source.width)
        w=std::max<i32>(1,h*source.width/source.height);
    else h=std::max<i32>(1,w*source.height/source.width);
    return uilayout::anchor(content,w,h,uilayout::Align::Center,uilayout::Align::Center);
}
// Genuine local leather fills only the aspect-fit margin. The DEF
// already carries its raised/shadowed bevel; rendering a new border around
// that baked frame would duplicate the contour and reduce the icon.
inline bool draw(const CSprite* sprite,i32 state,Bitmap816* leather,Bitmap16Bit* dest,
                 Rect cell)
{
    if(!dest||cell.width<=0||cell.height<=0)return false;
    if(leather)drawFittedNativeBitmap(leather,dest,{cell.x,cell.y,cell.width,cell.height},0,0);
    if(!sprite) {
        dest->Darken(cell.x,cell.y,cell.width,cell.height);
        return true;
    }
    const auto fit=fitWhole({0,0,sprite->GetWidth(),sprite->GetHeight()},battlelayer::buttonContent(cell));
    return nativesprite::drawWhole(sprite,state,dest,fit);
}
}
