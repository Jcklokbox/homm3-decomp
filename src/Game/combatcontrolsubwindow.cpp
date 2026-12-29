#include "text.h"
#include <cstdio>
#include <utility>

#include "combatcontrolsubwindow.h"

#include "border.h"
#include "battlequeue.h"
#include "bitmap16.h"
#include "bitmap816.h"
#include "palette.h"
#include "resourcemanager.h"
#include "wingraph.h"
#include "button.h"
#include "cmbtmgr.h"
#include "combatoptionswindow.h"
#include "combatwindow.h"
#include "game.h"
#include "iconwdgt.h"
#include "inputmgr.h"
#include "kb.h"
#include "slider.h"
#include "terrain.h"
#include "textresource.h"
#include "textwdgt.h"
#include "widget.h"
#include "window.h"
#include "winmgr.h"

// Rows 0..3 and 6..8 of gCombatWindowHelp serve both control bars.
// The combat log uses rows 4 and 5, and the placement buttons use 9 and 10.
// Two human players disable Auto Combat through the parent window.
type_combat_sub_window::type_combat_sub_window(
    heroWindow* parent, const char* background_sprite_name)
    : TSubWindow(0, COMBAT_AREA_HEIGHT, SCREEN_WIDTH,
                 SCREEN_HEIGHT - COMBAT_AREA_HEIGHT, parent)
{
    m_rolloverWidget = NULL;
    Widgets.reserve(10);

    bitmapBorder* background = new bitmapBorder(
        0, 0, SCREEN_WIDTH, SCREEN_HEIGHT - COMBAT_AREA_HEIGHT,
        TCombatWindow::COMBAT_CONTROL_BACKGROUND_ID,
        background_sprite_name, widget::BITMAP_BORDER);
    if (gpCombatManager->iPlayer[gpCombatManager->currControl] >= 0)
        background->SetPlayerPaletteColors(
            gpCombatManager->iPlayer[gpCombatManager->currControl]);
    else
        background->SetPlayerPaletteColors(gpGame->GetLocalPlayerGamePos());
    Widgets.push_back(background);

    button* b = new button(54, 5, 48, 36,
        TCombatWindow::COMBAT_SURRENDER_ID, "icm001.def");
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_SURRENDER].Rollover,
        gCombatWindowHelp[COMBAT_HELP_SURRENDER].RightClick, true);
    b->set_hotkey(KEYCODE_S);
    Widgets.push_back(b);

    b = new button(105, 5, 48, 36,
        TCombatWindow::COMBAT_RETREAT_ID, "icm002.def");
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_RETREAT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_RETREAT].RightClick, true);
    b->set_hotkey(KEYCODE_R);
    Widgets.push_back(b);

    b = new button(3, 5, 48, 36,
        TCombatWindow::COMBAT_OPTIONS_ID, "icm003.def");
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_OPTIONS].Rollover,
        gCombatWindowHelp[COMBAT_HELP_OPTIONS].RightClick, true);
    b->set_hotkey(KEYCODE_O);
    Widgets.push_back(b);

    b = new button(156, 5, 48, 36,
        TCombatWindow::COMBAT_AUTO_COMBAT_ID, "icm004.def");
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_AUTO_COMBAT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_AUTO_COMBAT].RightClick, true);
    b->set_hotkey(KEYCODE_A);
    Widgets.push_back(b);

    b = new button(645, 5, 48, 36,
        TCombatWindow::COMBAT_CAST_SPELL_ID, "icm005.def");
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_CAST_SPELL].Rollover,
        gCombatWindowHelp[COMBAT_HELP_CAST_SPELL].RightClick, true);
    b->set_hotkey(KEYCODE_C);
    Widgets.push_back(b);

    b = new button(696, 5, 48, 36,
        TCombatWindow::COMBAT_WAIT_ID, "icm006.def");
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_WAIT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_WAIT].RightClick, true);
    b->set_hotkey(KEYCODE_W);
    Widgets.push_back(b);

    b = new button(747, 5, 48, 36,
        TCombatWindow::COMBAT_DEFEND_ID, "icm007.def");
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_DEFEND].Rollover,
        gCombatWindowHelp[COMBAT_HELP_DEFEND].RightClick, true);
    b->set_hotkey(KEYCODE_D);
    b->set_hotkey(KEYCODE_SPACE);
    Widgets.push_back(b);

    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
    }

    if (gpCombatManager->IsHuman[COMBAT_ATTACKER]
        && gpCombatManager->IsHuman[COMBAT_DEFENDER])
        parent->WidgetSetStatus(TCombatWindow::COMBAT_AUTO_COMBAT_ID,
                                widget::WIDGET_DIMMED_NODRAW);
}

