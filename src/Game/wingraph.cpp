#include "prefs.h"

#include "platform.h"
#include <string.h>
#include <algorithm>

#include "wingraph.h"

#include "backdrop.h"
#include "bitmap16.h"
#include "kbwin.h"
#include "misc.h"
#include "mousemgr.h"
#include "palette.h"
#include "resourcemanager.h"
#include "screen.h"
#include "smackmgr.h"
#include "soundmgr.h"
#include "winmgr.h"
#include "Platform/Clock.h"
#include "Platform/Sound.h"

// The display supplies all three color masks when it is created.
platform::ColorMasks PixelFormat = { 0, 0, 0 };

// Drawing and video playback share the front and back buffers.
platform::Surface lpFrontBuffer = NULL;
platform::Surface lpBackBuffer = NULL;
static platform::Surface legacyBackBuffer = NULL;
platform::Surface MouseSurface = NULL;
platform::Surface SaveMouseSurface = NULL;
platform::Surface MouseWorkSurface = NULL;

// InitWin and the window manager's screen bitmap both refer to the back
// buffer.
Bitmap16Bit InitWin(0, 0);

// The player and game palettes are loaded before the first dialog.
TPalette16* gPlayerPalette;
TPalette24* gPlayerPalette24;
TPalette16* gGamePalette;

// Players.pal holds one block of 32 colors for each player. Both
// overloads replace the last 32 entries in the destination palette.
//
//      0                         224        255
//      +-------------------------+------------+
//      |      unchanged          |   player   |
//      +-------------------------+------------+
void SetPlayerPaletteColors(u16* pPalette, i32 whichPlayer)
{
    memcpy(pPalette + 224, &gPlayerPalette->Palette[whichPlayer * 32],
           32 * sizeof(u16));
}

void SetPlayerPaletteColors(TPalette24& pal, i32 whichPlayer)
{
    memcpy(pal.Palette + 224 * 3, gPlayerPalette24->Palette + whichPlayer * 32 * 3,
           32 * 3);
}

// Both bitmaps draw into the memory of the back buffer.
static void ReferenceBackBuffer()
{
    const platform::SurfacePixels surface = platform::surfacePixels(lpBackBuffer);
    if (gpWindowManager->screenBitmap)
        gpWindowManager->screenBitmap->referenceScreen(surface.width, surface.height,
                                                       surface.pitch, surface.pixels,
                                                       screenMargin());
    InitWin.referenceScreen(surface.width, surface.height, surface.pitch, surface.pixels,
                            screenMargin());
}

static void MakeBackBuffer()
{
    lpBackBuffer = platform::createSurface(canvasWidth(), canvasHeight());
    ReferenceBackBuffer();
}

bool SwitchBattleBackBuffer(bool extended)
{
    const i32 nextHeight = extended ? platform::kBattleCanvasHeight : SCREEN_HEIGHT;
    if (canvasHeight() == nextHeight) return true;
    if (!lpBackBuffer) return false;
    platform::Surface next = legacyBackBuffer;
    const i32 oldWidth=canvasWidth(),nextWidth=platform::windowWidthForHeight(nextHeight);
    if (extended) {
        if (legacyBackBuffer) return false;
        try { next = platform::createSurface(nextWidth, nextHeight); }
        catch (...) { return false; }
        const i32 count=std::min(oldWidth,nextWidth);
        RECT from{(oldWidth-count)/2,0,(oldWidth+count)/2,SCREEN_HEIGHT};
        RECT to{(nextWidth-count)/2,0,(nextWidth+count)/2,SCREEN_HEIGHT};
        platform::blitSurface(next,to,lpBackBuffer,from);
    } else if (!next || platform::surfacePixels(next).width!=nextWidth) return false;
    // Plan the width before allocating the matching back buffer. Pass it
    // into the same atomic texture/CPU transition, avoiding a resize race.
    if (!platform::setWindowHeight(nextHeight,nextWidth)) {
        if (extended) platform::releaseSurface(next);
        return false;
    }
    if (extended) legacyBackBuffer = lpBackBuffer;
    else { platform::releaseSurface(lpBackBuffer); legacyBackBuffer = NULL; }
    lpBackBuffer = next;
    ReferenceBackBuffer();
    return true;
}

// The screen changed its width.
void FitBackBuffer()
{
    platform::releaseSurface(lpBackBuffer);
    MakeBackBuffer();
}

