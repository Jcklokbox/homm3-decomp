#include "text.h"

#include "combatwindow.h"
#include "queuecard.h"

#include "bitmap16.h"
#include "border.h"
#include "cmbtmgr.h"
#include "combatoptionswindow.h"
#include "combatcontrolsubwindow.h"
#include "font.h"
#include "customcampaign.h"
#include "game.h"
#include "inputmgr.h"
#include "kb.h"
#include "kbwin.h"
#include "message.h"
#include "misc.h"
#include "prefs.h"
#include "remote.h"
#include "subwindow.h"
#include "terrain.h"
#include "textntry.h"
#include "textresource.h"
#include "textwdgt.h"
#include "widget.h"
#include "winmgr.h"

// The chat callbacks use this window while it is open.
static TCombatWindow* g_combatWindow = NULL;

// A recognized command replaces the outgoing text and marks the game.
void CheckCombatCheatCode(std::string& chatString)
{
    // Combat keeps its own copies of the encoded commands.
    static const char bluePillCode[] = "ajpoyhrcvyy";
    static const char redPillCode[] = "ajperqcvyy";
    static const char allSpellsCode[] = "ajpgurervfabfcbba";
    hero* currentHero =
        gpCombatManager->Heroes[gpCombatManager->currControl];
    i32 spell;
    bool recognized = false;
    TCheatCode code(chatString.c_str());

    if (code.compare(bluePillCode)) {
        recognized = true;
        gpCombatManager->kill_side(gpCombatManager->currControl);
    } else if (code.compare(redPillCode)) {
        recognized = true;
        gpCombatManager->kill_side(opposite_combat_side(gpCombatManager->currControl));
    } else if (code.compare(allSpellsCode)
               && currentHero) {
        recognized = true;
        currentHero->mana = CHEAT_SPELL_POINTS;
        if (!currentHero->IsWieldingArtifact(eArtifactSpellbook)) {
            currentHero->GiveArtifact(type_artifact(eArtifactSpellbook));
        }
        for (spell = 0; spell < kNumSpells; spell++) {
            currentHero->AddSpell(spell);
        }
    }

    if (recognized) {
        chatString = (*GameText)[GENERAL_TEXT_CHEATER];
        gpGame->bIsCheater = 1;
        if (gbInCampaign)
            gpGame->sCampaign.set_cheated(true);
    }
}

class CCombatChatEdit : public CGameChatEdit {
public:
    CCombatChatEdit(
        i32 textWidgetX, i32 textWidgetY,
        i32 textWidgetWidth, i32 textWidgetHeight,
        i32 textStringSize, const char* textString, const char* textFontName,
        i32 colorIndex, font::EJustify justification,
        const char* backgroundIconName, i32 backgroundFrame,
        i32 textWidgetId, i32 textWidgetStyle, i32 iReadType,
        i32 textInsetX, i32 textInsetY)
        : CGameChatEdit(textWidgetX, textWidgetY, textWidgetWidth, textWidgetHeight,
                        textStringSize, textString, textFontName, colorIndex,
                        justification, backgroundIconName, backgroundFrame,
                        textWidgetId, textWidgetStyle, iReadType, textInsetX, textInsetY)
    {
    }

    virtual i32 OnKeyPress(message& msg)
    {
        if (activated)
            return CGameChatEdit::OnKeyPress(msg);

        const bool wholeText = AsksForWholeText(msg);
        if (GetCharPressed(msg) == KEYCODE_TAB) {
            g_combatWindow->OnChatActivate(true);
            activated = true;
            SetFocus(true);
            parentWindow->SetFocus(id);
            Draw();
            gpWindowManager->UpdateScreen(
                x + parentWindow->x, y + parentWindow->y, width, height);
            if (wholeText)
                EditWholeText();
            return 1;
        }
        return 0;
    }

    virtual void SendChat(const char* sChat, i32 toWho)
    {
        std::string chatString(sChat);
        if (!gpGame->IsMultiplayer()) {
            CheckCombatCheatCode(chatString);
        }

        activated = false;
        ::SendChat(chatString.c_str(), toWho);
        parentWindow->SetFocus(NO_WIDGET_ID);
        SetFocus(false);

        g_combatWindow->OnChatActivate(false);
    }