type_combat_sub_window::~type_combat_sub_window()
{
    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it) {
        widget* item = *it;
        if (item) {
            ParentWindow->RemoveWidget(item);
            delete item;
        }
    }
}

void type_combat_sub_window::set_rollover(const char*)
{
}

void type_combat_sub_window::set_rollover_buttons(i32, i32)
{
}

void type_combat_sub_window::DisableAllButtons()
{
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_SURRENDER_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_RETREAT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_OPTIONS_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_AUTO_COMBAT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_CAST_SPELL_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_WAIT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_DEFEND_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->DrawWindow(false);
    gpWindowManager->UpdateScreen(X, Y, Width, Height);
}

// The ribbon uses the normal combat-log background, native 32px creature
// portraits, game player palette and the same selection color as other
// creature choice interfaces. It has no independently styled hover state.
class TCombatQueueWidget : public bitmapBorder {
    struct Entry {
        const army* stack;
        i32 type, count, player;
        bool current;
        bool operator==(const Entry& b) const {
            return stack==b.stack && type==b.type && count==b.count && player==b.player && current==b.current;
        }
    };
    CSprite* portraits;
    font* countFont;
    std::vector<Entry> entries;
    i32 page = 0;
public:
    TCombatQueueWidget()
        : bitmapBorder(battlequeue::logX, battlequeue::logY-COMBAT_AREA_HEIGHT,
                       battlequeue::logWidth,battlequeue::logHeight,TCombatWindow::COMBAT_QUEUE_ID,
                       "cRollovr.pcx",widget::BITMAP_BORDER),
          portraits(ResourceManager::GetSprite("cprsmall.def")),
          countFont(ResourceManager::GetFont("tiny.fnt"))
    {
        status &= ~(WIDGET_ACTIVE | WIDGET_DRAWN);
    }
    ~TCombatQueueWidget() override {
        ResourceManager::Dispose(portraits);
        ResourceManager::Dispose(countFont);
    }
    bool Refresh() {
        std::vector<Entry> next;
        for (const army* stack : gpCombatManager->BuildTurnQueue())
            next.push_back({stack,stack->armyType,stack->numTroops,
                gpCombatManager->iPlayer[stack->get_controlling_side()],gpCombatManager->IsTurnQueueCurrent(stack)});
        if (next == entries) return false;
        if (next.empty() || entries.empty() || next.front().stack != entries.front().stack)
            page=0;
        entries=std::move(next);
        page=battlequeue::pageStart(page,static_cast<i32>(entries.size()));
        return true;
    }
    bool Empty() const { return entries.empty(); }
    bool Previous() const { return page>0; }
    bool Next() const { return page+battlequeue::visibleSlots<static_cast<i32>(entries.size()); }
    bool Scroll(i32 delta) {
        const i32 next=battlequeue::pageStart(page+delta*battlequeue::visibleSlots,static_cast<i32>(entries.size()));
        if (next==page) return false;
        page=next;
        return true;
    }
    const army* ArmyAt(i32 sx,i32 sy) const {
        const i32 slot=battlequeue::slotAt(sx-parentWindow->x,sy-parentWindow->y);
        if (!(status&WIDGET_DRAWN) || slot<0 || page+slot>=static_cast<i32>(entries.size())) return nullptr;
        const Entry& entry=entries[page+slot];
        // An army slot may have been killed/reused since the last visual
        // frame; never reveal a newly summoned stack through a stale icon.
        return entry.stack->armyType==entry.type && entry.stack->numTroops>0
            && !entry.stack->Is(creatureDead) ? entry.stack : nullptr;
    }
    void Draw() const override {
        if (!(status&WIDGET_DRAWN)) return;
        Bitmap16Bit* screen=gpWindowManager->screenBitmap;
        const i32 dx=parentWindow->x+x,dy=parentWindow->y+y;
        // Exactly the same opaque background copy as bitmapBackedTextWidget.
        borderBitmap->Draw(0,0,std::min<i32>(borderBitmap->GetWidth(),width),
            std::min<i32>(borderBitmap->GetHeight(),height),screen,dx,dy,false);
        for (i32 i=0; i<battlequeue::visibleSlots && page+i<static_cast<i32>(entries.size()); ++i) {
            const Entry& e=entries[page+i];
            const i32 px=dx+i*battlequeue::cellWidth;
            const i32 frame=e.type+CREATURE_PORTRAIT_FIRST_FRAME;
            const i32 size=battlequeue::iconSize;
            const i32 countH=std::min(size/2,countFont->fs.height+1);
            if (frame>=0 && frame<portraits->GetNumFrames()) {
                const i32 w=std::min(size,portraits->GetWidth()),h=std::min(size,portraits->GetHeight());
                portraits->DrawInterface(frame,0,0,w,h,screen,px,dy,false);
            } else {
                countFont->DrawBoundedString(e.stack->GetName(),screen,px+1,dy+1,size-2,size-countH-2,
                    font::PRIMARY,font::CENTER_JUSTIFIED);
            }
            const u16 color=e.player>=0 && e.player<kNumPlayers
                ? gPlayerPalette->Palette[e.player*32+16] : gGamePalette->Palette[0];
            screen->FillRect(px+1,dy+size-countH,size-2,countH-1,color);
            char number[16];
            std::snprintf(number,sizeof(number),"%d",e.count);
            if (countFont->LongestLineWidth(number)<=size-2)
                countFont->DrawBoundedString(number,screen,px+1,dy+size-countH,size-2,countH-1,
                    font::WHITE,font::CENTER_JUSTIFIED
                    | (countFont->fs.height<=countH-1 ? font::VERT_CENTER_JUSTIFIED : 0));
            if (e.current)
                screen->FrameRect(px,dy,size,size,gGamePalette->Palette[coloredBorderFrame::SELECTION_COLOR]);
        }
    }
};

