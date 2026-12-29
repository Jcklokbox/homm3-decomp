// Exercise actual combat movement search on synthetic, in-memory battlefields.
// Run via battle_range_test.py after a Ninja game build; no game data needed.
#include "csprite.h"
#include "cmbtmgr.h"
#include "findpath.h"
#include "army.h"
#include "battlequeue.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace {
void check(bool ok,const char* why)
{
    if (!ok) { std::fprintf(stderr,"battle range: %s\n",why); std::exit(1); }
}
int hex(int x,int y) { return y*COMBAT_GRID_ROW_STRIDE+x; }
void reset(combatManager& cm)
{
    cm.fortificationLevel=eFortificationNone;
    cm.bMoatOn=false; cm.moatIsWide=false;
    cm.iDoorStatus=combatManager::DOOR_UP;
    cm.currControl=COMBAT_ATTACKER;
    cm.Obstacles.clear(); cm.numArmies[0]=cm.numArmies[1]=0;
    for (int i=0;i<COMBAT_GRID_CELLS;++i) {
        auto& c=cm.cell[i];
        c.attributes=0; c.obstacleIndex=-1; c.armyGroup=c.armyIndex=-1;
        c.iBodiesInHex=0; c.bValidMove=(i%3)==1; c.front_move=(i%5)==0;
        const int x=i%17,y=i/17, shift=y%2==0?1:0;
        const int nx[]={x+shift,x+1,x+shift,x+shift-1,x-1,x+shift-1};
        const int ny[]={y-1,y,y+1,y+1,y,y-1};
        for (int d=0;d<6;++d)
            cm.gAdjacentIndex[i][ECombatDirection(d)]=
                nx[d]>=1&&nx[d]<=15&&ny[d]>=0&&ny[d]<=10 ? hex(nx[d],ny[d]) : -1;
    }
}
army& mover(combatManager& cm,ECombatSide side,int pos,int speed,u32 flags=0,EFacing facing=FACING_RIGHT)
{
    auto& a=cm.Armies[side][0];
    a.group=side; a.index=0; a.armyType=eCreaturePikeman; a.numTroops=10;
    a.gridIndex=pos; a.facing=facing; a.sMonInfo.attributes=flags; a.sMonInfo.speed=speed;
    std::memset(a.spellInfluence,0,sizeof(a.spellInfluence));
    a.slowPenalty=0.5f;
    cm.numArmies[side]=1;
    cm.cell[pos].armyGroup=static_cast<i8>(side); cm.cell[pos].armyIndex=0;
    if (flags & creatureDoubleWide) {
        auto& front=cm.cell[pos+a.OffsetToFront()];
        front.armyGroup=static_cast<i8>(side); front.armyIndex=0;
    }
    return a;
}
CombatMovementRange preview(combatManager& cm,army& a,int viewer)
{
    searchArray* before=gpSearchArray;
    const int oldSteps=before->get_path_steps();
    auto range=searchArray::PreviewCombatMovement(&a,viewer);
    check(gpSearchArray==before && gpSearchArray->get_path_steps()==oldSteps,
          "live search object and result unchanged");
    for (int i=0;i<COMBAT_GRID_CELLS;++i) {
        check(cm.cell[i].bValidMove==((i%3)==1) && cm.cell[i].front_move==((i%5)==0),
              "live movement marks unchanged by hover preview");
        if (combatManager::InInvisibleColumn(i)) check(!range.anchors[i] && !range.fronts[i],"invisible columns never highlighted");
    }
    return range;
}
int count(const bool* marks)
{
    return static_cast<int>(std::count(marks,marks+COMBAT_GRID_CELLS,true));
}

