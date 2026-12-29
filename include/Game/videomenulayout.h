#ifndef HOMM3_VIDEOMENULAYOUT_H
#define HOMM3_VIDEOMENULAYOUT_H

#include "fixed_ints.h"
#include "Platform/Input.h"
#include <algorithm>
#include <optional>
#include <vector>

// Native menu descriptions contain data only. The renderer creates the same
// retail widgets from these records, so language-specific game artwork and
// hit areas remain the responsibility of the existing button implementation.
namespace videomenulayout {

using Hotkey = platform::Key;
constexpr i32 nativeKey(Hotkey key) { return static_cast<i32>(key); }

struct Rect { i32 x,y,width,height; };
enum class Confirm { None, Quit };
enum class HelpSource { None, Main, GameType, Campaign };
struct Item {
    i32 id, result;
    Rect rect;
    const char* def;
    Hotkey hotkey;
    i32 helpIndex;
    Confirm confirm = Confirm::None;
    const char* helpMessageKey = nullptr; // optional localized help for a new port menu item
};
struct Decoration {
    i32 id;
    Rect rect;
    const char* bitmap;
    bool separatePresent = false;
};
struct Page {
    std::vector<Item> items;
    std::optional<Decoration> decoration;
    HelpSource help = HelpSource::None;
    bool fadeWhenWaiting = false;
    bool directActions = false;
    bool ignoreUnknownWidget = false;
};

// Keep protocol/result IDs independent from placement or insertion order.
// The public legacy enum aliases in mainmenu.h are retained for all callers.
enum MainId { mainNew=101, mainLoad, mainHighScore, mainCredits, mainQuit };
enum GameTypeId { typeSingle=100,typeCampaign,typeMultiplayer,typeTutorial,typeBack,typeBanner };
enum CampaignResult { campaignSod=0,campaignAb,campaignRoe,campaignCustom,campaignCancel=0x7801 };
constexpr i32 campaignFirstPlate = 100;

// These retail GENRLTXT rows are verified against the engine's named text
// constants by the renderer. Campaign help follows the semantic plate,
// not the shifted widget ID when the AB plate is absent.
constexpr i32 campaignHelpText(i32 index) {
    constexpr i32 rows[] = {735,725,726,727,728};
    return index>=0 && index<5 ? rows[index] : -1;
}

inline Page main()
{
    return {{{mainNew,mainNew,{540,10,207,121},"mmenung.def",platform::keyN,0},
             {mainLoad,mainLoad,{532,132,226,120},"mmenulg.def",platform::keyL,1},
             {mainHighScore,mainHighScore,{524,251,239,106},"mmenuhs.def",platform::keyH,2},
             {mainCredits,mainCredits,{557,359,173,110},"mmenucr.def",platform::keyC,3},
             {mainQuit,mainQuit,{586,469,114,102},"mmenuqt.def",platform::keyEscape,4,Confirm::Quit}},
            std::nullopt,HelpSource::Main,true,false,true};
}

inline Page gameType(bool load)
{
    // Registration order matters to native hit testing in overlapping
    // artwork: Single, Campaign, Tutorial, Multi, Back (not screen order).
    return {{{typeSingle,typeSingle,{545,4,209,123},"gtsingl.def",platform::keyS,0},
             {typeCampaign,typeCampaign,{541,233,211,131},"gtcampn.def",platform::keyC,1},
             {typeTutorial,typeTutorial,{545,358,205,108},"gttutor.def",platform::keyT,3},
             {typeMultiplayer,typeMultiplayer,{568,120,162,120},"gtmulti.def",platform::keyM,2},
             {typeBack,typeBack,{582,464,127,107},"gtback.def",platform::keyEscape,4}},
            Decoration{typeBanner,{114,312,300,48},load?"loadgame.pcx":"newgame.pcx",true},
            HelpSource::GameType,false,false,false};
}

inline Page campaign(bool complete)
{
    Page page{{},std::nullopt,HelpSource::Campaign,false,true,false};
    i32 id=campaignFirstPlate;
    page.items.push_back({id++,campaignSod,{534,8,201,119},"CSSsod.def",platform::keyS,0});
    if (complete)
        page.items.push_back({id++,campaignAb,{486,242,305,119},"CSSarm.def",platform::keyA,1});
    page.items.push_back({id++,campaignRoe,{494,116,287,130},"CSSroe.def",platform::keyR,2});
    page.items.push_back({id++,campaignCustom,{554,358,169,110},"CSScus.def",platform::keyC,3});
    page.items.push_back({id++,campaignCancel,{576,464,126,108},"CSSexit.def",platform::keyEscape,4});
    return page;
}

inline const Item* find(const Page& page,i32 id)
{
    for (const auto& item:page.items)
        if (item.id==id) return &item;
    return nullptr;
}

// Native widget input is reduced to its three meaningful button messages.
// A decoration or an unregistered ID never has a command or help action.
enum class WidgetEvent { Other, Select, RightSelect, Deselect };
enum class Intent { Ignore, Help, Choose };
inline Intent intent(const Page& page,i32 id,WidgetEvent event,bool right,bool widgetMessage)
{
    if (!find(page,id)) return Intent::Ignore;
    if (page.directActions) {
        if (!widgetMessage) return Intent::Ignore;
        if (event==WidgetEvent::RightSelect) return Intent::Help;
    } else if (right) {
        return event==WidgetEvent::Select || event==WidgetEvent::RightSelect
            ? Intent::Help : Intent::Ignore;
    }
    return widgetMessage && !right && event==WidgetEvent::Deselect ? Intent::Choose : Intent::Ignore;
}

// Dirty geometry still comes from the actual localized widget dimensions in
// heroWindow::ShowWidgets. The ID range simply includes every page member.
struct DrawRange { i32 low,high; };
inline DrawRange drawRange(const Page& page)
{
    DrawRange range{1,0};
    auto include=[&](i32 id) {
        if (range.low>range.high) range={id,id};
        else {range.low=std::min(range.low,id);range.high=std::max(range.high,id);}
    };
    if (page.decoration) include(page.decoration->id);
    for (const auto& item:page.items) include(item.id);
    return range;
}

// Independent per-window pointer state (no global or function-static hover).
struct Hover {
    i32 current=-1;
    bool update(i32 id) {
        if (id==current) return false;
        current=id;
        return true;
    }
};

} // namespace videomenulayout
#endif