// Keep even null entries in Widgets, but register only live widgets.
// The placement bar skips null entries in both lists.
TCombatControlSubWindow::TCombatControlSubWindow(heroWindow* parent)
    : type_combat_sub_window(parent, "cbar.pcx")
{
    std::vector<widget*> new_widgets;

    m_rolloverWidget = new bitmapBackedTextWidget(214, 7, 400, 32, "",
        "smalfont.fnt", "cRollovr.pcx", font::PRIMARY,
        TCombatWindow::COMBAT_ROLLOVER_ID,
        font::CENTER_JUSTIFIED, widget::TEXT_WIDGET);
    m_rolloverWidget->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_ROLLOVER].Rollover,
        gCombatWindowHelp[COMBAT_HELP_ROLLOVER].RightClick, true);
    new_widgets.push_back(m_rolloverWidget);
    m_queueWidget = new TCombatQueueWidget();
    new_widgets.push_back(m_queueWidget);

    m_logScrollUpButton = new type_func_button(624, 5, 18, 17,
        TCombatWindow::COMBAT_LOG_SCROLL_UP_ID,
        "ComSlide.def", TCombatWindow::scroll_up);
    m_logScrollUpButton->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].Rollover,
        gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].RightClick, true);
    m_logScrollUpButton->set_disabled_frame(SLIDER_DECREASE_PRESSED);
    m_logScrollUpButton->set_hotkey(KEYCODE_UP);
    new_widgets.push_back(m_logScrollUpButton);

    m_logScrollDownButton = new type_func_button(624, 24, 18, 17,
        TCombatWindow::COMBAT_LOG_SCROLL_DOWN_ID,
        "ComSlide.def", TCombatWindow::scroll_down,
        SLIDER_INCREASE_FRAME, SLIDER_INCREASE_PRESSED);
    m_logScrollDownButton->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].Rollover,
        gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].RightClick, true);
    m_logScrollDownButton->set_hotkey(KEYCODE_DOWN);
    m_logScrollDownButton->set_disabled_frame(SLIDER_INCREASE_PRESSED);
    new_widgets.push_back(m_logScrollDownButton);

    for (std::vector<widget*>::iterator it = new_widgets.begin(); it != new_widgets.end(); ++it) {
        Widgets.push_back(*it);
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
    }

    m_logScrollUpButton->send_message(widget::WIDGET_SET_STATUS,
        widget::WIDGET_DIMMED);
    m_logScrollDownButton->send_message(widget::WIDGET_SET_STATUS,
        widget::WIDGET_DIMMED);
}