// Compare the *production* read-only projection with the real ResetRound()
// on isolated armies, not on the live preview's units. No assets or audio:
// there is no poison, vanishing stack or spell whose expiry runs effects.
void nextRoundEffects(combatManager& cm)
{
    cm.InPlacementPhase=false;
    unsigned cases=0;
    for (bool siege:{false,true})
      for (int prayer:{0,1,2,-1})
      for (int haste:{0,1,2,-1})
      for (int slow:{0,1,2,-1})
      for (int blind:{0,1,2,-1})
      for (int stone:{0,1,2,-1})
      for (int paralyze:{0,1,2,-1}) {
        army a;
        a.armyType=eCreaturePikeman;
        a.numTroops=1;
        a.sMonInfo.attributes=creatureMorale|creatureWaiting|creatureDone
            |(siege ? static_cast<u32>(creatureSiegeWeapon) : 0u);
        a.sMonInfo.speed=11; a.sMonInfo.attackSkill=11; a.sMonInfo.defenseSkill=11;
        a.prayerBonus=2; a.tailwindBonus=3; a.slowPenalty=0.5f;
        a.origWalkCycleTime=60; a.sMonFrameInfo.iWalkCycleTime=90;
        a.numSpellInfluences=0;
        a.iRoundsLeftBeforeVanish=-1;
        std::memset(a.spellInfluence,0,sizeof(a.spellInfluence));
        auto set=[&](SpellID spell,int duration) {
            a.spellInfluence[spell]=duration;
            if (duration!=0) {
                ++a.numSpellInfluences;
                a.SpellInfluenceQueue.push_back(spell);
            }
        };
        set(eSpellPrayer,prayer); set(eSpellTailWind,haste); set(eSpellMuckAndMire,slow);
        set(eSpellBlind,blind); set(eSpellStoneGaze,stone); set(eSpellParalyze,paralyze);
        battlequeue::Unit u{};
        u.speed=a.GetSpeed();
        u.morale=u.waiting=u.done=u.reset=true;
        u.siege=siege; u.incapacitated=a.IsIncapacitated();
        const auto oldAttrs=a.sMonInfo.attributes;
        const auto oldSpeed=a.sMonInfo.speed;
        const auto oldSpells=a.SpellInfluenceQueue;
        const auto projected=battlequeue::projectedUnit(a,u);
        check(a.sMonInfo.attributes==oldAttrs && a.sMonInfo.speed==oldSpeed
            && a.SpellInfluenceQueue==oldSpells && a.numTroops==1,
            "next-round preview must not modify the source army");
        a.ResetRound();
        check(projected.speed==a.GetSpeed() && projected.incapacitated==a.IsIncapacitated()
            && projected.morale==a.Is(creatureMorale) && projected.waiting==a.Is(creatureWaiting)
            && projected.done==a.Is(creatureDone) && projected.reset==a.was_reset_this_round()
            && !projected.dead, "projection equals actual deterministic round reset");
        ++cases;
      }
    std::printf("Next-round actual ResetRound parity: %u speed/status/expiry combinations\n",cases);
}
}

