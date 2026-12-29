#ifndef HOMM3_MAPDRAG_H
#define HOMM3_MAPDRAG_H

#include "message.h"
#include <algorithm>
#include <limits>

namespace mapdrag {

constexpr bool isDragPress(i32 id) { return id==MESSAGE_LEFT_BUTTON_DOWN; }
constexpr bool isDragRelease(i32 id) { return id==MESSAGE_LEFT_BUTTON_UP; }
enum class Release { Pass, Click, Pan, Suppressed };

// Left-button intent is not decided by a down event alone. Preserve an
// ordinary click if released before dragging; once a drag begins, neither
// its release nor a later return to the starting point is another click.
struct MapDragGesture {
    enum class State { Idle, Pending, Dragging, Suppressed };
    static constexpr i32 threshold = 4; // logical screen pixels
    State state = State::Idle;
    i32 startX = 0, startY = 0, x = 0, y = 0;

    void begin(i32 px, i32 py)
    {
        state=State::Pending;
        startX=x=px;
        startY=y=py;
    }
    constexpr bool pending() const { return state==State::Pending; }
    constexpr bool dragging() const { return state==State::Dragging; }
    constexpr bool suppressed() const { return state==State::Suppressed; }
    constexpr bool active() const { return state!=State::Idle; }

    // Pending motion below the threshold stays part of the original press.
    // On the first drag frame include all displacement from the press;
    // later frames use incremental motion. Camera moves opposite the hand.
    bool move(i32 px, i32 py, i32& dx, i32& dy)
    {
        dx=dy=0;
        if (!pending() && !dragging())
            return false;
        const i64 fromX=static_cast<i64>(startX)-px;
        const i64 fromY=static_cast<i64>(startY)-py;
        const bool wasPending=pending();
        if (wasPending && fromX > -threshold && fromX < threshold &&
            fromY > -threshold && fromY < threshold) {
            x=px; y=py;
            return false;
        }
        const auto bounded=[](i64 d) {
            return static_cast<i32>(std::clamp<i64>(d,std::numeric_limits<i32>::min(),
                                                      std::numeric_limits<i32>::max()));
        };
        dx=bounded(static_cast<i64>(wasPending?startX:x)-px);
        dy=bounded(static_cast<i64>(wasPending?startY:y)-py);
        x=px; y=py;
        state=State::Dragging;
        return true;
    }

    // The executive has popped this release. Only a genuine click queues
    // the original release, replacing the current message with the saved
    // press. A drag (including final release motion) emits no button pair.
    template<class Queue>
    Release finish(message& event,const message& press,i32& dx,i32& dy,Queue queue)
    {
        dx=dy=0;
        if (!active() || !isDragRelease(event.id)) return Release::Pass;
        if (suppressed()) { reset(); return Release::Suppressed; }
        const bool pan=move(event.mouseX,event.mouseY,dx,dy);
        reset();
        if (pan) return Release::Pan;
        queue(event);
        event=press;
        return Release::Click;
    }

    // A dialog/turn/focus change invalidates this gesture. Swallow any
    // following motion and release until the physical button is up.
    void suppress() { if (active()) state=State::Suppressed; }
    void reset() { *this=MapDragGesture{}; }
};

} // namespace mapdrag
#endif