TCombatControlSubWindow::~TCombatControlSubWindow()
{
}

void TCombatControlSubWindow::UpdateScrollButtons()
{
    const bool up = m_queueVisible ? m_queueWidget->Previous() : m_logVisible && m_logStart>0;
    const bool down = m_queueVisible ? m_queueWidget->Next() : m_logVisible && m_logStart+2<m_logCount;
    auto mark = [&](type_func_button* arrow,bool enable) {
        const bool was=(arrow->status & widget::WIDGET_DIMMED)==0;
        if (enable) arrow->status &= ~widget::WIDGET_DIMMED;
        else arrow->status |= widget::WIDGET_DIMMED;
        m_queueDirty |= was!=enable;
    };
    mark(m_logScrollUpButton,up);
    mark(m_logScrollDownButton,down);
}

void TCombatControlSubWindow::set_rollover_buttons(i32 start, i32 count)
{
    m_logStart=start;
    m_logCount=count;
    UpdateScrollButtons();
}

void TCombatControlSubWindow::set_rollover(const char* new_text)
{
    m_rolloverWidget->SetText(new_text);
    if (m_logVisible) {
        m_rolloverWidget->send_message(widget::WIDGET_DRAW, 0);
        m_rolloverWidget->force_update();
    }
}

void TCombatControlSubWindow::RefreshQueue(bool wantQueue,bool wantLog,bool update)
{
    if (wantQueue && m_queueWidget->Refresh()) m_queueDirty=true;
    const bool queueVisible=wantQueue && !m_queueWidget->Empty();
    const bool logVisible=wantLog && !queueVisible;
    if (queueVisible!=m_queueVisible || logVisible!=m_logVisible) m_queueDirty=true;
    m_queueVisible=queueVisible;
    m_logVisible=logVisible;
    if (queueVisible) m_queueWidget->status |= widget::WIDGET_DRAWN;
    else m_queueWidget->status &= ~widget::WIDGET_DRAWN;
    if (logVisible) m_rolloverWidget->status |= widget::WIDGET_DRAWN|widget::WIDGET_ACTIVE;
    else m_rolloverWidget->status &= ~(widget::WIDGET_DRAWN|widget::WIDGET_ACTIVE);
    UpdateScrollButtons();
    if (!m_queueDirty || !update) return;
    // The original chat edit owns this area while typing. Never paint
    // queue or log pixels over it.
    if (m_queueVisible) m_queueWidget->Draw();
    else if (m_logVisible) m_rolloverWidget->Draw();
    m_logScrollUpButton->Draw();
    m_logScrollDownButton->Draw();
    gpWindowManager->UpdateScreen(battlequeue::logX+ParentWindow->x,
        COMBAT_AREA_HEIGHT+ParentWindow->y, 642-battlequeue::logX, SCREEN_HEIGHT-COMBAT_AREA_HEIGHT);
    m_queueDirty=false;
}

