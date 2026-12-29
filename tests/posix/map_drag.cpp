// Data-free tests of the production RMB threshold/timeout state machine
// and its screen-space displacement through the actual camera transforms.
#include "Game/mapdrag.h"
#include "Game/mapmotion.h"
#include "Game/mapzoom.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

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
    g.begin(200,100,1000);
    check(g.pending() && !g.dragging() && !g.due(1179),"pending before exact delay");
    check(g.due(1180),"stationary hold becomes eligible at 180ms");
    check(!g.move(203,103,dx,dy) && g.pending() && dx==0 && dy==0,"subthreshold diagonal");
    check(g.move(204,99,dx,dy) && g.dragging() && dx==-4 && dy==1,
          "first drag includes entire press-to-pointer displacement");
    check(g.move(210,89,dx,dy) && dx==-6 && dy==10,"later drag is incremental");
    check(g.move(200,100,dx,dy) && dx==10 && dy==-11 && g.dragging() && !g.due(9999),
          "return to press does not turn a drag back into a click");
    g.reset();
    check(!g.active(),"release ends gesture");
    g.begin(200,100,0xfffffff0u);
    check(!g.due(0xfffffff0u+179u) && g.due(0xfffffff0u+180u),"timeout survives tick wrap");
    g.suppress();
    check(g.active() && g.suppressed() && !g.pending() && !g.dragging() &&
          !g.due(0x1000u),"focus/dialog cancellation consumes until release");
    dx=99;dy=99;
    check(!g.move(300,300,dx,dy) && dx==0 && dy==0 && g.suppressed(),
          "cancelled gesture cannot move or click");
    g.reset();
    g.begin(99,99,0);
    check(!g.move(98,96,dx,dy) && g.pending(),"short click remains pending");
    g.reset();
    g.begin(99,99,0);
    // RouteMapDrag also sends the final UP coordinates through move():
    // a button release after displacement must never synthesize a click
    // just because SDL coalesced the preceding motion event.
    check(g.move(103,99,dx,dy) && g.dragging() && !g.pending(),
          "release crossing threshold suppresses an ordinary click");
    g.reset();
    g.begin(99,99,0);
    check(!g.move(102,99,dx,dy) && g.pending() && g.startX==99 && g.startY==99,
          "subthreshold release is still click at original press tile");
    g.reset();
    g.begin(99,99,0);
    check(g.move(95,99,dx,dy) && dx==4 && dy==0,"negative threshold is symmetric");
    g.suppress();
    check(g.suppressed(),"in-progress drag cancels too");
    g.reset();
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
                g.begin(startX,startY,0);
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
    camera();
    std::puts("Map RMB drag state and zoom trajectories passed");
}
