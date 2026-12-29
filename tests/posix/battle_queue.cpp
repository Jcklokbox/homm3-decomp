// Asset-free parity against the original deterministic NextArmy selector.
#include "Game/battlequeue.h"
#include "Game/queuecard.h"
#include "Game/combatstyle.h"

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
namespace qc=queuecard;
bool inside(qc::Rect a,qc::Rect b)
{
    return a.width>0 && a.height>0 && a.x>=b.x && a.y>=b.y &&
           a.x+a.width<=b.x+b.width && a.y+a.height<=b.y+b.height;
}
bool overlap(qc::Rect a,qc::Rect b)
{
    return a.x<b.x+b.width && b.x<a.x+a.width && a.y<b.y+b.height && b.y<a.y+a.height;
}
void cardGeometry()
{
    unsigned cases=0;
    for (bool extended:{false,true}) {
        const auto layout=qc::layout(extended);
        check(layout.bar.x==0 && layout.bar.y==556 && layout.bar.width==800 &&
              layout.bar.height==(extended?87:44),"battlefield y0..555 unchanged; explicit 600/643 control band");
        std::vector<qc::Rect> regions{layout.surrender,layout.retreat,layout.options,layout.autoCombat,
            layout.cast,layout.wait,layout.defend,layout.queue};
        if(extended) regions.push_back(layout.log);
        if(!extended) {regions.push_back(layout.logUp);regions.push_back(layout.logDown);}
        if (!extended) check(layout.queue.x==layout.log.x && layout.queue.y==layout.log.y &&
                   layout.queue.width==layout.log.width && layout.queue.height==layout.log.height,
                   "legacy compact fallback deliberately shares queue/log area");
        for(size_t i=0;i<regions.size();++i) {
            check(inside(regions[i],layout.bar),"native button, log, queue and arrows inside bottom band");
            for(size_t j=i+1;j<regions.size();++j) check(!overlap(regions[i],regions[j]),"control/log/card regions disjoint");
        }
        if(extended) check(layout.queue.y+layout.queue.height<=layout.log.y && layout.log.y>=600,
                           "extended queue and separate log are truly distinct, lower log accepts y>=600");
        check(inside(layout.placementNext,layout.bar) && inside(layout.placementEnd,layout.bar) &&
              !overlap(layout.placementNext,layout.placementEnd),"placement alternative controls remain in band");
        for(int canvas:{800,960,1060}) {
            const int margin=(canvas-800)/2;
            for(auto r:regions) {
                r.x+=margin;
                check(inside(r,{0,0,canvas,extended?643:600}),"wide physical hit regions remain within canvas");
            }
        }
        for (int entries=0;entries<=60;++entries) for(int page=-2;page<=65;++page) {
            const auto cards=qc::cards(extended,entries,page);
            check(cards.count>=0 && cards.count<=qc::maxSlots(extended) &&
                  cards.start>=0 && cards.start+cards.count<=entries,"page clamping and count bounds");
            if(cards.count==0) {
                check(qc::slotAt(cards,layout.queue.x,layout.queue.y)==-1,"empty queue never owns pointer");
                continue;
            }
            const auto first=cards.card(0), last=cards.card(cards.count-1);
            check(first.x==layout.queue.x+(extended?1:0) && cards.width==qc::cardWidth(extended)
                  && last.x+last.width<=layout.queue.x+layout.queue.width,
                  "fixed native slot size and left origin independent of page, round or population");
            for(int slot=0;slot<cards.count;++slot) {
                const auto card=cards.card(slot),portrait=cards.portrait(slot), flag=cards.flagBox(slot),
                    number=cards.countBox(slot),neutralNumber=cards.countBox(slot);
                check(inside(card,layout.queue) && inside(portrait,card) && (extended?flag.width==0:inside(flag,card)) &&
                      inside(number,card) && inside(neutralNumber,card),"card all visual parts within card/queue clip");
                check(!overlap(portrait,number) && !overlap(portrait,neutralNumber) &&
                      !overlap(portrait,flag) && !overlap(flag,number),
                      "portrait, quantity and actual flag never paint over each other");
                const auto fixedFit=qc::fit({0,0,32,32},portrait);
                check(inside(fixedFit,portrait) && fixedFit.width==fixedFit.height && fixedFit.width<=32,
                      "native 32x32 portrait keeps aspect, full canvas fits without cropping/upscaling");
                if(extended) check(fixedFit.width==32,"extended primary retains full native 32px creature image");
                check(qc::slotAt(cards,card.x,card.y)==slot &&
                      qc::slotAt(cards,card.x+card.width-1,card.y+card.height-1)==slot &&
                      qc::slotAt(cards,card.x+card.width,card.y)==(slot+1<cards.count && cards.card(slot+1).x==card.x+card.width?slot+1:-1) &&
                      qc::slotAt(cards,card.x,card.y+card.height)==-1,
                      "card hitboxes include whole visual frame, not gap/outer edge");
                if(slot>0) check(!overlap(cards.card(slot-1),card),"neighbor cards never overlap");
            }
            ++cases;
        }
    }
    for(int w:{1,16,32,65,110}) for(int h:{1,15,32,70,120}) {
        const qc::Rect box{9,11,31,37};
        const auto fitted=qc::fit({3,4,w,h},box);
        check(inside(fitted,box) && fitted.width<=w && fitted.height<=h,"arbitrary cropped-source fits without enlargement");
        check(std::abs(fitted.width* h - fitted.height*w)<=std::max(w,h),"aspect fit differs by at most integer pixel rounding");
        check(std::abs((fitted.x-box.x)-(box.x+box.width-fitted.x-fitted.width))<=1 &&
              std::abs((fitted.y-box.y)-(box.y+box.height-fitted.y-fitted.height))<=1,
              "fitted portrait centered without clipping");
    }
    std::printf("Battle queue card geometry: %u nonempty page states, both heights and 3 widths\n",cases);
}
void composedLayout()
{
    using namespace uilayout;
    const auto bar=qc::layout(true);
    check(bar.queue.x==102 && bar.queue.y==558 && bar.queue.width==595 && bar.queue.height==55 &&
          bar.log.x==102 && bar.log.y==614 && bar.log.width==595 && bar.log.height==25 &&
          bar.leftGroup.x==4 && bar.rightGroup.x==698 &&
          bar.queue.x-(bar.leftGroup.x+bar.leftGroup.width)==1 &&
          bar.rightGroup.x-(bar.queue.x+bar.queue.width)==1 &&
          bar.surrender.x==6 && bar.surrender.y==560 && bar.retreat.x==52 &&
          bar.options.y==599 && bar.cast.x==747 && bar.wait.x==700,
          "Approved reference groups, equal gaps, queue, log and native button bounds");
    // Independently recorded DOM edges from approved 1460x156 DPR=1
    // prototype. Compare the whole native rectangle mapped to that scale.
    struct Measured { double x,y,w,h; };
    double maxDelta=0;
    const auto compare=[&](Rect r,Measured ref) {
        constexpr double scale=1460.0/800.0;
        const auto delta=[&](double a,double b){maxDelta=std::max(maxDelta,std::abs(a-b));};
        delta(r.x*scale,ref.x);
        delta((r.y-bar.bar.y-2)*scale,ref.y);
        delta((r.x+r.width)*scale,ref.x+ref.w);
        delta((r.y-bar.bar.y-2+r.height)*scale,ref.y+ref.h);
    };
    compare({bar.bar.x,bar.bar.y+2,bar.bar.width,bar.bar.height-2},{0,0,1460,156});
    compare(bar.leftGroup,{7,0,178,148}); compare(bar.rightGroup,{1274,0,179,148});
    compare(bar.log,{186,102,1087,46});
    const std::array nativeControls{bar.surrender,bar.retreat,bar.options,bar.autoCombat,
        bar.unusedControl,bar.cast,bar.wait,bar.defend};
    const Measured domControls[]={{11,4,85,69.5},{96,4,85,69.5},{11,74.5,85,69.5},{96,74.5,85,69.5},
        {1278,4,85.5,69.5},{1363.5,4,85.5,69.5},{1278,74.5,85.5,69.5},{1363.5,74.5,85.5,69.5}};
    for(int i=0;i<8;++i) compare(nativeControls[i],domControls[i]);
    const auto nativeCards=qc::cards(true,15,0);
    for(int i=0;i<15;++i){
        const double x=186.75+72.328125*i;
        compare(nativeCards.card(i),{x,0,72,100});
        if(i!=8){
            compare(nativeCards.portrait(i),{x+4,4,64,63});
            compare(nativeCards.healthBox(i),{x+4,67,64,8});
            compare(nativeCards.countBox(i),{x+4,75,64,20});
        }
    }
    check(maxDelta<=1.5,"all approved DOM boundaries within native raster quantization");
    std::printf("Approved HTML content boundary max deviation (excluding new 2px rail) %.3f physical pixels (1460x156 reference)\n",maxDelta);
    for(int width:{800,960,1060}) for(int height:{643,666}) {
        const auto resized=qc::layout(true,width,height);
        const int capacity=qc::maxSlots(true,resized.queue);
        const auto full=qc::cards(true,resized.queue,capacity+3,0);
        const auto sparse=qc::cards(true,resized.queue,3,0);
        const auto first=full.card(0),again=sparse.card(0);
        check(capacity==uilayout::pacedCapacity(resized.queue.width,39,qc::cardPitchNumerator,qc::cardPitchDenominator,qc::cardPitchPhase) &&
              capacity==(width==800?15:width==960?19:21),"forecast capacity follows arranged width");
        check(first.x==again.x && first.y==again.y && first.width==again.width &&
              first.height==again.height,"14-to-3 or arbitrary population changes no slot geometry");
        const std::array regions{resized.surrender,resized.retreat,resized.options,resized.autoCombat,
             resized.cast,resized.wait,resized.defend,resized.queue,resized.log};
        for(std::size_t i=0;i<regions.size();++i){
            check(inside(regions[i],resized.bar),"resized child fits inside frame");
            for(std::size_t j=i+1;j<regions.size();++j)
                check(!overlap(regions[i],regions[j]),"no overlap after resize");
        }
        for(int i=0;i<full.count;++i){
            const auto r=full.card(i);
            check(inside(r,resized.queue) && qc::slotAt(full,r.x,r.y)==i &&
                  qc::slotAt(full,r.x+r.width-1,r.y+r.height-1)==i &&
                  qc::slotAt(full,r.x+r.width,r.y)==(i+1<full.count && full.card(i+1).x==r.x+r.width?i+1:-1),"paint/hit use the same arranged card");
        }
    }
    // An added component needs no screen-coordinate arithmetic: the same
    // generic row is reused in two different parent and content rectangles.
    constexpr auto component=[](Rect frame) {
        return arrange(inset(frame,{3,4,5,6}),Axis::Row,
            std::array{intrinsic(17),fill(10),fixed(24)},2);
    };
    const auto a=component({10,20,120,30}),b=component({30,40,200,50});
    check(a[0].x==13 && a[0].y==24 && a[0].width==17 &&
          b[0].x==33 && b[0].y==44 && b[0].width==17 &&
          b[1].width-a[1].width==80 && b[2].width==24,"intrinsic+flex reusable row");
    const auto tiny=component({10,20,21,30});
    check(tiny[0].width<=13 && tiny[1].width==0 && tiny[2].width==0,
          "overflow clips at content bounds without overlap");
    std::puts("Composed layout: equal 1px group gaps, fixed card sizes and distributed pitch; 800/960/1060 widths, 643/666 heights, reuse, clipping and hit parity passed");
}
void nativeBattleStyle()
{
    using namespace combatstyle;
    // Synthetic representative palette values, not copied commercial art.
    constexpr auto selected=rgb(242,220,144);
    constexpr auto theme=fromSelection(selected);
    check(theme.selected==selected && theme.gold!=theme.selected &&
          light(theme.shadow)<light(theme.gold) && light(theme.gold)<light(selected) &&
          red(theme.gold)>green(theme.gold) && green(theme.gold)>blue(theme.gold),
          "normal gold derives from native selection and preserves hue");
    const auto darkLeather=rgb(43,26,11),lightLeather=rgb(111,82,54);
    for(auto color:{rgb(166,25,22),rgb(20,85,171),rgb(24,130,55),theme.neutral}) {
        const auto dark=playerLeather(darkLeather,color),bright=playerLeather(lightLeather,color);
        check(dark!=bright && light(dark)<light(bright),"native leather luminance survives palette tint");
        if(red(color)>green(color)+30) check(red(dark)>green(dark),"red owner retained");
        if(blue(color)>red(color)+30) check(blue(dark)>red(dark),"blue owner retained");
        if(green(color)>red(color)+30) check(green(dark)>red(dark),"green owner retained");
    }
    check(healthWidth(0,10,33)==0 && healthWidth(5,10,33)==17 &&
          healthWidth(10,10,33)==33 && healthWidth(15,10,33)==33,
          "meter fills only its framed inner width");
    const auto cards=qc::cards(true,15,0);
    for(int i=0;i<cards.count;++i) {
        auto portrait=cards.portrait(i);
        const auto count=cards.countBox(i);
        const auto meter=cards.healthBox(i);
        check(inside(meter,cards.card(i)) && !overlap(portrait,meter) &&
              meter.y+meter.height==count.y,"gold meter edge reserves native picture padding and count edge");
        check(qc::slotAt(cards,meter.x,meter.y)==i,"style never changes the hit box");
    }
    std::puts("Native battle style: gold tokens, leather texture/color preservation, outlined HP geometry passed");
}
void streamingHorizon()
{
    std::vector<Unit> live{basic(0,0,9),basic(1,0,7),basic(1,1,5),basic(1,2,5),basic(0,1,4)};
    std::vector<Unit> remain{live[0],live[1]};
    auto rounds=battlequeue::rollingRounds(remain,1,qc::maxSlots(true),[&](int n){
        auto v=live; if(n>1) v[0].dead=true; return v;
    });
    check(rounds.size()==3 && rounds[0].size()==5 && rounds[1].size()==4 && rounds[2].size()==4,
          "two remaining + next complete round + rolling subsequent rounds, projected expiry");
    check(battlequeue::expiredBy(2,2) && !battlequeue::expiredBy(2,1) && !battlequeue::expiredBy(-1,5)
          && battlequeue::beforeReset(3,2)==2 && battlequeue::beforeReset(-1,5)==-1,"bounded durations");
    check(battlequeue::rollingRounds(remain,1,15,[&](int){return std::vector<Unit>{live[0]};}).empty(),
          "no manufactured future when one side has vanished");
}

