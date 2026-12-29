// Frozen independent V10 (7f18408) UI baseline. Construction order matters:
// native Widgets hit testing prefers the last inserted overlapping widget.
#include "Game/videomenulayout.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace {
struct Expected {
    int x,y,w,h,id,key,help,result;
    const char* asset;
    bool decorative=false, confirm=false;
};
// The numeric key codes and results here are the original ABI, not aliases
// to the new descriptor definitions. Source: mainmenu.cpp, gametypewindow.cpp,
// campaign.cpp, inputmgr.h, textresource.h, winmgr.h at 7f18408.
constexpr std::array<Expected,5> mainMenu={{{540,10,207,121,101,0x31,0,101,"mmenung.def"},
    {532,132,226,120,102,0x26,1,102,"mmenulg.def"},
    {524,251,239,106,103,0x23,2,103,"mmenuhs.def"},
    {557,359,173,110,104,0x2e,3,104,"mmenucr.def"},
    {586,469,114,102,105,0x01,4,105,"mmenuqt.def",false,true}}};
constexpr std::array<Expected,6> newMenu={{{114,312,300,48,105,0,-1,-1,"newgame.pcx",true},
    {545,4,209,123,100,0x1f,0,100,"gtsingl.def"},
    {541,233,211,131,101,0x2e,1,101,"gtcampn.def"},
    {545,358,205,108,103,0x14,3,103,"gttutor.def"},
    {568,120,162,120,102,0x32,2,102,"gtmulti.def"},
    {582,464,127,107,104,0x01,4,104,"gtback.def"}}};
constexpr auto loadMenu=[] { auto copy=newMenu; copy[0].asset="loadgame.pcx"; return copy; }();
constexpr std::array<Expected,5> complete={{{534,8,201,119,100,0x1f,735,0,"CSSsod.def"},
    {486,242,305,119,101,0x1e,725,1,"CSSarm.def"},
    {494,116,287,130,102,0x13,726,2,"CSSroe.def"},
    {554,358,169,110,103,0x2e,727,3,"CSScus.def"},
    {576,464,126,108,104,0x01,728,0x7801,"CSSexit.def"}}};
constexpr std::array<Expected,4> incomplete={{{534,8,201,119,100,0x1f,735,0,"CSSsod.def"},
    {494,116,287,130,101,0x13,726,2,"CSSroe.def"},
    {554,358,169,110,102,0x2e,727,3,"CSScus.def"},
    {576,464,126,108,103,0x01,728,0x7801,"CSSexit.def"}}};
