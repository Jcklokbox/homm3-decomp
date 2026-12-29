// Asset-free parity against the original deterministic NextArmy selector.
#include "Game/battlequeue.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <tuple>
#include <vector>

namespace {
using battlequeue::Unit;
void check(bool ok,const char* why)
{
    if (!ok) { std::fprintf(stderr,"battle queue: %s\n",why); std::exit(1); }
}
Unit basic(int side,int index,int speed)
{
    Unit u{}; u.side=side; u.index=index; u.speed=speed; u.placementSpeed=true; return u;
}
// Frozen predicates of pre-queue cmbtmgr.cpp, expressed independently from
// production helper. 0 is attacker and 1 defender (armygrp.h).
bool oldEligible(const Unit& u,bool placement,int tactics)
{
    if (u.done || u.dead || u.waiting) return false;
    if (u.reset && u.incapacitated) return false;
    if (placement && !u.placementSpeed) return false;
    if (placement && ((tactics>0 && u.side!=0)||(tactics<0 && u.side!=1))) return false;
    if (u.ammo) return false;
    if (placement && u.siege) return false;
    return true;
}
// A lexicographic key for equivalence with the original comparisons. In the
// wait phase slow units go first; among equal speeds, the opposite side to
// last selected wins, then the lowest physical army index on that side.
auto oldKey(const Unit& u,bool wait,int last)
{
    return std::make_tuple(!u.morale,!u.tower,!u.catapult,wait?u.speed:-u.speed,
                           u.side==last,u.index);
}
using Id=std::array<int,2>;
std::vector<Id> ids(const std::vector<Unit>& queue)
{
    std::vector<Id> result;
    for (const auto& u:queue) result.push_back({u.side,u.index});
    return result;
}
std::vector<Id> reference(std::vector<Unit> units,bool wait,int last,int current)
{
    std::vector<Id> result;
    for (auto& u:units) if (u.side==last && u.index==current) {
        if (oldEligible(u,false,0) && !u.incapacitated) {
            result.push_back({u.side,u.index}); u.done=true;
        }
        if (u.side==0 && u.catapult) last=1;
        break;
    }
    // The real engine new_turn can reset defending/frenzy/regeneration but
    // does not change GetSpeed/IsIncapacitated. No future random events.
    for (int phase=wait?2:1;phase<=2;++phase) {
        for (;;) {
            std::vector<size_t> eligible;
            for (size_t i=0;i<units.size();++i)
                if (oldEligible(units[i],false,0) && !units[i].incapacitated) eligible.push_back(i);
            if (eligible.empty()) break;
            auto best=*std::min_element(eligible.begin(),eligible.end(),[&](size_t a,size_t b){
                return oldKey(units[a],phase==2,last)<oldKey(units[b],phase==2,last);
            });
            Unit& u=units[best];
            result.push_back({u.side,u.index}); u.done=true;
            last=u.side==0 && u.catapult?1:u.side;
        }
        if (phase==1) for (auto& u:units) u.waiting=false;
    }
    return result;
}
void priorityParity()
{
    unsigned eligibility=0, priority=0;
    for (int side:{0,1}) for (unsigned flags=0;flags<256;++flags) {
        auto u=basic(side,0,4);
        u.done=flags&1; u.dead=flags&2; u.waiting=flags&4; u.reset=flags&8;
        u.incapacitated=flags&16; u.ammo=flags&32; u.placementSpeed=flags&64; u.siege=flags&128;
        for (bool placement:{false,true}) for (int tactics:{-2,0,2}) {
            check(battlequeue::eligible(u,placement,tactics)==oldEligible(u,placement,tactics),
                  "native eligibility predicate parity"); ++eligibility;
        }
    }
    std::vector<Unit> units;
    for (int side:{0,1}) for (int index:{0,1,2}) for (int speed:{0,1,6,20})
        for (int kind=0;kind<4;++kind) for (bool morale:{false,true}) {
            Unit u=basic(side,index,speed); u.morale=morale; u.tower=kind==1;
            u.catapult=kind==2; u.ammo=kind==3; units.push_back(u);
        }
    for (const auto& a:units) for (const auto& b:units)
        for (bool wait:{false,true}) for (int last:{0,1}) {
            check(battlequeue::movesFirst(a,b,wait,last)==(oldKey(a,wait,last)<oldKey(b,wait,last)),
                  "native priority ordering parity"); ++priority;
        }
    std::printf("Battle selector parity: %u eligibility, %u priority pairs\n",eligibility,priority);
}
void queues()
{
    // One known normal phase, with morale preceding siege, catapult tie
    // reset to defender, fast units, then a slow-to-fast wait phase.
    std::vector<Unit> units{basic(0,0,7),basic(0,1,3),basic(0,2,6),basic(0,3,7),
        basic(1,0,7),basic(1,1,12),basic(1,2,4),basic(1,3,8),basic(1,4,30)};
    units[1].catapult=true; units[2].waiting=true; units[3].morale=true;
    units[5].tower=true; units[6].waiting=true; units[7].incapacitated=true; units[8].dead=true;
    const std::vector<Id> expected{{0,0},{0,3},{1,1},{0,1},{1,0},{1,2},{0,2}};
    check(ids(battlequeue::forecast(units,false,0,0))==expected,
          "active stack, morale, siege, tie reset, waiting and dead/disabled ordering");
    unsigned seed=0x51f799u;
    auto rand=[&]() { seed=1664525u*seed+1013904223u; return seed; };
    for (int trial=0;trial<5000;++trial) {
        std::vector<Unit> fixture;
        for (int side:{0,1}) for (int index=0;index<10;++index) {
            auto u=basic(side,index,static_cast<int>((rand()>>16)%20));
            unsigned state=rand()>>16;
            u.morale=(state&15)==1; u.tower=(state&63)==2; u.catapult=(state&63)==3;
            u.ammo=(state&63)==4; u.done=(state&128)!=0; u.dead=(state&255)==32;
            u.waiting=(state&256)!=0; u.incapacitated=(state&31)==8; u.reset=(state&512)!=0;
            fixture.push_back(u);
        }
        const int last=static_cast<int>((rand()>>16)%2), current=static_cast<int>((rand()>>16)%11)-1;
        const bool wait=(rand()>>16)&1;
        const auto actual=ids(battlequeue::forecast(fixture,wait,last,current));
        check(actual==reference(fixture,wait,last,current),"full deterministic remaining round parity");
        for (size_t i=0;i<actual.size();++i)
            for (size_t j=i+1;j<actual.size();++j) check(actual[i]!=actual[j],"no duplicate stack turn");
    }
    std::puts("Battle remaining-round forecast parity: 5000 seeded states");
}
}

int main()
{
    priorityParity(); queues();
}
