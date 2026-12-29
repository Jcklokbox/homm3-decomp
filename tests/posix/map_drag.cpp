// Data-free tests of the production LMB threshold state machine
// and its screen-space displacement through the actual camera transforms.
#include "Game/mapdrag.h"
#include "Game/mapmotion.h"
#include "Game/mapzoom.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using mapdrag::MapDragGesture;

void check(bool ok,const char* reason)
{
    if (!ok) {
        std::fprintf(stderr,"map drag: %s\n",reason);
        std::exit(1);
    }
}

void gesture()
{
    MapDragGesture g;
    int dx=99,dy=99;
    check(!g.active() && !g.move(20,20,dx,dy) && dx==0 && dy==0,"idle ignores motion");
    g.begin(200,100);
    check(g.pending() && !g.dragging(),"press remains pending without a time-based action");
    for (int i=0;i<10000;++i)
        check(!g.move(200,100,dx,dy) && g.pending(),"stationary hold never opens an action");
    check(!g.move(203,103,dx,dy) && g.pending() && dx==0 && dy==0,"subthreshold diagonal");
    check(g.move(204,99,dx,dy) && g.dragging() && dx==-4 && dy==1,
          "first drag includes entire press-to-pointer displacement");
    check(g.move(210,89,dx,dy) && dx==-6 && dy==10,"later drag is incremental");
    check(g.move(200,100,dx,dy) && dx==10 && dy==-11 && g.dragging(),
          "return to press does not turn a drag back into a click");
    g.reset();
    check(!g.active(),"release ends gesture");
    g.begin(200,100);
    g.suppress();
    check(g.active() && g.suppressed() && !g.pending() && !g.dragging(),"focus/dialog cancellation consumes until release");
    dx=99;dy=99;
    check(!g.move(300,300,dx,dy) && dx==0 && dy==0 && g.suppressed(),
          "cancelled gesture cannot move or click");
    g.reset();
    g.begin(99,99);
    check(!g.move(98,96,dx,dy) && g.pending(),"short click remains pending");
    g.reset();
    g.begin(99,99);
    // RouteMapDrag also sends the final UP coordinates through move():
    // a button release after displacement must never synthesize a click
    // just because SDL coalesced the preceding motion event.
    check(g.move(103,99,dx,dy) && g.dragging() && !g.pending(),
          "release crossing threshold suppresses an ordinary click");
    g.reset();
    g.begin(99,99);
    check(!g.move(102,99,dx,dy) && g.pending() && g.startX==99 && g.startY==99,
          "subthreshold release is still click at original press tile");
    g.reset();
    g.begin(99,99);
    check(g.move(95,99,dx,dy) && dx==4 && dy==0,"negative threshold is symmetric");
    g.suppress();
    check(g.suppressed(),"in-progress drag cancels too");
    g.reset();
}

void arbitration()
{
    using mapdrag::Release;
    check(mapdrag::isDragPress(MESSAGE_LEFT_BUTTON_DOWN) &&
          mapdrag::isDragRelease(MESSAGE_LEFT_BUTTON_UP) &&
          !mapdrag::isDragPress(MESSAGE_RIGHT_BUTTON_DOWN) &&
          !mapdrag::isDragRelease(MESSAGE_RIGHT_BUTTON_UP),
          "only left button is captured; right button immediate native path");
    MapDragGesture g;
    std::vector<message> queued;
    auto queue=[&](const message& m){ queued.push_back(m); };
    message press;
    press.id=MESSAGE_LEFT_BUTTON_DOWN;
    press.mouseX=press.codeX=99;
    press.mouseY=press.codeY=120;
    press.qualifier=MESSAGE_MODIFIER_CONTROL;
    message up=press;
    up.id=MESSAGE_LEFT_BUTTON_UP;
    up.mouseX=up.codeX=102;
    up.qualifier=0;
    int dx,dy;
    // Each of two ordinary clicks, one held with repeated idle sampling,
    // forwards exactly its press and queues exactly its physical release.
    for (int click=0;click<2;++click) {
        g.begin(press.mouseX,press.mouseY);
        if (click) for (int i=0;i<1000;++i)
            check(!g.move(99,120,dx,dy) && g.pending() && queued.empty(),
                  "long stationary hold dispatches no click before release");
        message event=up;
        check(g.finish(event,press,dx,dy,queue)==Release::Click && !g.active() &&
              event.id==press.id && event.mouseX==99 && event.codeX==99 &&
              event.qualifier==MESSAGE_MODIFIER_CONTROL && queued.size()==1 &&
              queued[0].id==up.id && queued[0].mouseX==102 && queued[0].codeX==102 &&
              queued[0].qualifier==0,"click dispatches original down plus one actual up");
        auto replay=queued.front(); queued.clear();
        check(g.finish(replay,press,dx,dy,queue)==Release::Pass && queued.empty(),
              "returned up passes through once and is not another click");
    }
    g.begin(99,120);
    message event=up;
    event.mouseX=event.codeX=103;
    check(g.finish(event,press,dx,dy,queue)==Release::Pan && dx==-4 && dy==0 &&
          !g.active() && queued.empty() && event.id==MESSAGE_LEFT_BUTTON_UP,
          "release-only threshold pans and emits no button pair");
    g.begin(99,120);
    check(g.move(115,110,dx,dy),"drag before up");
    event=up; event.mouseX=99; event.mouseY=120;
    check(g.finish(event,press,dx,dy,queue)==Release::Pan && dx==16 && dy==-10 &&
          !g.active() && queued.empty(),"return to origin still no button pair");
    for (bool dragging:{false,true}) {
        g.begin(99,120);
        if (dragging) g.move(115,110,dx,dy);
        g.suppress();
        event=up;
        check(g.finish(event,press,dx,dy,queue)==Release::Suppressed && !g.active() &&
              dx==0 && dy==0 && queued.empty(),"focus or modal cancellation consumes up without click");
    }
    g.begin(99,120);
    message right=press; right.id=MESSAGE_RIGHT_BUTTON_DOWN;
    check(g.finish(right,press,dx,dy,queue)==Release::Pass && g.pending() && queued.empty(),
          "right press cannot be transformed to held left click");
}