bool TCombatControlSubWindow::ScrollQueue(i32 delta)
{
    if (!m_queueVisible) return false;
    if (m_queueWidget->Scroll(delta)) {
        m_queueDirty=true;
        RefreshQueue(true,true,true);
    }
    return true;
}

const army* TCombatControlSubWindow::QueueArmyAt(i32 x,i32 y) const
{
    return m_queueVisible ? m_queueWidget->ArmyAt(x,y) : nullptr;
}

void TCombatControlSubWindow::DisableAllButtons()
{
    type_combat_sub_window::DisableAllButtons();
}

TCombatPlacementSubWindow::TCombatPlacementSubWindow(heroWindow* parent)
    : type_combat_sub_window(parent, "CoPlacbr.pcx")
{
    std::vector<widget*> new_widgets;

    // Ending placement uses the same number as DIALOG_RETURN_OK.
    widget* new_widget = new button(213, 4, 198, 36,
        TCombatWindow::COMBAT_PLACEMENT_NEXT_ID, "ICM011.def",
        button::eButtonNormal, button::eButtonSelected, false, KEYCODE_SPACE);
    new_widget->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_PLACEMENT_NEXT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_PLACEMENT_NEXT].RightClick, true);
    new_widgets.push_back(new_widget);

    new_widget = new button(419, 4, 198, 36,
        TCombatWindow::COMBAT_END_PLACEMENT_ID, "ICM012.def",
        button::eButtonNormal, button::eButtonSelected, false, KEYCODE_ENTER);
    new_widget->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_END_PLACEMENT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_END_PLACEMENT].RightClick, true);
    new_widgets.push_back(new_widget);

    for (std::vector<widget*>::iterator it = new_widgets.begin(); it != new_widgets.end(); ++it) {
        widget* w = *it;
        if (w) {
            Widgets.push_back(w);
            AddWidget(w, APPEND_PRIORITY);
        }
    }
}

TCombatPlacementSubWindow::~TCombatPlacementSubWindow()
{
}

void TCombatPlacementSubWindow::DisableAllButtons()
{
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_PLACEMENT_NEXT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_END_PLACEMENT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    type_combat_sub_window::DisableAllButtons();
}

TCombatHeroSubWindow::TCombatHeroSubWindow(
    i32 x, i32 y, i32 w, i32 h, heroWindow* parent)
    : TSubWindow(x, y, w, h, parent)
{
    Widgets.reserve(12);

    m_backgroundWidget = new bitmapBorder(
        0, 0, 78, 202, 0x834, "CHrPop.pcx", widget::BITMAP_BORDER);
    Widgets.push_back(m_backgroundWidget);
    m_portrait = new bitmapBorder(
        10, 6, HERO_PORTRAIT_WIDTH, HERO_PORTRAIT_HEIGHT,
        0x835, NULL, widget::BITMAP_BORDER);
    Widgets.push_back(m_portrait);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_ATTACK_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 75, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x836, font::LEFT_JUSTIFIED));
    m_attackText = new textWidget(
        9, 75, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x837, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_attackText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_DEFENSE_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 87, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x838, font::LEFT_JUSTIFIED));
    m_defenseText = new textWidget(
        9, 87, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x839, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_defenseText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_POWER_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 99, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x83a, font::LEFT_JUSTIFIED));
    m_powerText = new textWidget(
        9, 99, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x83b, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_powerText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_KNOWLEDGE_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 111, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x83c, font::LEFT_JUSTIFIED));
    m_knowledgeText = new textWidget(
        9, 111, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x83d, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_knowledgeText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_MORALE]);
    Widgets.push_back(new textWidget(
        9, 131, 60, 12, gText, "tiny.fnt", font::PRIMARY,
        0x83e, font::LEFT_JUSTIFIED));
    m_moraleIcon = new iconWidget(
        47, 131, 22, 12, 0x83f, "imrls.def");
    Widgets.push_back(m_moraleIcon);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_LUCK]);
    Widgets.push_back(new textWidget(
        9, 143, 60, 12, gText, "tiny.fnt", font::PRIMARY,
        0x840, font::LEFT_JUSTIFIED));
    m_luckIcon = new iconWidget(
        47, 143, 22, 12, 0x841, "ilcks.def");
    Widgets.push_back(m_luckIcon);

    m_manaText = new textWidget(
        7, 165, 64, 30, NULL, "tiny.fnt", font::WHITE,
        0x842, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    Widgets.push_back(m_manaText);

    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
        AddWidget(w, APPEND_PRIORITY);
    }

    m_shown = false;
}