    virtual i32 OnEscape(message msg)
    {
        activated = false;
        parentWindow->SetFocus(NO_WIDGET_ID);
        SetFocus(false);
        Draw();

        g_combatWindow->OnChatActivate(false);
        return 1;
    }

    virtual void UpdateScreen()
    {
        if (activated) {
            Draw();
            gpWindowManager->UpdateScreen(
                parentWindow->x + x, parentWindow->y + y, width, height);
        }
    }
};

TCombatWindow::TCombatWindow(bool do_placement)
    : heroWindow(0, 0, SCREEN_WIDTH, canvasHeight(),
                 BACKDROP)
{
    g_combatWindow = this;
    m_chatWidget = NULL;
    m_chatEdit = NULL;
    m_controlSubWindow = NULL;

    Widgets.reserve(3);
    Widgets.push_back(new border(
        0, 0, SCREEN_WIDTH, COMBAT_AREA_HEIGHT, COMBAT_FIELD_ID, widget::BORDER));

    m_chatWidget = new textWidget(
        75, 100, 520, 440, NULL,
        "medfont.fnt",
        font::CHAT, COMBAT_CHAT_TEXT_ID, font::BOTTOM_JUSTIFIED);
    const auto bar=queuecard::screenLayout(height>SCREEN_HEIGHT,width,height);
    m_chatEdit = new CCombatChatEdit(
        bar.log.x,bar.log.y,bar.log.width,bar.log.height,CHAT_LINE_LIMIT,
        "",
        "smalfont.fnt",
        font::WHITE, font::LEFT_JUSTIFIED,
        "cRollovr.pcx",
        0, 2, widget::TEXT_ENTRY_WIDGET, textEntryWidget::READ_TYPE_INSET, 3, 0);
    if (bar.extended) m_chatEdit->SetFittedBackground(3,3);
    Widgets.push_back(m_chatEdit);
    Widgets.push_back(m_chatWidget);

    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it) {
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
        else
            MemError();
    }

    if (do_placement) {
        m_controlSubWindow = new TCombatPlacementSubWindow(this);
        WidgetSetStatus(COMBAT_CAST_SPELL_ID, widget::WIDGET_DIMMED);
        WidgetSetStatus(COMBAT_WAIT_ID, widget::WIDGET_DIMMED);
        WidgetSetStatus(COMBAT_DEFEND_ID, widget::WIDGET_DIMMED);
    } else {
        m_controlSubWindow = new TCombatControlSubWindow(this);
    }

    m_heroSubWindows[COMBAT_ATTACKER] =
        new TCombatHeroSubWindow(1, 135, 78, 202, this);
    m_heroSubWindows[COMBAT_DEFENDER] =
        new TCombatHeroSubWindow(721, 135, 78, 202, this);
    m_creatureSubWindows[VERBOSE_LEFT] =
        new TCombatCreatureSubWindow(
            1, 267, 78, 288, this, TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE);
    m_creatureSubWindows[VERBOSE_RIGHT] =
        new TCombatCreatureSubWindow(
            721, 267, 78, 288, this, TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE);
    m_creatureSubWindows[COMPACT_LEFT] =
        new TCombatCreatureSubWindow(
            1, 429, 78, 126, this, TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT);
    m_creatureSubWindows[COMPACT_RIGHT] =
        new TCombatCreatureSubWindow(
            721, 429, 78, 126, this, TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT);

    m_recentMessageLines = 0;
    m_combatMessageStart = 0;
}

void TCombatWindow::Close(bool update)
{
    if (m_controlSubWindow) {
        delete m_controlSubWindow;
        m_controlSubWindow = NULL;
    }
    heroWindow::Close(update);
}

TCombatWindow::~TCombatWindow()
{
    if (m_controlSubWindow)
        delete m_controlSubWindow;

    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it)
        delete *it;

    for (u32 i = 0; i < m_combatMessages.size(); ++i)
        delete m_combatMessages[i];

    delete m_heroSubWindows[COMBAT_ATTACKER];
    delete m_heroSubWindows[COMBAT_DEFENDER];
    delete m_creatureSubWindows[VERBOSE_LEFT];
    delete m_creatureSubWindows[VERBOSE_RIGHT];
    delete m_creatureSubWindows[COMPACT_LEFT];
    delete m_creatureSubWindows[COMPACT_RIGHT];

    g_combatWindow = NULL;
}

