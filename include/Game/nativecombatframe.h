#ifndef HOMM3_NATIVECOMBATFRAME_H
#define HOMM3_NATIVECOMBATFRAME_H
#include "combatstyle.h"
#include "uilayout.h"
#include "bitmap16.h"

namespace combatstyle {
inline void frameLayer(Bitmap16Bit* screen,uilayout::Rect box,u16 color,bool top)
{
    if(box.width<2 || box.height<2) return;
    if(top) screen->FrameRect(box.x,box.y,box.width,box.height,color);
    else {
        screen->FillRect(box.x,box.y,1,box.height,color);
        screen->FillRect(box.x+box.width-1,box.y,1,box.height,color);
        screen->FillRect(box.x,box.y+box.height-1,box.width,1,color);
    }
}
inline void drawFrame(Bitmap16Bit* screen,uilayout::Rect box,Theme theme,
                      bool selected=false,i32 depth=1,bool top=true)
{
    if (box.width<2 || box.height<2) return;
    const auto inner=[&](uilayout::Rect r) {
        return uilayout::inset(r,{1,top?1:0,1,1});
    };
    if (depth>1) {
        frameLayer(screen,box,theme.outline,top);
        box=inner(box);
    }
    frameLayer(screen,box,selected?theme.selected:theme.gold,top);
    if (depth>2) frameLayer(screen,inner(box),theme.shadow,top);
}
}
#endif