void check(bool ok,const char* why)
{
    if (!ok) { std::fprintf(stderr,"front menu: %s\n",why); std::exit(1); }
}
namespace vm=videomenulayout;
bool sameRect(vm::Rect r,const Expected& e)
{
    return r.x==e.x && r.y==e.y && r.width==e.w && r.height==e.h;
}
template<size_t N>
void parity(const vm::Page& page,const std::array<Expected,N>& rows,
            vm::HelpSource help,bool fade,bool direct,bool ignoreUnknown)
{
    check(page.help==help && page.fadeWhenWaiting==fade && page.directActions==direct &&
          page.ignoreUnknownWidget==ignoreUnknown,"page lifecycle and legacy event style preserved");
    const bool decoration=rows.front().decorative;
    check(page.decoration.has_value()==decoration && page.items.size()==N-(decoration?1:0),
          "exact number of action and banner widgets");
    size_t offset=0;
    if (decoration) {
        const auto& expected=rows[0]; const auto& actual=*page.decoration;
        check(actual.id==expected.id && sameRect(actual.rect,expected) &&
              std::string_view(actual.bitmap)==expected.asset && actual.separatePresent,
              "original PCX banner precedes actions and is separately presented");
        check(vm::find(page,actual.id)==nullptr,"decorative banner cannot trigger action");
        ++offset;
    }
    int lowest=rows.front().id,highest=lowest;
    for (const auto& e:rows) { lowest=std::min(lowest,e.id); highest=std::max(highest,e.id); }
    const auto span=vm::drawRange(page);
    check(span.low==lowest && span.high==highest,"legacy inclusive native draw interval");
    for (size_t i=offset;i<N;++i) {
        const auto& e=rows[i]; const auto& a=page.items[i-offset];
        const int helpId=help==vm::HelpSource::Campaign ? vm::campaignHelpText(a.helpIndex):a.helpIndex;
        check(a.id==e.id && a.result==e.result && sameRect(a.rect,e) &&
              std::string_view(a.def)==e.asset && vm::nativeKey(a.hotkey)==e.key &&
              helpId==e.help && !a.helpMessageKey && (a.confirm==vm::Confirm::Quit)==e.confirm,
              "exact action order, rectangle, stock DEF, native scan code, help and dialog return");
        check(vm::find(page,e.id)==&a,"ID lookup points to exact item, no ordinal dependence");
    }
    check(vm::find(page,-1)==nullptr && vm::find(page,9999)==nullptr,"unknown widget not actionable");
}
// The old menu/type handlers accept right-tagged select/right-select even
// before testing message ID; function-button callbacks require a widget
// message and have a separate right-select branch. Freeze that distinction.
vm::Intent legacyIntent(bool known,bool direct,vm::WidgetEvent event,bool right,bool widget)
{
    if (!known) return vm::Intent::Ignore;
    if (direct) {
        if (!widget) return vm::Intent::Ignore;
        if (event==vm::WidgetEvent::RightSelect) return vm::Intent::Help;
        if (event==vm::WidgetEvent::Deselect && !right) return vm::Intent::Choose;
        return vm::Intent::Ignore;
    }
    if (right) {
        if (event==vm::WidgetEvent::Select || event==vm::WidgetEvent::RightSelect)
            return vm::Intent::Help;
        return vm::Intent::Ignore;
    }
    if (widget && event==vm::WidgetEvent::Deselect) return vm::Intent::Choose;
    return vm::Intent::Ignore;
}
void inputParity()
{
    size_t cases=0;
    const std::vector<vm::Page> pages={vm::main(),vm::gameType(false),vm::gameType(true),
                                      vm::campaign(false),vm::campaign(true)};
    for (const auto& page:pages) {
        for (int id:{-1,99,100,101,102,103,104,105,106,901})
            for (auto event:{vm::WidgetEvent::Other,vm::WidgetEvent::Select,vm::WidgetEvent::RightSelect,
                            vm::WidgetEvent::Deselect})
                for (bool right:{false,true}) for (bool widget:{false,true}) {
                    bool known=false;
                    for (const auto& item:page.items) if (item.id==id) known=true;
                    check(vm::intent(page,id,event,right,widget)==legacyIntent(known,page.directActions,event,right,widget),
                          "legacy left-release/right-help/nonwidget action parity");
                    ++cases;
                }
    }
    auto page=vm::main();
    page.items.push_back({901,1703,{110,365,150,62},"synthetic.def",platform::keyF6,-1,vm::Confirm::None,"fixture.help"});
    check(vm::intent(page,901,vm::WidgetEvent::Select,false,true)==vm::Intent::Ignore &&
          vm::intent(page,901,vm::WidgetEvent::Deselect,false,true)==vm::Intent::Choose &&
          vm::find(page,901)->result==1703 && vm::find(page,901)->helpIndex==-1 &&
          std::string_view(vm::find(page,901)->helpMessageKey)=="fixture.help" &&
          vm::intent(page,901,vm::WidgetEvent::RightSelect,true,true)==vm::Intent::Help,
          "new arbitrary noncontiguous item uses normal input/help/return routing");
    std::printf("Native front menu input intent parity: %zu combinations\n",cases);
}
void extension()
{
    auto page=vm::main();
    // Insert an action out of sequence, with a distinct result and any
    // existing platform key, without touching core dispatch or rendering.
    page.items.insert(page.items.begin()+2,{901,1703,{110,365,150,62},"synthetic.def",platform::keyF6,2});
    page.items.push_back({42,88,{20,30,15,15},"another.def",platform::keyZ,0});
    const auto* item=vm::find(page,901);
    check(item && item->result==1703 && vm::nativeKey(item->hotkey)==0x40 &&
          page.items[2].id==901 && vm::find(page,42)->result==88 && vm::find(page,1703)==nullptr,
          "arbitrary noncontiguous item, distinct result and native key work without core changes");
    const auto draw=vm::drawRange(page);
    check(draw.low==42 && draw.high==901,"new low/high IDs included dynamically");
    const auto empty=vm::drawRange(vm::Page{});
    check(empty.low>empty.high,"empty page has no dirty interval");
    vm::Page banner; banner.decoration=vm::Decoration{810,{25,12,100,30},"fixture.pcx",true};
    check(vm::drawRange(banner).low==810 && vm::drawRange(banner).high==810 &&
          !vm::find(banner,810),"decoration-only page renders but cannot act");
    vm::Hover first, reopened;
    check(first.current==-1 && reopened.current==-1 && first.update(901) && !first.update(901) &&
          reopened.current==-1 && reopened.update(901),"same hover in two window instances independently invalidates each");
    check(first.update(-1) && !first.update(-1) && reopened.current==901 && reopened.update(42),
          "leave, re-enter and other window hover are independent");
    check(vm::campaignHelpText(-1)==-1 && vm::campaignHelpText(5)==-1,"invalid text row rejected");
}
}

int main()
{
    parity(vm::main(),mainMenu,vm::HelpSource::Main,true,false,true);
    parity(vm::gameType(false),newMenu,vm::HelpSource::GameType,false,false,false);
    parity(vm::gameType(true),loadMenu,vm::HelpSource::GameType,false,false,false);
    parity(vm::campaign(true),complete,vm::HelpSource::Campaign,false,true,false);
    parity(vm::campaign(false),incomplete,vm::HelpSource::Campaign,false,true,false);
    extension();
    inputParity();
    std::puts("Native front menu baseline parity: 5 pages, 26 widgets, extension and independent hover passed");
}