// Both scroll arrows share help row 5.
i32 TCombatWindow::convertID2HelpID(i32 id)
{
    if (id < 0)
        return -1;

    i32 helpID;
    switch (id) {
    case COMBAT_SURRENDER_ID:
        helpID = COMBAT_HELP_SURRENDER;
        break;
    case COMBAT_RETREAT_ID:
        helpID = COMBAT_HELP_RETREAT;
        break;
    case COMBAT_OPTIONS_ID:
        helpID = COMBAT_HELP_OPTIONS;
        break;
    case COMBAT_AUTO_COMBAT_ID:
        helpID = COMBAT_HELP_AUTO_COMBAT;
        break;
    case COMBAT_ROLLOVER_ID:
        helpID = COMBAT_HELP_ROLLOVER;
        break;
    case COMBAT_LOG_SCROLL_UP_ID:
        helpID = COMBAT_HELP_LOG_SCROLL;
        break;
    case COMBAT_LOG_SCROLL_DOWN_ID:
        helpID = COMBAT_HELP_LOG_SCROLL;
        break;
    case COMBAT_CAST_SPELL_ID:
        helpID = COMBAT_HELP_CAST_SPELL;
        break;
    case COMBAT_WAIT_ID:
        helpID = COMBAT_HELP_WAIT;
        break;
    case COMBAT_DEFEND_ID:
        helpID = COMBAT_HELP_DEFEND;
        break;
    case COMBAT_PLACEMENT_NEXT_ID:
        helpID = COMBAT_HELP_PLACEMENT_NEXT;
        break;
    case COMBAT_END_PLACEMENT_ID:
        helpID = COMBAT_HELP_END_PLACEMENT;
        break;
    default:
        helpID = -1;
        break;
    }
    return helpID;
}

bool TCombatWindow::ProcessRightSelect(const message& msg)
{
    i32 helpID = convertID2HelpID(msg.codeY);
    if (helpID < 0)
        return false;

    i32 width;
    i32 height;
    const char* text = gCombatWindowHelp[helpID].RightClick;
    get_quickview_size(text, &width, &height);
    i32 x = (SCREEN_WIDTH - width) / 2;
    i32 y = (SCREEN_HEIGHT - height) / 2;
    NormalDialog(text, NORMAL_DIALOG_POPUP, x, y);
    return true;
}

static i32 visibleLogLines(const TCombatWindow& window) { return window.height>SCREEN_HEIGHT?1:2; }

// steps == 0 only checks eligibility before queuing the native input. The
// dispatch call rechecks ownership so a modal never consumes stale scroll.
bool TCombatWindow::WheelAt(i32 px,i32 py,i32 steps) {
    auto* w=g_combatWindow;
    if (!w || !w->m_controlSubWindow || !gpWindowManager->IsTopWindow(w)
        || w->IsAsleep() || w->height<=SCREEN_HEIGHT || !gpCombatManager
        || gpCombatManager->InPlacementPhase || gpCombatManager->bBattleOver
        || w->m_queueTargeting || (w->m_chatEdit && w->m_chatEdit->focus)) return false;
    px-=w->x; py-=w->y;
    const auto contains=[&](i32 id) {
        const auto* element=w->GetWidget(id);
        return element && uilayout::Rect{element->x,element->y,element->width,element->height}.contains(px,py);
    };
    if (w->QueueEnabled() && contains(COMBAT_QUEUE_ID)) {
        if (steps) {
            w->m_controlSubWindow->PageQueue(steps>0?-1:1);
            gpCombatManager->RefreshQueueHover();
        }
        return true;
    }
    if (!contains(COMBAT_ROLLOVER_ID)) return false;
    if (steps) w->scroll_rollover(steps>0?-1:1);
    return true;
}
const i32 g_messageHoldMs = 3000;

// Keep the combat log hidden while the chat field has focus.
void TCombatWindow::set_rollover(const char* new_text)
{
    if (!m_controlSubWindow)
        return;
    if (m_chatEdit->focus)
        return;
    m_controlSubWindow->set_rollover(new_text);
}