// The hero and creature panels delete their widgets without calling RemoveWidget.

TCombatHeroSubWindow::~TCombatHeroSubWindow()
{
    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it) {
        widget* w = *it;
        if (w)
            delete w;
    }
}

void TCombatHeroSubWindow::Update(const hero& info, const hero* otherHero,
                                  bool on_cursed_ground)
{
    char buffer[64];

    m_backgroundWidget->SetPlayerPaletteColors(info.playerOwner);
    m_portrait->SetImage(akHeroTraits[info.portrait].m_large_portrait_name);

    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillAttack));
    m_attackText->SetText(buffer);
    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillDefense));
    m_defenseText->SetText(buffer);
    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillPower));
    m_powerText->SetText(buffer);
    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillKnowledge));
    m_knowledgeText->SetText(buffer);

    m_moraleIcon->SetIconFrame(
        info.GetMorale(otherHero, on_cursed_ground, true)
        + MORALE_LUCK_NEUTRAL_FRAME);
    m_luckIcon->SetIconFrame(
        info.GetLuck(otherHero, on_cursed_ground, true)
        + MORALE_LUCK_NEUTRAL_FRAME);

    sprintf(buffer, "%s\n%d/%d", (*GameText)[GENERAL_TEXT_SPELL_POINTS_LABEL], info.mana,
            info.GetMaxMana());
    m_manaText->SetText(buffer);
}

void TCombatHeroSubWindow::Show()
{
    if (m_shown)
        return;
    SaveBackground();
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status |= widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN;
    }
    Draw(false, heroWindow::MIN_WIDGET_ID, heroWindow::MAX_WIDGET_ID);
    gpWindowManager->UpdateScreen(
        X + ParentWindow->x, Y + ParentWindow->y, Width + 1, Height);
    m_shown = true;
}

void TCombatHeroSubWindow::UnShow()
{
    if (!m_shown)
        return;
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
    }
    m_shown = false;
    // Retail bug: the original puts back what it saved: stacks, shades and
    // chat as they were when the panel appeared.
    Bitmap16Bit scene(SCREEN_WIDTH, SCREEN_HEIGHT);
    gpCombatManager->ComposeScene(&scene);
    ReplaceBackground(scene);
    RestoreBackground();
}