int main()
{
    auto cm=std::make_unique<combatManager>();
    searchArray live;
    gpCombatManager=cm.get(); gpSearchArray=&live;
    const int center=hex(7,5), east=center+1, beyond=center+2;
    reset(*cm);
    army& walk=mover(*cm,COMBAT_ATTACKER,center,2);
    auto range=preview(*cm,walk,COMBAT_ATTACKER);
    check(count(range.anchors)==19 && count(range.fronts)==0 && range.anchors[beyond] && !range.anchors[center+3],
          "speed 2 on empty board: true 19-hex radius, not unlimited range");
    cm->cell[east].attributes=hexcell::IS_BLOCKED;
    range=preview(*cm,walk,COMBAT_ATTACKER);
    check(!range.anchors[east] && !range.anchors[beyond],"walker cannot pass blocked shortest path");
    walk.sMonInfo.attributes|=creatureFlyingArmy;
    range=preview(*cm,walk,COMBAT_ATTACKER);
    check(!range.anchors[east] && range.anchors[beyond],"flyer crosses but cannot land on obstacle");
    walk.spellInfluence[eSpellBind]=1;
    range=preview(*cm,walk,COMBAT_ATTACKER);
    check(count(range.anchors)<=1 && !range.anchors[beyond],"Bind prevents movement");
    walk.spellInfluence[eSpellBind]=0; walk.spellInfluence[eSpellBlind]=1;
    range=preview(*cm,walk,COMBAT_ATTACKER);
    check(count(range.anchors)==0 && count(range.fronts)==0,"incapacitated stack has no movement preview");

    reset(*cm);
    auto& occupiedMover=mover(*cm,COMBAT_ATTACKER,center,2);
    mover(*cm,COMBAT_DEFENDER,east,1);
    range=preview(*cm,occupiedMover,COMBAT_ATTACKER);
    check(!range.anchors[east] && !range.anchors[beyond],"enemy attack mark is not a legal walker landing");
    occupiedMover.sMonInfo.attributes|=creatureFlyingArmy;
    range=preview(*cm,occupiedMover,COMBAT_ATTACKER);
    check(!range.anchors[east] && range.anchors[beyond],"flyer can cross but not land on occupied hex");

    reset(*cm);
    auto& slowed=mover(*cm,COMBAT_ATTACKER,center,2);
    slowed.spellInfluence[eSpellMuckAndMire]=1;
    range=preview(*cm,slowed,COMBAT_ATTACKER);
    check(count(range.anchors)==7 && !range.anchors[beyond],"effective spell-reduced speed drives legal movement");

    reset(*cm);
    auto& wide=mover(*cm,COMBAT_ATTACKER,hex(13,5),2,creatureDoubleWide);
    range=preview(*cm,wide,COMBAT_ATTACKER);
    check(range.anchors[hex(14,5)] && range.fronts[hex(15,5)] && !range.anchors[hex(15,5)],
          "two-hex creature must fit its front within the playable grid");
    for (int i=0;i<COMBAT_GRID_CELLS;++i) if (range.anchors[i])
        check(range.fronts[i+1],"wide preview includes both actual footprint halves");

    cm->cell[hex(15,5)].attributes=hexcell::IS_BLOCKED;
    range=preview(*cm,wide,COMBAT_ATTACKER);
    check(!range.anchors[hex(14,5)],"blocked second hex rejects otherwise clear anchor");
    reset(*cm);
    auto& leftWide=mover(*cm,COMBAT_DEFENDER,hex(3,5),2,creatureDoubleWide,FACING_LEFT);
    range=preview(*cm,leftWide,COMBAT_DEFENDER);
    check(range.anchors[hex(2,5)] && range.fronts[hex(1,5)] && !range.anchors[hex(1,5)],
          "left-facing two-hex footprint excludes invisible edge too");
    cm->cell[hex(1,5)].attributes=hexcell::IS_BLOCKED;
    range=preview(*cm,leftWide,COMBAT_DEFENDER);
    check(!range.anchors[hex(2,5)],"blocked left second hex rejects anchor");

    reset(*cm);
    auto& trapMover=mover(*cm,COMBAT_ATTACKER,center,2);
    combatManager::TObstacle trap{}; trap.owner=COMBAT_ATTACKER; trap.is_visible=0;
    cm->Obstacles.push_back(trap); cm->cell[east].attributes=hexcell::IS_QUICKSAND;
    cm->cell[east].obstacleIndex=0;
    range=preview(*cm,trapMover,COMBAT_DEFENDER);
    check(range.anchors[beyond],"hover cannot reveal hidden quicksand to opposing viewer");
    range=preview(*cm,trapMover,COMBAT_ATTACKER);
    check(range.anchors[east] && !range.anchors[beyond],"quicksand known by viewer consumes remaining movement");
    cm->Obstacles[0].is_visible=1;
    range=preview(*cm,trapMover,COMBAT_DEFENDER);
    check(!range.anchors[beyond],"revealed quicksand affects both viewers");

    for (ECombatSide side:{COMBAT_ATTACKER,COMBAT_DEFENDER}) {
        reset(*cm);
        const int gate=combatManager::DOOR_GRIDINDEX;
        auto& gateMover=mover(*cm,side,gate+1,1);
        cm->fortificationLevel=eFortificationFort;
        cm->currControl=side==COMBAT_ATTACKER?COMBAT_DEFENDER:COMBAT_ATTACKER;
        range=preview(*cm,gateMover,side);
        check(range.anchors[gate]==(side==COMBAT_DEFENDER),"gate uses hovered stack control, not active opposing side");
        gateMover.spellInfluence[eSpellHypnotize]=1;
        range=preview(*cm,gateMover,side);
        check(range.anchors[gate]==(side==COMBAT_ATTACKER),"hypnotized stack uses controlling side for gate");
    }
    nextRoundEffects(*cm);
    gpCombatManager=nullptr; gpSearchArray=nullptr;
    std::puts("Battle range actual search: walk, fly, wide, bind, blindness, quicksand visibility, gate and live-state isolation passed");
}
