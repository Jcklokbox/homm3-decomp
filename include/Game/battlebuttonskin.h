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
// Leather is local native material, never an invented black matte or a
// sample from an arbitrary corner of a button. The border belongs to the
// destination, not to the DEF. All states have the same hit and paint box.
inline bool draw(const CSprite* sprite,i32 state,Bitmap816* leather,Bitmap16Bit* dest,
                 Rect cell,bool physical)
{
    if(!dest||cell.width<=0||cell.height<=0)return false;
    const int edge=physical?battlelayer::buttonBorder:1,pad=1;
    if(leather)drawFittedNativeBitmap(leather,dest,{cell.x,cell.y,cell.width,cell.height},0,0);
    const auto border=battlelayer::buttonContent(cell,edge,0);
    if(!sprite&&border.width>0&&border.height>0)dest->Darken(border.x,border.y,border.width,border.height);
    // A separate thin native-gold outer contour, with its dark outline
    // preserved. The original DEF's raised frame is drawn intact inside.
    if(physical) {
        dest->FrameRect(cell.x,cell.y,cell.width,cell.height,0x2104);
        dest->FrameRect(cell.x+1,cell.y+1,cell.width-2,cell.height-2,0xd5d0);
    } else dest->FrameRect(cell.x,cell.y,cell.width,cell.height,0xc54d);
    if(!sprite)return true;
    const auto content=battlelayer::buttonContent(cell,edge,pad);
    const auto fit=fitWhole({0,0,sprite->GetWidth(),sprite->GetHeight()},content);
    return nativesprite::drawWhole(sprite,state,dest,fit);
}
}