// Each layout has its own spell icon origins and spacing. Both finish with
// a text overlay for the case where no spells are active.
TCombatCreatureSubWindow::TCombatCreatureSubWindow(
    i32 x, i32 y, i32 w, i32 h, heroWindow* parent, i32 view_level)
    : TSubWindow(x, y, w, h, parent), m_viewLevel(view_level)
{
    Widgets.reserve(11);

    if (view_level == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE) {
        m_backgroundWidget = new bitmapBorder(
            0, 0, 78, 288, 0x898, "CCrPop.pcx", widget::BITMAP_BORDER);
        Widgets.push_back(m_backgroundWidget);
        m_creatureIcon = new iconWidget(
            10, 6, STACK_ICON_WIDTH, STACK_ICON_HEIGHT, 0x899, "TwCrPort.def");
        Widgets.push_back(m_creatureIcon);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_ATTACK_ABBREVIATION]);
        Widgets.push_back(new textWidget(
            9, 75, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x89a, font::LEFT_JUSTIFIED));
        m_attackText = new textWidget(
            9, 75, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x89b, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_attackText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_DEFENSE_ABBREVIATION]);
        Widgets.push_back(new textWidget(
            9, 87, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x89c, font::LEFT_JUSTIFIED));
        m_defenseText = new textWidget(
            9, 87, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x89d, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_defenseText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_DAMAGE_ABBREVIATION]);
        Widgets.push_back(new textWidget(
            9, 99, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x89e, font::LEFT_JUSTIFIED));
        m_damageText = new textWidget(
            9, 99, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x89f, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_damageText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_HEALTH_LABEL]);
        Widgets.push_back(new textWidget(
            9, 111, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x8a0, font::LEFT_JUSTIFIED));
        m_healthText = new textWidget(
            9, 111, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x8a1, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_healthText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_MORALE]);
        Widgets.push_back(new textWidget(
            9, 131, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x8a2, font::LEFT_JUSTIFIED));
        m_moraleIcon = new iconWidget(
            47, 131, 22, 12, 0x8a3, "imrls.def");
        Widgets.push_back(m_moraleIcon);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_LUCK]);
        Widgets.push_back(new textWidget(
            9, 143, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x8a4, font::LEFT_JUSTIFIED));
        m_luckIcon = new iconWidget(
            47, 143, 22, 12, 0x8a5, "ilcks.def");
        Widgets.push_back(m_luckIcon);

        m_countText = new textWidget(
            10, 8, STACK_ICON_WIDTH, STACK_ICON_HEIGHT, NULL, "Verd10B.fnt", font::WHITE,
            0x8a6, font::RIGHT_JUSTIFIED | font::BOTTOM_JUSTIFIED);
        Widgets.push_back(m_countText);

        i32 spellX = 15;
        i32 spellY = 169;
        i32 spellWidth = ACTIVE_SPELL_ICON_WIDTH;
        i32 spellHeight = ACTIVE_SPELL_ICON_HEIGHT;
        i32 spellSpacing = 38;
        for (i32 i = 0; i < SPELL_ICON_COUNT; ++i) {
            m_spellIcons[i] = new iconWidget(
                spellX, spellY, spellWidth, spellHeight, 0x8a7 + i,
                "spellint.def", ACTIVE_SPELL_EMPTY_FRAME);
            Widgets.push_back(m_spellIcons[i]);
            spellY += spellSpacing;
        }
        m_spellText = new textWidget(
            15, 169, spellWidth, spellHeight, "", "tiny.fnt", font::PRIMARY,
            0x8aa, font::CENTER_JUSTIFIED);
    } else {
        m_backgroundWidget = new bitmapBorder(
            0, 0, 78, 126, 0x898, "SpellInf.pcx", widget::BITMAP_BORDER);
        Widgets.push_back(m_backgroundWidget);

        i32 spellX = 15;
        i32 spellY = 7;
        i32 spellWidth = ACTIVE_SPELL_ICON_WIDTH;
        i32 spellHeight = ACTIVE_SPELL_ICON_HEIGHT;
        i32 spellSpacing = 38;
        for (i32 i = 0; i < SPELL_ICON_COUNT; ++i) {
            m_spellIcons[i] = new iconWidget(
                spellX, spellY, spellWidth, spellHeight, 0x8a7 + i,
                "spellint.def", ACTIVE_SPELL_EMPTY_FRAME);
            Widgets.push_back(m_spellIcons[i]);
            spellY += spellSpacing;
        }
        m_spellText = new textWidget(
            15, 7, spellWidth, spellHeight, "", "tiny.fnt", font::PRIMARY,
            0x8aa, font::CENTER_JUSTIFIED);
    }

    Widgets.push_back(m_spellText);
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
        AddWidget(w, APPEND_PRIORITY);
    }
    m_shown = false;
}

TCombatCreatureSubWindow::~TCombatCreatureSubWindow()
{
    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it) {
        widget* w = *it;
        if (w)
            delete w;
    }
}

