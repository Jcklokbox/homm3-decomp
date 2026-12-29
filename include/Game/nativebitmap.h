#ifndef HOMM3_NATIVEBITMAP_H
#define HOMM3_NATIVEBITMAP_H

#include "bitmap16.h"
#include "bitmap816.h"
#include "nativeskin.h"

// Shared native bitmap skin fitting, used when a game widget is given more
// room without stretching the original indexed texture or bevel pixels.
inline void drawFittedNativeBitmap(Bitmap816* source, Bitmap16Bit* dest,
    nativeskin::Rect box,i32 edgeX,i32 edgeY,bool transparent=false)
{
    if (!source || !dest) return;
    nativeskin::forEachSlice({0,0,source->GetWidth(),source->GetHeight()},box,edgeX,edgeY,
        [&](nativeskin::Rect src,nativeskin::Rect out) {
            source->Draw(src.x,src.y,src.width,src.height,dest,out.x,out.y,transparent);
        });
}

#endif