// Copy the changed part of the back buffer to the display. If the pointer
// overlaps it, save the pixels underneath, draw the pointer for the copy,
// then put the original pixels back.
//
//       comb_rect              SaveMouseSurface
//     +--------------+          +--------+
//     |        +-----+--+       |#####   |
//     |        |#####|  |       |#####   |
//     +--------+-----+  |       |        |
//              +--------+       +--------+
//               LastDraw        # overlap
void RobAppBlit(tagRECT* comb_rect)
{
    RECT pointerRect;
    RECT sourceRect;

    if (platform::isMinimized())
        return;

    if (!lpBackBuffer)
        return;
    if (comb_rect->right <= comb_rect->left
        || comb_rect->bottom <= comb_rect->top)
        return;

#if HOMM3_DIALOG_EFFECTS
    RECT area = *comb_rect;
    WidenForBackdrop(&area);
    comb_rect = &area;
    const BackdropInBuffer backdrop(area);
#endif

    // Both surfaces start with the left margin.
    RECT surfaceRect = *comb_rect;
    platform::offsetRect(&surfaceRect, screenMargin(), 0);
    if (gpMouseManager->LastDraw.right <= comb_rect->left
        || comb_rect->right <= gpMouseManager->LastDraw.left
        || gpMouseManager->LastDraw.bottom <= comb_rect->top
        || comb_rect->bottom <= gpMouseManager->LastDraw.top) {
        platform::blitSurface(lpFrontBuffer, surfaceRect, lpBackBuffer, surfaceRect);
    } else {
        while (gpMouseManager->isBusy())
            ;
        platform::intersectRect(&pointerRect, comb_rect, &gpMouseManager->LastDraw);
        sourceRect = pointerRect;
        platform::offsetRect(&sourceRect, -gpMouseManager->LastDraw.left,
                   -gpMouseManager->LastDraw.top);
        RECT backPointerRect = pointerRect;
        platform::offsetRect(&backPointerRect, screenMargin(), 0);
        platform::blitSurface(SaveMouseSurface, sourceRect, lpBackBuffer, backPointerRect);
        const bool showsPointer = gpMouseManager->IsVis() && gpMouseManager->Sprite
            && gpMouseManager->GetFrame() >= 0;
        if (showsPointer)
            gpMouseManager->Sprite->Draw(0, gpMouseManager->GetFrame(),
                pointerRect.left - gpMouseManager->ImageX,
                pointerRect.top - gpMouseManager->ImageY,
                pointerRect.right - pointerRect.left, pointerRect.bottom - pointerRect.top,
                InitWin.GetMap() - screenMargin(),
                backPointerRect.left, pointerRect.top, canvasWidth(),
                InitWin.GetHeight(), InitWin.GetPitch(), false, true);

        platform::blitSurface(lpFrontBuffer, surfaceRect, lpBackBuffer, surfaceRect);

        if (showsPointer)
            platform::blitSurface(lpBackBuffer, backPointerRect, SaveMouseSurface, sourceRect);
    }
}

// Create the display and the surfaces, before the first dialog.
void InitGraphics()
{
    lpFrontBuffer = platform::openScreen(&PixelFormat);
    ResourceManager::SetPixelFormat(PixelFormat.red, PixelFormat.green, PixelFormat.blue);

    MakeBackBuffer();

    // The pointer image, drawn with cyan as its transparent colour.
    MouseSurface = platform::createSurface(64, 64);
    platform::setTransparentColor(MouseSurface, RGBto16(0, 255, 255));
    // The screen under the pointer, saved while it is drawn.
    SaveMouseSurface = platform::createSurface(64, 64);
    // The work surface fits the old and new cursor rectangles together
    // when they overlap.
    MouseWorkSurface = platform::createSurface(128, 128);
}

void CleanUpWinGraphics()
{
    if (!lpFrontBuffer)
        return;
    platform::releaseSurface(lpFrontBuffer);
    platform::releaseSurface(lpBackBuffer);
    if (legacyBackBuffer) platform::releaseSurface(legacyBackBuffer);
    legacyBackBuffer = NULL;
    platform::releaseSurface(MouseSurface);
    platform::releaseSurface(SaveMouseSurface);
    platform::releaseSurface(MouseWorkSurface);
    lpFrontBuffer = lpBackBuffer = NULL;
    MouseSurface = SaveMouseSurface = MouseWorkSurface = NULL;
    platform::setFullScreen(false);
}

// Music and movies wait while the window changes.
void SetFullScreenStatus(i32 bFullScreenOn)
{
    if (bFullScreenOn == gConfig.wc.bFullScreen)
        return;

    if (MP3stream)
        platform::pauseMusic(MP3stream, true);
    VideoPause();
    platform::sleep(100);

    gConfig.wc.bFullScreen = bFullScreenOn;
    platform::setFullScreen(bFullScreenOn != 0);
    KBChangeMenu(NULL);

    if (MP3stream)
        platform::pauseMusic(MP3stream, false);
    VideoResume();
    platform::sleep(100);
    gpWindowManager->UpdateScreen();
    WritePrefs();
}