void TCombatWindow::handle_widget_hover(widget* current_widget)
{
    if (m_queuePriority && current_widget->id != COMBAT_FIELD_ID
        && current_widget->id != COMBAT_CHAT_TEXT_ID) {
        m_queuePriority=false;
        DrawQueue(true);
    }
    const char* newText = current_widget->get_help_text();
    if (m_recentMessageLines > 0
        && (!newText || current_widget->id == COMBAT_LOG_SCROLL_UP_ID
            || current_widget->id == COMBAT_LOG_SCROLL_DOWN_ID))
        return;

    if (!newText)
        set_rollover("");
    else
        set_rollover(newText);
}

void TCombatWindow::ClearCombatMessages()
{
    if (!m_recentMessageLines)
        return;
    if (GameTime::ElapsedSince(m_combatMessageTime) < g_messageHoldMs)
        return;
    m_recentMessageLines = 0;
    combat_message(
        "", false, false);
}

void TCombatWindow::show_messages(i32 start)
{
    if (start >= m_combatMessages.size())
        return;
    std::string result;
    m_combatMessageStart = start;
    result = *m_combatMessages[start];
    if (visibleLogLines(*this)>1 && start + 1 < m_combatMessages.size()) {
        result += '\n';
        result += *m_combatMessages[start + 1];
    }
    if (m_controlSubWindow)
        m_controlSubWindow->set_rollover_buttons(
            start, m_combatMessages.size());
    set_rollover(result.c_str());
    m_combatMessageTime = GameTime::Get();
}

void TCombatWindow::scroll_rollover(i32 delta)
{
    if (!m_controlSubWindow)
        return;
    if (m_controlSubWindow->ScrollQueue(delta))
        return;
    i32 start = m_combatMessageStart;
    i32 last = m_combatMessages.size() - visibleLogLines(*this);
    start += delta;
    if (start > last)
        start = last;
    if (start < 0)
        start = 0;
    show_messages(start);
}

i32 TCombatWindow::scroll_up(message& msg)
{
    if (msg.codeX == widget::WIDGET_DESELECT
        && !(msg.qualifier & MESSAGE_MODIFIER_RIGHT)) {
        TCombatWindow* window = static_cast<TCombatWindow*>(msg.window);
        window->scroll_rollover(-1);
        return 1;
    }
    return 0;
}

i32 TCombatWindow::scroll_down(message& msg)
{
    if (msg.codeX == widget::WIDGET_DESELECT
        && !(msg.qualifier & MESSAGE_MODIFIER_RIGHT)) {
        TCombatWindow* window = static_cast<TCombatWindow*>(msg.window);
        window->scroll_rollover(1);
        return 1;
    }
    return 0;
}

void TCombatWindow::combat_message(const char* new_text,
                                   bool keep, bool priority)
{
    if (gpCombatManager->IsQuickCombat())
        return;
    if (!m_controlSubWindow->m_rolloverWidget)
        return;
    if (!gpCombatManager->bCombatShowIt)
        return;
    if (gpCombatManager->bBattleOver)
        return;

    if (!keep) {
        // Preserve original damage estimates and urgent contextual hints,
        // then restore the queue when the pointer leaves that target.
        const bool changed = m_queuePriority != (priority && new_text && *new_text);
        m_queuePriority = priority && new_text && *new_text;
        if (m_recentMessageLines > 0
                && GameTime::ElapsedSince(m_combatMessageTime) < g_messageHoldMs
                && !priority) {
            if (changed) DrawQueue(true);
            return;
        }
        set_rollover(new_text);
        if (changed) DrawQueue(true);
        return;
    }

    std::string cTemp(new_text);
    size_t split = cTemp.find('\n');
    m_combatMessageTime = GameTime::Get();
    m_recentMessageLines++;

    if (split == std::string::npos) {
        m_combatMessages.push_back(new std::string(cTemp));
    } else {
        cTemp[split] = ' ';
        if (smallFont->LineLength(
                cTemp.c_str(), m_controlSubWindow->m_rolloverWidget->width) < 2) {
            m_combatMessages.push_back(new std::string(cTemp));
        } else {
            m_recentMessageLines++;
            m_combatMessages.push_back(new std::string(cTemp.substr(0, split)));
            m_combatMessages.push_back(new std::string(
                cTemp.substr(split + 1, std::string::npos)));
        }
    }

    if (m_recentMessageLines > visibleLogLines(*this))
        m_recentMessageLines = visibleLogLines(*this);
    if (!m_controlSubWindow)
        return;
    show_messages(m_combatMessages.size() - m_recentMessageLines);
}