void TCombatCreatureSubWindow::Update(const army& info, const hero* owner)
{
    i32 gamePos;
    char buffer[64];

    if (owner != NULL)
        gamePos = owner->playerOwner;
    else
        gamePos = gpGame->GetLocalPlayerGamePos();
    m_backgroundWidget->SetPlayerPaletteColors(gamePos);

    if (m_viewLevel == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE) {
        m_creatureIcon->SetIconFrame(info.armyType + CREATURE_PORTRAIT_FIRST_FRAME);
        const TCreatureTypeTraits& normal_traits =
            akCreatureTypeTraits[info.armyType];

        bool canShoot = info.can_shoot(NULL);
        i32 attack = info.get_adjusted_attack(NULL, canShoot);
        i32 defense = info.get_adjusted_defense(NULL, true);
        if (canShoot)
            attack = max(attack, info.get_adjusted_attack(NULL, false));

        sprintf(buffer, "%d(%d)", normal_traits.attackSkill, attack);
        m_attackText->SetText(buffer);
        sprintf(buffer, "%d(%d)", normal_traits.defenseSkill, defense);
        m_defenseText->SetText(buffer);

        // Retail bug: A Ballista's damage is shown without the hero's Attack
        // skill, which multiplies the real damage and the figure in the
        // creature window.
        if (info.sMonInfo.damageLowBound != info.sMonInfo.damageHighBound) {
            sprintf(buffer, "%d-%d", info.sMonInfo.damageLowBound,
                    info.sMonInfo.damageHighBound);
        } else {
            sprintf(buffer, "%d", info.sMonInfo.damageLowBound);
        }
        m_damageText->SetText(buffer);

        sprintf(buffer, "%d", info.sMonInfo.hitPoints);
        m_healthText->SetText(buffer);

        m_moraleIcon->SetIconFrame(info.GetMorale(true) + MORALE_LUCK_NEUTRAL_FRAME);
        m_luckIcon->SetIconFrame(info.GetLuck(true) + MORALE_LUCK_NEUTRAL_FRAME);

        sprintf(buffer, "%d",
                info.numTroopsToShowOverride != army::NO_TROOP_COUNT_OVERRIDE
                    ? info.numTroopsToShowOverride
                    : info.numTroops);
        m_countText->SetText(buffer);
    }

    u32 spell = max(
        0, static_cast<i32>(info.SpellInfluenceQueue.size()) - SPELL_ICON_COUNT);
    for (i32 icon = 0; icon < SPELL_ICON_COUNT; ++icon) {
        if (spell < info.SpellInfluenceQueue.size()) {
            m_spellIcons[icon]->SetIconFrame(
                info.SpellInfluenceQueue[spell] + ACTIVE_SPELL_FIRST_FRAME);
        } else {
            m_spellIcons[icon]->SetIconFrame(ACTIVE_SPELL_EMPTY_FRAME);
        }
        ++spell;
    }

    if (info.SpellInfluenceQueue.size() == 0)
        m_spellText->SetText((*GameText)[GENERAL_TEXT_NO_ACTIVE_SPELLS]);
    else
        m_spellText->SetText("");
}

void TCombatCreatureSubWindow::Show()
{
    if (m_shown)
        return;
    SaveBackground();
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status |= widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN;
    }
    Draw(false, heroWindow::MIN_WIDGET_ID, heroWindow::MAX_WIDGET_ID);
    gpWindowManager->UpdateScreen(
        X + ParentWindow->x, Y + ParentWindow->y, Width, Height);
    m_shown = true;
}

void TCombatCreatureSubWindow::UnShow()
{
    if (!m_shown)
        return;
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
    }
    m_shown = false;
    // Retail bug: the original puts back what it saved: stacks, shades and
    // chat as they were when the panel appeared.
    Bitmap16Bit scene(SCREEN_WIDTH, SCREEN_HEIGHT);
    gpCombatManager->ComposeScene(&scene);
    ReplaceBackground(scene);
    RestoreBackground();
}
