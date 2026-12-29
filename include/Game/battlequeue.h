#ifndef HOMM3_BATTLEQUEUE_H
#define HOMM3_BATTLEQUEUE_H

#include "fixed_ints.h"
#include <algorithm>
#include <vector>

namespace battlequeue {

// Only the state needed by NextArmy's deterministic selector. The UI never
// runs new_turn(), a morale/fear roll, a spell, or advances combat state.
struct Unit {
    i32 side, index, speed;
    bool morale, tower, catapult, ammo, done, dead, waiting, reset,
         incapacitated, placementSpeed, siege;
};

inline bool movesFirst(const Unit& a, const Unit& b, bool secondPhase, i32 lastSide)
{
    if (a.morale != b.morale) return a.morale;
    if (a.tower != b.tower) return a.tower;
    if (a.catapult != b.catapult) return a.catapult;
    if (a.speed != b.speed) return secondPhase ? a.speed < b.speed : a.speed > b.speed;
    if (a.side != b.side) return a.side != lastSide;
    return a.index < b.index;
}

inline bool eligible(const Unit& u, bool placement, i32 tactics)
{
    if (u.done || u.dead || u.waiting || (u.reset && u.incapacitated)) return false;
    if (placement && (!u.placementSpeed || (tactics > 0 && u.side != 0)
        || (tactics < 0 && u.side != 1) || u.siege)) return false;
    return !u.ammo;
}

// Anticipate only the rest of the current round. A living currently active
// creature is shown first. The real selector applies first-turn regeneration
// and Frenzy expiry before testing incapacitation; neither changes eligibility
// of the other stacks. Here known incapacitated units are safely skipped,
// without simulating those side effects or any unknown good/bad morale roll.
inline std::vector<Unit> forecast(std::vector<Unit> units, bool secondPhase,
                                  i32 lastSide, i32 currentIndex)
{
    std::vector<Unit> result;
    result.reserve(units.size());
    const auto current = std::find_if(units.begin(), units.end(), [&](const Unit& u) {
        return u.side == lastSide && u.index == currentIndex;
    });
    if (current != units.end()) {
        if (eligible(*current, false, 0) && !current->incapacitated) {
            result.push_back(*current);
            current->done = true;
        }
        // Native NextArmy resets its tie side after the attacker's catapult.
        if (current->side == 0 && current->catapult) lastSide = 1;
    }
    for (;;) {
        Unit* best = nullptr;
        for (auto& u : units) {
            if (!eligible(u, false, 0) || u.incapacitated) continue;
            if (!best || !movesFirst(*best,u,secondPhase,lastSide)) best = &u;
        }
        if (!best) {
            if (secondPhase) break;
            secondPhase = true;
            for (auto& u : units) u.waiting = false;
            continue;
        }
        result.push_back(*best);
        best->done = true;
        lastSide = best->side == 0 && best->catapult ? 1 : best->side;
    }
    return result;
}

constexpr i32 logX=214, logY=563, logWidth=400, logHeight=32;
constexpr i32 iconSize=32, cellWidth=33, visibleSlots=logWidth/cellWidth;
constexpr i32 pageStart(i32 requested,i32 count) { return std::clamp(requested,0,std::max(0,count-visibleSlots)); }
constexpr i32 slotAt(i32 x,i32 y) {
    if (y<logY || y>=logY+logHeight || x<logX || x>=logX+visibleSlots*cellWidth) return -1;
    const i32 local=x-logX;
    return local%cellWidth < iconSize ? local/cellWidth : -1;
}

} // namespace battlequeue
#endif