void nextRoundProjection()
{
    using battlequeue::RoundEffects;
    Unit base=basic(0,0,12); base.done=base.waiting=base.reset=base.morale=true;
    for(bool siege:{false,true}) for(int prayer:{0,3}) for(int haste:{0,5})
        for(bool slow:{false,true}) for(int blind:{-1,0,1,2})
            for(int stone:{-1,0,1,2}) for(int paralysis:{-1,0,1,2}) for(int vanish:{-1,0,1,2,3}) {
                base.siege=siege;
                const RoundEffects e{12,prayer,haste,slow,0.5f,blind,stone,paralysis,vanish};
                const auto result=battlequeue::projectNextRound(base,e);
                const int raw=siege?12:12-prayer-haste;
                const int expectedSpeed=slow?(siege?0:std::max(1,raw/2)):raw;
                check(result.speed==expectedSpeed && result.incapacitated==((blind!=0&&blind!=1)||(stone!=0&&stone!=1)||(paralysis!=0&&paralysis!=1)) &&
                      result.dead==(vanish==0||vanish==1) && !result.done && !result.waiting && !result.reset && !result.morale,
                      "next-round projection of expiry, slow, incapacitation, vanish and reset flags");
            }
    // Use independent engine-like remaining round scan and choose-next rank
    // to verify last side carry, reverse wait speed and catapult normalization.
    std::vector<Unit> state{basic(0,0,3),basic(0,1,7),basic(1,0,7),basic(1,1,4)};
    state[0].catapult=true; state[1].waiting=true; state[3].waiting=true;
    auto projected=state;
    for(auto& u:projected) { u.waiting=false;u.done=false;u.morale=false; }
    for(bool wait:{false,true}) for(int last:{0,1}) for(int current:{-1,0,1}) {
        const auto remain=reference(state,wait,last,current);
        int nextLast=last;
        if(!remain.empty()) {
            const auto tail=remain.back(); nextLast=tail[0];
            if(tail[0]==0 && tail[1]==0) nextLast=1;
        } else if(last==0 && current==0) nextLast=1;
        check(ids(battlequeue::forecastNextRound(state,projected,wait,last,current))==
              reference(projected,false,nextLast,-1),"next-round order uses previous real round final tie side");
    }
    std::puts("Battle next-round spell expiry and tie carry projection passed");
}

}

int main()
{
    priorityParity(); queues(); cardGeometry(); composedLayout(); nativeBattleStyle(); nextRoundProjection(); streamingHorizon();
}