void camera()
{
    constexpr int tile=32,map=144;
    for (const int canvas:{800,960,1060}) {
        const int margin=(canvas-800)/2;
        const int left=8-margin,width=592+2*margin,height=544,top=8;
        const int extra=std::max(0,(margin-8+31)/32);
        const int center=9+extra;
        for (const int zoom:{50,75,100,125,150,200}) {
            const mapzoom::View view(zoom,left,top,width,height);
            for (const int startX:{left+1,left+width/2,left+width-2}) {
                constexpr int startY=200;
                MapDragGesture g;
                g.begin(startX,startY);
                int dx=0,dy=0,rx=0,ry=0,camX=1600,camY=1500;
                const int firstX=camX,firstY=camY;
                const int anchorX=camX+view.nativeX(startX);
                const int anchorY=camY+view.nativeY(startY);
                // Mixed tiny motion after initial threshold; the entire
                // displacement is conserved across frames and zoom levels.
                constexpr std::array<std::array<int,2>,6> moves={{{{2,1}},{{4,-1}},
                    {{11,13}},{{12,12}},{{-5,7}},{{16,-5}}}};
                for (const auto& offset:moves) {
                    const int x=startX+offset[0],y=startY+offset[1];
                    if (!g.move(x,y,dx,dy))
                        continue;
                    camX=mapmotion::clampCamera(camX+mapmotion::apparentToNative(dx,zoom,rx),
                                                 center,map,tile);
                    camY=mapmotion::clampCamera(camY+mapmotion::apparentToNative(dy,zoom,ry),
                                                 8,map,tile);
                    check(std::abs(camX+view.nativeX(x)-anchorX)<=1 &&
                          std::abs(camY+view.nativeY(y)-anchorY)<=1,
                          "grabbed map pixel follows hand to within native rounding");
                }
                check(g.move(startX,startY,dx,dy),"return gesture still dragging");
                camX+=mapmotion::apparentToNative(dx,zoom,rx);
                camY+=mapmotion::apparentToNative(dy,zoom,ry);
                check(camX==firstX && camY==firstY && rx==0 && ry==0,
                      "exact reversal restores original camera at every zoom");
                // Once a drag begins, its motion can cross HUD/map bounds;
                // the camera remains clamped to actual map edges.
                check(g.move(startX+10000,startY+10000,dx,dy),"drag beyond viewport");
                camX=mapmotion::clampCamera(camX+mapmotion::apparentToNative(dx,zoom,rx),
                                             center,map,tile);
                camY=mapmotion::clampCamera(camY+mapmotion::apparentToNative(dy,zoom,ry),
                                             8,map,tile);
                check(camX==-center*tile && camY==-8*tile,"northwest camera bounds");
                check(g.move(startX-10000,startY-10000,dx,dy),"reverse past opposite edge");
                camX=mapmotion::clampCamera(camX+mapmotion::apparentToNative(dx,zoom,rx),
                                             center,map,tile);
                camY=mapmotion::clampCamera(camY+mapmotion::apparentToNative(dy,zoom,ry),
                                             8,map,tile);
                check(camX==(map-1-center)*tile && camY==(map-1-8)*tile,"southeast camera bounds");
                g.reset();
            }
        }
    }
}
}

int main()
{
    gesture();
    arbitration();
    camera();
    std::puts("Map LMB drag state and zoom trajectories passed");
}