void TCombatWindow::EndPlacementPhase()
{
    if (m_controlSubWindow) {
        delete m_controlSubWindow;
        m_controlSubWindow = NULL;
    }
    m_controlSubWindow = new TCombatControlSubWindow(this);
    DrawWindow(true);
    gpWindowManager->UpdateScreen();
}

void TCombatWindow::DrawChatText(bool update)
{
    if (!m_chatWidget)
        return;
    chatMan.UpdateWidget(m_chatWidget, true, 20);
    m_chatWidget->Draw();
    if (update) {
        gpWindowManager->UpdateScreen(
            m_chatWidget->x, m_chatWidget->y,
            m_chatWidget->width, m_chatWidget->height);
    }
}

void TCombatWindow::DrawChatEdit(bool update)
{
    if (!m_chatEdit)
        return;
    if (m_chatEdit->focus) {
        m_chatEdit->Draw();
        if (update) {
            gpWindowManager->UpdateScreen(
                m_chatEdit->x, m_chatEdit->y,
                m_chatEdit->width, m_chatEdit->height);
        }
    }
}

void TCombatWindow::OnChatActivate(bool active)
{
    m_queueChatActive=active;
    m_queuePriority=false;
    DrawQueue(false);
    if (m_controlSubWindow)
        m_controlSubWindow->Draw(true,heroWindow::MIN_WIDGET_ID,heroWindow::MAX_WIDGET_ID);

}

void TCombatWindow::DrawWindow(bool update, i32 low, i32 high)
{
    DrawQueue(false);
    heroWindow::DrawWindow(update, low, high);
    DrawChatEdit(update);
}


bool TCombatWindow::QueueEnabled() const
{
    return gConfig.bCombatBattleQueue != 0;
}

void TCombatWindow::SetQueueEnabled(bool enabled)
{
    if (QueueEnabled()!=enabled) {
        gConfig.bCombatBattleQueue=enabled;
        WritePrefs();
    }
    m_queuePriority=false;
    // A combat-options modal may still cover the bar; its normal close
    // redraw will pick up this setting instead of painting over a dialog.
    DrawQueue(true);
}

void TCombatWindow::ToggleQueue()
{
    SetQueueEnabled(!QueueEnabled());
}

void TCombatWindow::DrawQueue(bool update)
{
    if (!m_controlSubWindow || !m_controlSubWindow->m_rolloverWidget || !gpCombatManager)
        return;
    if (update && !gpWindowManager->IsTopWindow(this))
        return;
    const bool chat=m_queueChatActive || (m_chatEdit && m_chatEdit->focus);
    if(chat || m_queueTargeting || !QueueEnabled())
        SetQueueCardHover(0,0,false);
    const bool show=QueueEnabled() && (height>SCREEN_HEIGHT || (!chat && !m_queuePriority && !m_queueTargeting))
        && !gpCombatManager->InPlacementPhase && !gpCombatManager->bBattleOver;
    m_controlSubWindow->RefreshQueue(show,!chat,update);
}

void TCombatWindow::SetQueueTargeting(bool active)
{
    m_queueTargeting=active;
    m_queuePriority=false;
    DrawQueue(true);
}

bool TCombatWindow::SetQueueCardHover(i32 x,i32 y,bool enabled)
{
    return m_controlSubWindow && m_controlSubWindow->SetQueueCardHover(x,y,enabled);
}

const army* TCombatWindow::QueueArmyAt(i32 x,i32 y) const
{
    if (!m_controlSubWindow || !QueueEnabled() || (m_queueChatActive || (m_chatEdit && m_chatEdit->focus) || m_queueTargeting)
        || IsAsleep() || !gpWindowManager->IsTopWindow(this))
        return nullptr;
    return m_controlSubWindow->QueueArmyAt(x,y);
}
