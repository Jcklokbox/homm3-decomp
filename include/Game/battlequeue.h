#ifndef HOMM3_BATTLEQUEUE_H
#define HOMM3_BATTLEQUEUE_H

#include "fixed_ints.h"
#include <algorithm>
#include <vector>
#include <utility>

class army;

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


// Projection of the public, deterministic parts of army::ResetRound.
// The UI does not call ResetRound or new_turn on an actual army: both can
// have game/audio effects. Existing spell durations and speed changes are
// data, not a prediction of future spells, damage, morale or player actions.
struct RoundEffects {
    i32 rawSpeed, prayerExpires, hasteExpires;
    bool slowRemains;
    float slowFactor;
    i32 blindRounds, stoneRounds, paralysisRounds, vanishRounds;
};

inline i32 speedWithSlow(i32 speed, bool slow, bool siege, float factor)
{
    if (!slow) return speed;
    if (siege) return 0;
    return std::max(1, static_cast<i32>(speed * factor));
}

constexpr bool remainsAfterRound(i32 rounds) { return rounds != 0 && rounds != 1; }

inline Unit projectNextRound(Unit unit, const RoundEffects& e)
{
    unit.done = unit.waiting = unit.morale = unit.reset = false;
    unit.dead = unit.dead || e.vanishRounds == 0 || e.vanishRounds == 1;
    unit.incapacitated = remainsAfterRound(e.blindRounds) || remainsAfterRound(e.stoneRounds)
        || remainsAfterRound(e.paralysisRounds);
    const i32 speed = unit.siege ? e.rawSpeed : e.rawSpeed - e.prayerExpires - e.hasteExpires;
    unit.speed = speedWithSlow(speed, e.slowRemains, unit.siege, e.slowFactor);
    return unit;
}

// Native army adapter implemented beside GetSpeed; read-only, no resource
// access or calls into the mutating round logic.
// Number of rounds still present *before* the requested projected reset.
constexpr i32 beforeReset(i32 timer,i32 offset) {
    return timer>0 ? std::max(0,timer-offset+1) : timer;
}
constexpr bool expiredBy(i32 timer,i32 offset) { return timer>0 && timer<=offset; }
Unit projectedUnit(const army& stack, Unit current,i32 offset=1);

// ResetRound keeps the last physical army side. The next NextArmy call
// applies the same catapult tie-side normalization as the normal selector.
// No current army is already selected at the start of the projected round.
inline std::vector<Unit> forecastNextRound(const std::vector<Unit>& current,
                                          std::vector<Unit> projected,
                                          bool secondPhase, i32 lastSide, i32 currentIndex)
{
    const auto remainder = forecast(current, secondPhase, lastSide, currentIndex);
    if (!remainder.empty()) {
        const auto& tail = remainder.back();
        lastSide = tail.side == 0 && tail.catapult ? 1 : tail.side;
    } else {
        for (const auto& u : current)
            if (u.side == lastSide && u.index == currentIndex) {
                if (u.side == 0 && u.catapult) lastSide = 1;
                break;
            }
    }
    return forecast(std::move(projected), false, lastSide, -1);
}

// Append whole forecast rounds until the visible belt is filled. Every round
// starts from its own duration-adjusted snapshot, not a copy of round N+1.
// No open-ended search, random draws or mutations of the combat manager.
template<class Project>
std::vector<std::vector<Unit>> rollingRounds(const std::vector<Unit>& remaining,
        i32 lastSide,i32 slots,Project project) {
    std::vector<std::vector<Unit>> rounds;
    if (remaining.empty() || slots<=0) return rounds;
    lastSide=remaining.back().side==0 && remaining.back().catapult?1:remaining.back().side;
    i32 filled=static_cast<i32>(remaining.size());
    for (i32 offset=1; offset<=slots && (offset==1 || filled<slots); ++offset) {
        auto snapshot=project(offset);
        // Don't invent an extra round when every stack on one side has vanished.
        bool alive[2]={false,false};
        for (const Unit& unit:snapshot)
            if (!unit.dead && !unit.ammo && !unit.siege) alive[unit.side]=true;
        if (!alive[0] || !alive[1]) break;
        auto order=forecast(std::move(snapshot),false,lastSide,-1);
        if (order.empty()) break;
        lastSide=order.back().side==0 && order.back().catapult?1:order.back().side;
        filled+=1+static_cast<i32>(order.size());
        rounds.push_back(std::move(order));
    }
    return rounds;
}

} // namespace battlequeue
#endif
