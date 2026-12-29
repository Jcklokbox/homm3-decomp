#include "videomenu.h"

#include "border.h"
#include "button.h"
#include "inputmgr.h"
#include "kb.h"
#include "language.h"
#include "message.h"
#include "smackmgr.h"
#include "soundmgr.h"
#include "terrain.h"
#include "text.h"
#include "textresource.h"
#include "widget.h"
#include "winmgr.h"
#include <utility>

using namespace videomenulayout;

// Native menu descriptions use the platform's actual scan codes, not
// another keyboard mapping. Keep the original game's codes checked here.
static_assert(nativeKey(platform::keyN)==KEYCODE_N && nativeKey(platform::keyL)==KEYCODE_L
           && nativeKey(platform::keyH)==KEYCODE_H && nativeKey(platform::keyC)==KEYCODE_C
           && nativeKey(platform::keyEscape)==KEYCODE_ESCAPE && nativeKey(platform::keyS)==KEYCODE_S
           && nativeKey(platform::keyT)==KEYCODE_T && nativeKey(platform::keyM)==KEYCODE_M
           && nativeKey(platform::keyA)==KEYCODE_A && nativeKey(platform::keyR)==KEYCODE_R);
static_assert(campaignCancel==static_cast<i32>(DIALOG_RETURN_CANCEL));
static_assert(campaignHelpText(0)==GENERAL_TEXT_CAMPAIGN_SET_SHADOW_OF_DEATH_HELP
           && campaignHelpText(1)==GENERAL_TEXT_CAMPAIGN_SET_ARMAGEDDONS_BLADE_HELP
           && campaignHelpText(2)==GENERAL_TEXT_CAMPAIGN_SET_RESTORATION_OF_ERATHIA_HELP
           && campaignHelpText(3)==GENERAL_TEXT_CAMPAIGN_SET_CUSTOM_HELP
           && campaignHelpText(4)==GENERAL_TEXT_CAMPAIGN_SET_EXIT_HELP);

TNativeVideoMenu::TNativeVideoMenu(Page page)
    : heroWindow(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,0),m_page(std::move(page))
{
    Widgets.reserve(m_page.items.size()+(m_page.decoration ? 1 : 0));
    // Preserve the original insertion/paint/hit order of these native widgets.
    if (m_page.decoration) {
        const auto& d=*m_page.decoration;
        Widgets.push_back(new bitmapBorder16(d.rect.x,d.rect.y,d.rect.width,d.rect.height,
            d.id,d.bitmap,widget::BITMAP_BORDER));
    }
    for (const auto& item:m_page.items) {
        if (m_page.directActions) {
            // The campaign chooser originally uses function buttons, whose
            // result is forwarded directly during widget dispatch.
            auto* control=new type_func_button(item.rect.x,item.rect.y,item.rect.width,
                item.rect.height,item.id,item.def,DirectButtonHandler);
            control->set_hotkey(nativeKey(item.hotkey));
            Widgets.push_back(control);
        } else {
            Widgets.push_back(new button(item.rect.x,item.rect.y,item.rect.width,item.rect.height,
                item.id,item.def,button::eButtonNormal,button::eButtonSelected,false,nativeKey(item.hotkey)));
        }
    }
    AddWidgetsToMessageStream();
}

TNativeVideoMenu::~TNativeVideoMenu()
{
    delete_widgets();
}

void TNativeVideoMenu::DoModal()
{
    gpSoundManager->StartMP3("MainMenu");
    heroWindow::DoModal(false);
}

const char* TNativeVideoMenu::HelpText(const Item& item) const
{
    if (item.helpMessageKey) return language::Tr(item.helpMessageKey);
    const i32 index=item.helpIndex;
    if (index<0) return nullptr;
    switch (m_page.help) {
    case HelpSource::Main:
        return index<static_cast<i32>(sizeof(gMainMenuHelp)/sizeof(gMainMenuHelp[0]))
            ? gMainMenuHelp[index].RightClick : nullptr;
    case HelpSource::GameType:
        return index<static_cast<i32>(sizeof(gNewGameHelp)/sizeof(gNewGameHelp[0]))
            ? gNewGameHelp[index].RightClick : nullptr;
    case HelpSource::Campaign: {
        const i32 row=campaignHelpText(index);
        return row>=0 ? (*GameText)[row] : nullptr;
    }
    case HelpSource::None: break;
    }
    return nullptr;
}

bool TNativeVideoMenu::Accept(const Item& item)
{
    if (item.confirm==Confirm::Quit) {
        VideoPause();
        NormalDialog((*GameText)[GENERAL_TEXT_QUIT_PROMPT],NORMAL_DIALOG_YESNO);
        VideoResume();
        if (gpWindowManager->dialogReturn!=DIALOG_RETURN_ACCEPT)
            return false;
    }
    return true;
}

void TNativeVideoMenu::RefreshVideoWidgets()
{
    const auto range=drawRange(m_page);
    if (range.low<=range.high) {
        DrawWindow(false,range.low,range.high);
        // Use the actual widgets, not the English coordinates in the layout:
        // button's native constructor honors language::PlaceOf.
        ShowWidgets(range.low,range.high);
    }
    if (m_page.decoration && m_page.decoration->separatePresent) {
        // The game type chooser has always additionally presented its title
        // bitmap independently of the video dirty rectangles.
        const auto& d=*m_page.decoration;
        gpWindowManager->UpdateScreen(d.rect.x,d.rect.y,d.rect.width,d.rect.height);
    }
    VideoDrawRects();
}

static WidgetEvent widgetEvent(i32 code)
{
    switch (code) {
    case widget::WIDGET_SELECT: return WidgetEvent::Select;
    case widget::WIDGET_RIGHT_SELECT: return WidgetEvent::RightSelect;
    case widget::WIDGET_DESELECT: return WidgetEvent::Deselect;
    default: return WidgetEvent::Other;
    }
}

// Generic campaign plate callback. The original function-button path sends
// the result through the modal loop before its normal video handler runs.
i32 TNativeVideoMenu::DirectButtonHandler(message& msg)
{
    auto& menu=*static_cast<TNativeVideoMenu*>(msg.window);
    const auto* item=find(menu.m_page,msg.codeY);
    if (!item) return 0;
    const auto action=intent(menu.m_page,msg.codeY,widgetEvent(msg.codeX),
                             (msg.qualifier&MESSAGE_MODIFIER_RIGHT)!=0,msg.id==MESSAGE_WIDGET);
    if (action==Intent::Help) {
        if (const char* help=menu.HelpText(*item))
            NormalDialog(help,NORMAL_DIALOG_POPUP);
        return MESSAGE_DISPATCH_CONSUME;
    }
    if (action==Intent::Choose && menu.Accept(*item)) {
        msg.id=MESSAGE_WIDGET;
        msg.codeY=item->result;
        msg.codeX=widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }
    return 0;
}

i32 TNativeVideoMenu::handle_message(message& msg)
{
    auto pending=BeforeMenuMessage();
    if (pending) gpWindowManager->dialogReturn=*pending;
    bool redraw=false;
    PollSound();
    if (m_page.fadeWhenWaiting && gpWindowManager->isWaitingForFadeIn)
        gpWindowManager->FadeScreen(FADE_FROM_BLACK,DEFAULT_FADE_SPEED,false);
    // The original disk-space warning is a quit decision, not another
    // selectable button. Do not let the event that woke the menu override it.
    if (pending) {
        msg.id=MESSAGE_WIDGET;
        msg.codeX=msg.codeY=widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }

    if (!m_page.directActions && ((msg.qualifier&MESSAGE_MODIFIER_RIGHT) || msg.id==MESSAGE_WIDGET)) {
        const auto* item=find(m_page,msg.codeY);
        const bool right=(msg.qualifier&MESSAGE_MODIFIER_RIGHT)!=0;
        if (!right && !item && m_page.ignoreUnknownWidget)
            return 0;
        const auto action=intent(m_page,msg.codeY,widgetEvent(msg.codeX),right,msg.id==MESSAGE_WIDGET);
        if (action==Intent::Help) {
            if (const char* help=HelpText(*item))
                NormalDialog(help,NORMAL_DIALOG_POPUP);
        } else if (action==Intent::Choose) {
            if (Accept(*item)) {
                pending=item->result;
                gpWindowManager->dialogReturn=*pending;
            } else {
                pending.reset();
            }
        }
    } else if (msg.id==MESSAGE_MOUSE_MOVE) {
        const i32 hovered=findWidget(msg.mouseX,msg.mouseY);
        const i32 previous=m_hover.current;
        if (m_hover.update(hovered)) {
            redraw=true;
            if (m_page.directActions) {
                // The campaign page historically clears just its previous
                // plate. The instance-local hover prevents a stale ID from
                // another installation/page from reaching GetWidget.
                if (const auto* old=find(m_page,previous))
                    GetWidget(old->id)->send_message(widget::WIDGET_CLEAR_STATUS,widget::WIDGET_HIGHLIGHTED);
            } else {
                for (const auto& item:m_page.items)
                    GetWidget(item.id)->send_message(widget::WIDGET_CLEAR_STATUS,widget::WIDGET_HIGHLIGHTED);
            }
            // Decoration is not an action, but retaining its hover identity
            // preserves the original redraw when moving across the banner.
            if (const auto* item=find(m_page,hovered))
                GetWidget(item->id)->send_message(widget::WIDGET_SET_STATUS,widget::WIDGET_HIGHLIGHTED);
        }
    }
    if (VideoNeedsUpdate() || redraw)
        RefreshVideoWidgets();
    if (pending) {
        gpWindowManager->dialogReturn=*pending;
        msg.id=MESSAGE_WIDGET;
        msg.codeX=msg.codeY=widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }
    return MESSAGE_DISPATCH_CONSUME;
}
