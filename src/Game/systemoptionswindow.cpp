#include "systemoptionswindow.h"

#include <string.h>

#include "adventuremapwindow.h"
#include "advmgr.h"
#include "border.h"
#include "button.h"
#include "cmbtmgr.h"
#include "dialogbox.h"
#include "exec.h"
#include "game.h"
#include "iconwdgt.h"
#include "kb.h"
#include "language.h"
#include "mainmenu.h"
#include "message.h"
#include "misc.h"
#include "prefs.h"
#include "remote.h"
#include "netmsg.h"
#include "sample.h"
#include "soundmgr.h"
#include "terrain.h"
#include "text.h"
#include "textresource.h"
#include "textwdgt.h"
#include "widget.h"
#include "winmgr.h"
#include "Platform/Window.h"

// When this window opens, the adventure screen's status line shows a copy
// of one of the adventure window's help texts, the hint of the button that
// opened it. Find which, so that it can be shown in another language.
static i32 shownAdventureHelp()
{
    if (!gpAdvManager || !gpAdvManager->advWindow
            || !gpAdvManager->advWindow->RolloverWidget)
        return -1;
    const char* shown = gpAdvManager->advWindow->RolloverWidget->GetText();
    for (i32 i = 0; i <= TAdventureMapWindow::HELP_ROLLOVER; i++) {
        const char* text = gAdventureWindowHelp[i].Rollover;
        if (text && strcmp(shown, text) == 0)
            return i;
    }
    return -1;
}

namespace {

using platform::GraphicsFilter;

const char* graphicsFilterName(GraphicsFilter filter)
{
    switch (filter) {
    case GraphicsFilter::Fsr: return language::Tr("graphics.filter.fsr");
    case GraphicsFilter::PixelArt: return language::Tr("graphics.filter.pixel_art");
    case GraphicsFilter::Linear: return language::Tr("graphics.filter.linear");
    case GraphicsFilter::Nearest: return language::Tr("graphics.filter.nearest");
    }
    return language::Tr("graphics.filter.nearest");
}

// The selection is deliberately staged rather than previewed. Cancel and the
// existing network/turn-expiry paths therefore never touch the renderer or
// the saved setting. All art below is the game's ordinary dialog skin.
class TGraphicsOptionsDialog : public TDialogBox {
    static constexpr i32 dialogWidth = 384;
    static constexpr i32 dialogHeight = HOMM3_WIDE_SCREEN ? 384 : 320;
    static constexpr i32 firstFilter = 1000;
    static constexpr i32 filterCount = 4;
    static constexpr i32 widthButton = 1004;
    static constexpr i32 widthPrevious = 1005;
    static constexpr i32 widthNext = 1006;
    static constexpr i32 widths[] = { 0, 800, 960, 1060 };
    static constexpr i32 widthCount = sizeof(widths) / sizeof(widths[0]);
    GraphicsFilter m_selected;
    i32 m_widthIndex = 0;
    textButton* m_widthButton = nullptr;
    bool m_accepted = false;

    void add(widget* item)
    {
        Widgets.push_back(item);
        AddWidget(item, APPEND_PRIORITY);
    }

    void refreshSelection()
    {
        for (i32 index = 0; index < filterCount; ++index) {
            const widget::ECommands selected = index == static_cast<i32>(m_selected)
                ? widget::WIDGET_SET_STATUS : widget::WIDGET_CLEAR_STATUS;
            GetWidget(firstFilter + index)->send_message(selected, widget::WIDGET_DIMMED_NODRAW);
        }
    }

    void refreshWidth()
    {
        if (!m_widthButton)
            return;
        char text[128];
        if (widths[m_widthIndex] == 0)
            m_widthButton->SetText(language::Tr("graphics.width.auto"));
        else {
            language::FormatText(text, language::Tr("graphics.width.dimensions"),
                                 widths[m_widthIndex], SCREEN_HEIGHT);
            m_widthButton->SetText(text);
        }
    }

    i32 finish(message& msg, bool accepted)
    {
        m_accepted = accepted;
        gpWindowManager->dialogReturn = accepted ? DIALOG_RETURN_OK : DIALOG_RETURN_CANCEL;
        msg.id = MESSAGE_WIDGET;
        msg.codeX = msg.codeY = widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }

public:
    TGraphicsOptionsDialog()
        : TDialogBox((SCREEN_WIDTH - dialogWidth) / 2, (SCREEN_HEIGHT - dialogHeight) / 2,
                     dialogWidth, dialogHeight, SAVEBACK | DROP_SHADOW),
          m_selected(platform::graphicsFilter())
    {
        // Like the normal dialog, color the frame for the local player.
        if (gpGame->GetLocalPlayer()) {
            for (i32 id = beginID; id <= endID; ++id)
                BroadcastMessage(MESSAGE_WIDGET, widget::WIDGET_SET_PLAYER_PALETTE_COLORS,
                                 id, gpGame->GetLocalPlayerGamePos());
        }
        const u32 centered = font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED;
        add(new textWidget(20, 23, 344, 30, language::Tr("graphics.title"),
                           "bigfont.fnt", font::HEADING, NO_WIDGET_ID, centered));
        char description[256];
        if (platform::graphicsFilter() == platform::effectiveGraphicsFilter()) {
            language::FormatText(description, language::Tr("graphics.current"),
                                 graphicsFilterName(platform::effectiveGraphicsFilter()));
        } else {
            language::FormatText(description, language::Tr("graphics.current_fallback"),
                                 graphicsFilterName(platform::effectiveGraphicsFilter()),
                                 graphicsFilterName(platform::graphicsFilter()));
        }
        add(new textWidget(20, 57, 344, 20, description, "medfont.fnt", font::PRIMARY,
                           NO_WIDGET_ID, centered));
        language::FormatText(description, language::Tr("graphics.source_resolution"),
                             canvasWidth(), SCREEN_HEIGHT);
        add(new textWidget(20, 81, 344, 20, description, "smalfont.fnt", font::PRIMARY,
                           NO_WIDGET_ID, centered));

        for (i32 index = 0; index < filterCount; ++index)
            add(new textButton(92, 110 + 30 * index, 200, 20, firstFilter + index,
                               "gspbutt.def", graphicsFilterName(static_cast<GraphicsFilter>(index)),
                               "medfont.fnt", button::eButtonNormal, button::eButtonSelected,
                               false, 0, widget::BUTTON, font::PRIMARY));
        refreshSelection();
        if (HOMM3_WIDE_SCREEN) {
            const i32 currentWidth = platform::graphicsWidthSetting();
            for (i32 index = 0; index < widthCount; ++index)
                if (currentWidth == widths[index])
                    m_widthIndex = index;
            add(new textWidget(20, 229, 344, 20, language::Tr("graphics.width.title"),
                               "medfont.fnt", font::HEADING, NO_WIDGET_ID, centered));
            m_widthButton = new textButton(92, 253, 200, 20, widthButton, "gspbutt.def",
                                          "", "medfont.fnt", button::eButtonNormal,
                                          button::eButtonSelected, false, 0,
                                          widget::BUTTON, font::PRIMARY);
            refreshWidth();
            add(m_widthButton);
            add(new button(74, 251, 11, 24, widthPrevious, "adoplfa.def"));
            add(new button(299, 251, 11, 24, widthNext, "adoprta.def"));
            add(new textWidget(20, 284, 344, 18, language::Tr("graphics.width.deferred"),
                               "smalfont.fnt", font::PRIMARY, NO_WIDGET_ID, centered));
        }
        add(new button(110, dialogHeight - 60, DIALOG_BUTTON_WIDTH, DIALOG_BUTTON_HEIGHT,
                       DIALOG_RETURN_OK, "iOkay.def", button::eButtonNormal,
                       button::eButtonSelected, false, KEYCODE_ENTER));
        add(new button(210, dialogHeight - 60, DIALOG_BUTTON_WIDTH, DIALOG_BUTTON_HEIGHT,
                       DIALOG_RETURN_CANCEL, "iCancel.def", button::eButtonNormal,
                       button::eButtonSelected, false, KEYCODE_ESCAPE));
    }

    i32 handle_message(message& msg) override
    {
        // TSystemOptionsWindow is already a network popup, but the nested
        // dialog must also respect a lost turn or an abort while it is open.
        if (g_turnDuration.IsExpired())
            return finish(msg, false);
        if (gbRemoteOn) {
            CNetMsgHandler* handler = pDPlay->GetNetMsgHandler();
            if (handler) {
                bool received = false;
                handler->CheckHandleNet(true, &received);
                if (received && handler->GetAbortPopupMsg())
                    return finish(msg, false);
            }
        }
        if (msg.id == MESSAGE_WIDGET && msg.codeX == widget::WIDGET_DESELECT) {
            if (msg.codeY == DIALOG_RETURN_OK || msg.codeY == DIALOG_RETURN_CANCEL)
                return finish(msg, msg.codeY == DIALOG_RETURN_OK);
            if (msg.codeY >= firstFilter && msg.codeY < firstFilter + filterCount) {
                m_selected = static_cast<GraphicsFilter>(msg.codeY - firstFilter);
                refreshSelection();
                DrawWindow(true);
            } else if (m_widthButton && (msg.codeY == widthButton || msg.codeY == widthPrevious
                                        || msg.codeY == widthNext)) {
                const i32 step = msg.codeY == widthPrevious ? widthCount - 1 : 1;
                m_widthIndex = (m_widthIndex + step) % widthCount;
                refreshWidth();
                DrawWindow(true);
            }
        }
        return MESSAGE_DISPATCH_CONSUME;
    }

    bool accepted() const { return m_accepted; }
    GraphicsFilter selection() const { return m_selected; }
    i32 widthSelection() const { return widths[m_widthIndex]; }
};

} // namespace

// The options menu applies changes as the player makes them. DoModal
// writes the preferences when the window closes and sends any change
// to Quick Combat to the other players.
TSystemOptionsWindow::TSystemOptionsWindow()
    : CAdvPopup(159, 56, 481, 487,
                SAVEBACK | DROP_SHADOW),
      bPrefsChanged(false),
      m_adventureHelp(shownAdventureHelp()),
      m_languageChanged(false)
{
    quickCombatSave = gConfig.QuickCombat;
    Widgets.reserve(NWIDGETS);

    i32 i;
    bitmapBorder* backgroundBorder = new bitmapBorder(
        0, 0, 481, 487, BACKGROUND_ID, "SysOpBck.pcx", widget::BITMAP_BORDER);
    backgroundBorder->SetPlayerPaletteColors(gpGame->GetLocalPlayerGamePos());
    Widgets.push_back(backgroundBorder);

    // These two-frame buttons show frame 1 at rest and frame 0 when pressed.
    Widgets.push_back(new button(246, 298, 100, 48,
        TMainMenu::LOAD_GAME_ID, "soload.def", 1, 0, false, KEYCODE_L));
    Widgets.push_back(new button(357, 298, 100, 48,
        TMainMenu::SAVE_GAME_ID, "sosave.def", 1, 0, false, KEYCODE_S));
    Widgets.push_back(new button(246, 357, 100, 48,
        TMainMenu::RESTART_ID, "sorstrt.def", 1, 0, false, KEYCODE_R));
    Widgets.push_back(new button(357, 357, 100, 48,
        TMainMenu::MAIN_MENU_ID, "somain.def", 1, 0, false, KEYCODE_M));
    Widgets.push_back(new button(246, 415, 100, 48,
        TMainMenu::QUIT_ID, "soquit.def", 1, 0, false, KEYCODE_Q));
    Widgets.push_back(new button(357, 415, 100, 48,
        DIALOG_RETURN_OK, "soretrn.def", 1, 0, false, KEYCODE_ESCAPE));

    // Each volume control has ten separate clickable icons.
    for (i = 0; i < VOLUME_STEPS; i++) {
        Widgets.push_back(new iconWidget(
            29 + i * (VOLUME_STEP_WIDTH + 1), 359,
            VOLUME_STEP_WIDTH, VOLUME_STEP_HEIGHT,
            i + MUSIC_VOLUME_0_ID, "syslb.def"));
    }

    for (i = 0; i < VOLUME_STEPS; i++) {
        Widgets.push_back(new iconWidget(
            29 + i * (VOLUME_STEP_WIDTH + 1), 425,
            VOLUME_STEP_WIDTH, VOLUME_STEP_HEIGHT,
            i + EFFECTS_VOLUME_0_ID, "syslb.def"));
    }

    Widgets.push_back(new button(28, 77, 46, 32,
        HERO_SPEED_WALK_ID, "sysopb1.def"));
    Widgets.push_back(new button(76, 77, 46, 32,
        HERO_SPEED_CANTER_ID, "sysopb2.def"));
    Widgets.push_back(new button(124, 77, 46, 32,
        HERO_SPEED_GALLOP_ID, "sysopb3.def"));
    Widgets.push_back(new button(172, 77, 46, 32,
        HERO_SPEED_JUMP_ID, "sysopb4.def"));
    Widgets.push_back(new button(28, 144, 46, 32,
        AI_SPEED_CANTER_ID, "sysopb5.def"));
    Widgets.push_back(new button(76, 144, 46, 32,
        AI_SPEED_GALLOP_ID, "sysopb6.def"));
    Widgets.push_back(new button(124, 144, 46, 32,
        AI_SPEED_JUMP_ID, "sysopb7.def"));
    Widgets.push_back(new button(172, 144, 46, 32,
        AI_SPEED_NONE_ID, "sysopb8.def"));
    Widgets.push_back(new button(28, 210, 62, 32,
        WINDOW_SCROLL_SLOW, "sysopb9.def"));
    Widgets.push_back(new button(92, 210, 62, 32,
        WINDOW_SCROLL_MEDIUM, "sysob10.def"));
    Widgets.push_back(new button(156, 210, 62, 32,
        WINDOW_SCROLL_FAST, "sysob11.def"));
    Widgets.push_back(new button(28, 276, 94, 32,
        VIDEO_QUALITY_HIGH, "sysob12.def"));
    Widgets.push_back(new button(124, 276, 94, 32,
        VIDEO_QUALITY_LOW, "sysob13.def"));

    Widgets.push_back(new iconWidget(
        246, 55, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        SHOW_PATH_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 87, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        MOVE_REMINDER_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 119, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        QUICK_COMBAT_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 151, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        VIDEO_SUBTITLES_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 183, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        TOWN_OUTLINES_ID, "sysopchk.def"));
    Widgets.push_back(new iconWidget(
        246, 215, OPTION_CHECK_WIDTH, OPTION_CHECK_HEIGHT,
        ANIMATE_SPELLBOOK_ID, "sysopchk.def"));

    Widgets.push_back(label(
        26, 19, 432, 28, GENERAL_TEXT_SYSTEM_OPTIONS, "bigfont.fnt",
        font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        26, 56, 193, 20, GENERAL_TEXT_HERO_SPEED, "medfont.fnt",
        font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        26, 122, 193, 20, GENERAL_TEXT_ENEMY_SPEED, "medfont.fnt",
        font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        26, 188, 193, 20, GENERAL_TEXT_MAP_SCROLL_SPEED, "medfont.fnt",
        font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        26, 254, 193, 20, GENERAL_TEXT_VIDEO_QUALITY, "medfont.fnt",
        font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        26, 339, 193, 20, GENERAL_TEXT_MUSIC_VOLUME, "medfont.fnt",
        font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        26, 406, 193, 20, GENERAL_TEXT_EFFECTS_VOLUME, "medfont.fnt",
        font::HEADING, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));

    Widgets.push_back(label(
        282, 55, 182, 24, GENERAL_TEXT_SHOW_MOVE_PATH, "medfont.fnt",
        font::PRIMARY, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        282, 87, 182, 24, GENERAL_TEXT_SHOW_HERO_REMINDER, "medfont.fnt",
        font::PRIMARY, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        282, 119, 182, 24, GENERAL_TEXT_QUICK_COMBAT, "medfont.fnt",
        font::PRIMARY, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        282, 151, 182, 24, GENERAL_TEXT_VIDEO_SUBTITLES, "medfont.fnt",
        font::PRIMARY, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        282, 183, 182, 24, GENERAL_TEXT_TOWN_BUILDING_OUTLINES, "medfont.fnt",
        font::PRIMARY, font::VERT_CENTER_JUSTIFIED));
    Widgets.push_back(label(
        282, 215, 182, 24, GENERAL_TEXT_SPELL_BOOK_ANIMATION, "medfont.fnt",
        font::PRIMARY, font::VERT_CENTER_JUSTIFIED));

    // The port's language switch, below the check boxes: the name of the
    // selected language on a plain leather button, between the arrows of
    // the scenario's advanced options.
    //
    //   < [ English ] >
    //
    // The left arrow selects the previous language, the right arrow and
    // the button the next one.
    m_languageButton = NULL;
    if (language::Count() > 1) {
        m_languageButton = new textButton(
            301, 245, 108, 16, LANGUAGE_ID, "ovbutn3.def",
            language::Name(language::Current()), "smalfont.fnt",
            0, 1, false, 0, widget::BUTTON, font::PRIMARY);
        Widgets.push_back(m_languageButton);
        Widgets.push_back(new button(
            284, 241, 11, 24, PREVIOUS_LANGUAGE_ID, "adoplfa.def"));
        Widgets.push_back(new button(
            415, 241, 11, 24, NEXT_LANGUAGE_ID, "adoprta.def"));
    }

    m_graphicsButton = NULL;
    if (platform::graphicsSettingsAvailable()) {
        m_graphicsButton = new textButton(
            301, 274, 108, 16, GRAPHICS_ID, "ovbutn3.def", "", "smalfont.fnt",
            0, 1, false, 0, widget::BUTTON, font::PRIMARY);
        ShowGraphicsMode();
        Widgets.push_back(m_graphicsButton);
    }

    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
        else
            MemError();
    }

    // Show one icon in each row, at the selected volume.
    for (i = MUSIC_VOLUME_0_ID; i <= MUSIC_VOLUME_9_ID; ++i)
        GetWidget(i)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.musicOn);

    for (i = EFFECTS_VOLUME_0_ID; i <= EFFECTS_VOLUME_9_ID;
         ++i)
        GetWidget(i)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.soundOn);

    for (i = HERO_SPEED_WALK_ID; i <= HERO_SPEED_JUMP_ID; ++i)
        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
    GetWidget(gConfig.walkSpeed[1] + HERO_SPEED_BASE_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);

    for (i = AI_SPEED_CANTER_ID; i <= AI_SPEED_NONE_ID; ++i)
        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
    GetWidget(gConfig.walkSpeed[0]
            + AI_SPEED_BASE_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);

    GetWidget(SHOW_PATH_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.ShowRoute);

    if (!gpGame->is_tutorial) {
        GetWidget(MOVE_REMINDER_ID)->send_message(
            widget::WIDGET_SET_ICON_FRAME, gConfig.MoveReminder);
        GetWidget(QUICK_COMBAT_ID)->send_message(
            widget::WIDGET_SET_ICON_FRAME, gConfig.QuickCombat);
    } else {
        GetWidget(MOVE_REMINDER_ID)->send_message(
            widget::WIDGET_SET_ICON_FRAME, 0);
        GetWidget(MOVE_REMINDER_ID)->send_message(
            widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);
        GetWidget(MOVE_REMINDER_ID)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_ACTIVE);
        GetWidget(QUICK_COMBAT_ID)->send_message(
            widget::WIDGET_SET_ICON_FRAME, 0);
        GetWidget(QUICK_COMBAT_ID)->send_message(
            widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);
        GetWidget(QUICK_COMBAT_ID)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_ACTIVE);
    }

    GetWidget(VIDEO_SUBTITLES_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.VideoSubtitles);
    GetWidget(TOWN_OUTLINES_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.TownOutlines);
    GetWidget(ANIMATE_SPELLBOOK_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.AnimateSpellBook);

    for (i = WINDOW_SCROLL_SLOW; i <= WINDOW_SCROLL_FAST;
         ++i)
        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
    GetWidget(gConfig.WindowScrollSpeed
            + WINDOW_SCROLL_SLOW)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);

    for (i = VIDEO_QUALITY_LOW; i <= VIDEO_QUALITY_HIGH; ++i)
        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
    GetWidget(gConfig.PreferBink + VIDEO_QUALITY_LOW)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);

    UpdateSystemOptions(true);
}

// A text label of the window, kept to show another language.
textWidget* TSystemOptionsWindow::label(i32 x, i32 y, i32 width, i32 height,
                                        i32 text, const char* fontName,
                                        font::TColor color, u32 justify)
{
    textWidget* result = new textWidget(
        x, y, width, height, (*GameText)[text], fontName,
        color, NO_WIDGET_ID, justify);
    m_labels.push_back(std::make_pair(result, text));
    return result;
}

// The language switch has reloaded the pictures in place. Draw the
// adventure screen around the window again, with its status line in the
// new language, then give the labels their new text and draw the window.
void TSystemOptionsWindow::ShowLanguage()
{
    if (gpAdvManager && gpAdvManager->advWindow) {
        // The status line still has its text in the language before. A text
        // about something on the map returns when the pointer moves there.
        textWidget* rollover = gpAdvManager->advWindow->RolloverWidget;
        const char* help = m_adventureHelp >= 0
            ? gAdventureWindowHelp[m_adventureHelp].Rollover : "";
        if (rollover)
            rollover->SetText(help);
        // The adventure window sleeps while this window is open, and a
        // sleeping widget takes no message, not even to draw itself.
        gpAdvManager->advWindow->Sleep(false);
        gpAdvManager->RedrawAdvScreen(false);
        gpAdvManager->advWindow->Sleep(true);
        // The redraw paints the line's background over the text.
        if (rollover) {
            rollover->SetText(help);
            rollover->Draw();
        }
    }
    // The switch loaded the background again, in the file's own colors.
    GetWidget(BACKGROUND_ID)->send_message(widget::WIDGET_SET_PLAYER_PALETTE_COLORS,
                                           gpGame->GetLocalPlayerGamePos());
    for (std::vector<std::pair<textWidget*, i32> >::iterator it = m_labels.begin();
         it != m_labels.end(); ++it)
        it->first->SetText((*GameText)[it->second]);
    if (m_languageButton)
        m_languageButton->SetText(language::Name(language::Current()));
    ShowGraphicsMode();
    ReplaceBackground();
    DrawWindow(false);
    gpWindowManager->UpdateScreen();
}

void TSystemOptionsWindow::ShowGraphicsMode()
{
    if (!m_graphicsButton)
        return;
    char text[128];
    language::FormatText(text, language::Tr("graphics.menu_button"),
                         graphicsFilterName(platform::effectiveGraphicsFilter()));
    m_graphicsButton->SetText(text);
}

void TSystemOptionsWindow::ShowGraphicsOptions()
{
    const GraphicsFilter before = platform::graphicsFilter();
    const i32 widthBefore = platform::graphicsWidthSetting();
    const i32 outerReturn = gpWindowManager->dialogReturn;
    const auto wasInDialog = gbInDialog;
    GraphicsFilter selected = before;
    i32 widthSelected = widthBefore;
    bool accepted = false;
    // Let the nested modal restore its backdrop before changing presentation.
    {
        TGraphicsOptionsDialog graphics;
        graphics.DoModal(false);
        accepted = graphics.accepted();
        selected = graphics.selection();
        if (HOMM3_WIDE_SCREEN)
            widthSelected = graphics.widthSelection();
    }
    gbInDialog = wasInDialog;
    gpWindowManager->dialogReturn = outerReturn;
    if (accepted && (selected != before || selected != platform::effectiveGraphicsFilter())) {
        if (!platform::setGraphicsFilter(selected)) {
            NormalDialog(language::Tr("graphics.change_failed"), NORMAL_DIALOG_DEFAULT);
        } else if (platform::effectiveGraphicsFilter() != selected) {
            char text[256];
            language::FormatText(text, language::Tr("graphics.fallback"),
                                 graphicsFilterName(platform::effectiveGraphicsFilter()));
            NormalDialog(text, NORMAL_DIALOG_DEFAULT);
        }
        // NormalDialog has its own return value; it must not close this one.
        gbInDialog = wasInDialog;
        gpWindowManager->dialogReturn = outerReturn;
    }
    // The existing safe FitScreen path applies the new size only after the
    // system options and any other modal window leave the adventure map.
    if (accepted && widthSelected != widthBefore) {
        if (!platform::setGraphicsWidthSetting(widthSelected))
            NormalDialog(language::Tr("graphics.width.change_failed"), NORMAL_DIALOG_DEFAULT);
        gbInDialog = wasInDialog;
        gpWindowManager->dialogReturn = outerReturn;
    }
    ShowGraphicsMode();
    DrawWindow(true);
}

TSystemOptionsWindow::~TSystemOptionsWindow()
{
    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        delete *it;
    }
}

// The first six Help.txt entries describe the command buttons.
i32 TSystemOptionsWindow::convertID2HelpID(i32 id) const
{
    if (id < 0)
        return -1;
    if (id >= MUSIC_VOLUME_0_ID && id <= ANIMATE_SPELLBOOK_ID)
        return id - 195;

    i32 helpID;
    switch (id) {
    case TMainMenu::MAIN_MENU_ID: helpID = 0; break;
    case TMainMenu::LOAD_GAME_ID: helpID = 1; break;
    case TMainMenu::SAVE_GAME_ID: helpID = 2; break;
    case TMainMenu::RESTART_ID: helpID = 3; break;
    case TMainMenu::QUIT_ID: helpID = 4; break;
    case DIALOG_RETURN_OK: helpID = 5; break;
    default: helpID = -1; break;
    }
    return helpID;
}

void TSystemOptionsWindow::DoModal()
{
    bPrefsChanged = false;
    heroWindow::DoModal(false);

    if (bPrefsChanged) {
        if (gbRemoteOn
                && gConfig.QuickCombat != quickCombatSave) {
            gpGame->GetLocalPlayer()->quickCombat =
                gConfig.QuickCombat;
            CCombatTypeMsg combatType(gConfig.QuickCombat);
            TransmitRemoteData(&combatType, NET_MESSAGE_RECIPIENT_ALL, false, true);
        }
        WritePrefs();
    }
}

// The local prefsChanged requests an immediate redraw. bPrefsChanged
// remembers that something changed during the entire dialog.
i32 TSystemOptionsWindow::WindowHandler(message& msg)
{
    i32 result = CAdvPopup::WindowHandler(msg);
    if (result)
        return result;

    i32 i;
    i32 save;
    bool exitFlag = false;
    PollSound();

    if (msg.qualifier & MESSAGE_MODIFIER_RIGHT)
    {
        if (msg.codeX == widget::WIDGET_SELECT ||
            msg.codeX == widget::WIDGET_RIGHT_SELECT)
        {
            i32 helpID = convertID2HelpID(msg.codeY);
            if (helpID >= 0)
                NormalDialog(gSystemOptionsHelp[helpID].RightClick, NORMAL_DIALOG_POPUP);
        }
    }
    else if (msg.id == MESSAGE_KEY_DOWN)
    {
    }
    else if (msg.id == MESSAGE_WIDGET)
    {
        switch (msg.codeX)
        {
        case widget::WIDGET_SELECT:
        {
            i32 id = findWidget(msg.mouseX, msg.mouseY);
            if (id >= SHOW_PATH_ID && id <= ANIMATE_SPELLBOOK_ID &&
                button::click_sample)
            {
                button::click_sample->memSample.memVolume = BUTTON_CLICK_VOLUME;
                button::click_sample->memSample.memLooping = MILES_PLAY_ONCE;
                button::click_sample->memSample.memCindex = SOUND_CHANNEL_EFFECTS;
                gpSoundManager->MemorySample(button::click_sample);
            }
            break;
        }
        case widget::WIDGET_DESELECT:
        {
            if (msg.codeY == TMainMenu::LOAD_GAME_ID
                || msg.codeY == TMainMenu::MAIN_MENU_ID
                || msg.codeY == TMainMenu::QUIT_ID)
            {
                NormalDialog((*GameText)[GENERAL_TEXT_UNSAVED_GAME_COMMAND_CONFIRM],
                             NORMAL_DIALOG_YESNO);
                if (gpWindowManager->dialogReturn == DIALOG_RETURN_ACCEPT)
                    exitFlag = true;
            }
            else if (msg.codeY == TMainMenu::SAVE_GAME_ID
                     || msg.codeY == TMainMenu::RESTART_ID
                     || msg.codeY == DIALOG_RETURN_OK)
                exitFlag = true;

            else if (msg.codeY == GRAPHICS_ID && m_graphicsButton)
                ShowGraphicsOptions();

            else if (msg.codeY == LANGUAGE_ID
                     || msg.codeY == PREVIOUS_LANGUAGE_ID
                     || msg.codeY == NEXT_LANGUAGE_ID)
            {
                i32 step = msg.codeY == PREVIOUS_LANGUAGE_ID
                    ? language::Count() - 1 : 1;
                if (language::Select((language::Current() + step) % language::Count()))
                {
                    m_languageChanged = true;
                    ShowLanguage();
                }
            }

            else
            {
                bool prefsChanged = false;
                switch (msg.codeY)
                {
                case VIDEO_QUALITY_LOW:
                case VIDEO_QUALITY_HIGH:
                {
                    gConfig.PreferBink = msg.codeY - VIDEO_QUALITY_LOW;
                    for (i = VIDEO_QUALITY_LOW; i <= VIDEO_QUALITY_HIGH; ++i)
                        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
                                                  widget::WIDGET_DIMMED);
                    GetWidget(gConfig.PreferBink + VIDEO_QUALITY_LOW)
                        ->send_message(widget::WIDGET_SET_STATUS,
                                      widget::WIDGET_DIMMED);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                }

                case WINDOW_SCROLL_SLOW:
                case WINDOW_SCROLL_MEDIUM:
                case WINDOW_SCROLL_FAST:
                {
                    gConfig.WindowScrollSpeed = msg.codeY - WINDOW_SCROLL_SLOW;
                    for (i = WINDOW_SCROLL_SLOW; i <= WINDOW_SCROLL_FAST; ++i)
                        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
                                                  widget::WIDGET_DIMMED);
                    GetWidget(gConfig.WindowScrollSpeed +
                              WINDOW_SCROLL_SLOW)
                        ->send_message(widget::WIDGET_SET_STATUS,
                                      widget::WIDGET_DIMMED);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                }

                case HERO_SPEED_WALK_ID:
                case HERO_SPEED_CANTER_ID:
                case HERO_SPEED_GALLOP_ID:
                case HERO_SPEED_JUMP_ID:
                {
                    gConfig.walkSpeed[1] = msg.codeY - HERO_SPEED_BASE_ID;
                    for (i = HERO_SPEED_WALK_ID; i <= HERO_SPEED_JUMP_ID; ++i)
                        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
                                                  widget::WIDGET_DIMMED);
                    GetWidget(gConfig.walkSpeed[1]
                              + HERO_SPEED_BASE_ID)
                        ->send_message(widget::WIDGET_SET_STATUS,
                                      widget::WIDGET_DIMMED);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                }

                case AI_SPEED_CANTER_ID:
                case AI_SPEED_GALLOP_ID:
                case AI_SPEED_JUMP_ID:
                case AI_SPEED_NONE_ID:
                {
                    gConfig.walkSpeed[0] = msg.codeY - AI_SPEED_BASE_ID;
                    if (gConfig.walkSpeed[0] != AI_SPEED_BLACKOUT_VALUE)
                        gConfig.BlackoutComputer = 0;
                    else
                        gConfig.BlackoutComputer = 1;
                    for (i = AI_SPEED_CANTER_ID; i <= AI_SPEED_NONE_ID; ++i)
                        GetWidget(i)->send_message(widget::WIDGET_CLEAR_STATUS,
                                                  widget::WIDGET_DIMMED);
                    GetWidget(gConfig.walkSpeed[0] +
                              AI_SPEED_BASE_ID)
                        ->send_message(widget::WIDGET_SET_STATUS,
                                      widget::WIDGET_DIMMED);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                }

                case MUSIC_VOLUME_0_ID:
                case MUSIC_VOLUME_1_ID:
                case MUSIC_VOLUME_2_ID:
                case MUSIC_VOLUME_3_ID:
                case MUSIC_VOLUME_4_ID:
                case MUSIC_VOLUME_5_ID:
                case MUSIC_VOLUME_6_ID:
                case MUSIC_VOLUME_7_ID:
                case MUSIC_VOLUME_8_ID:
                case MUSIC_VOLUME_9_ID:
                {
                    if (!gConfig.musicOn && !gpSoundManager->ds)
                    {
                        NormalDialog(
                            (*GameText)[GENERAL_TEXT_SYSTEM_OPTIONS_AUDIO_UNAVAILABLE],
                            NORMAL_DIALOG_DEFAULT);
                        break;
                    }
                    gConfig.musicOn = msg.codeY - MUSIC_VOLUME_0_ID;
                    for (i = MUSIC_VOLUME_0_ID; i <= MUSIC_VOLUME_9_ID; ++i)
                        GetWidget(i)->send_message(
                            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
                    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)
                        ->send_message(
                            widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
                    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME, gConfig.musicOn);
                    save = gpSoundManager->m_playSounds;
                    gpSoundManager->m_playSounds = 1;
                    gpSoundManager->AdjustMusicVolumes();
                    gpSoundManager->m_playSounds = save;
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                }

                case EFFECTS_VOLUME_0_ID:
                case EFFECTS_VOLUME_1_ID:
                case EFFECTS_VOLUME_2_ID:
                case EFFECTS_VOLUME_3_ID:
                case EFFECTS_VOLUME_4_ID:
                case EFFECTS_VOLUME_5_ID:
                case EFFECTS_VOLUME_6_ID:
                case EFFECTS_VOLUME_7_ID:
                case EFFECTS_VOLUME_8_ID:
                case EFFECTS_VOLUME_9_ID:
                {
                    if (!gConfig.soundOn && !gpSoundManager->ds)
                    {
                        NormalDialog(
                            (*GameText)[GENERAL_TEXT_SYSTEM_OPTIONS_AUDIO_UNAVAILABLE],
                            NORMAL_DIALOG_DEFAULT);
                        break;
                    }
                    gConfig.soundOn = msg.codeY - EFFECTS_VOLUME_0_ID;
                    gConfig.lastSoundVolume = gConfig.soundOn;
                    for (i = EFFECTS_VOLUME_0_ID; i <= EFFECTS_VOLUME_9_ID; ++i)
                        GetWidget(i)->send_message(
                            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
                    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)
                        ->send_message(
                            widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
                    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME, gConfig.soundOn);
                    save = gpSoundManager->m_playSounds;
                    gpSoundManager->m_playSounds = 1;
                    gpSoundManager->AdjustSoundVolumes();
                    gpSoundManager->m_playSounds = save;
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                }

                case SHOW_PATH_ID:
                    gConfig.ShowRoute ^= 1;
                    GetWidget(SHOW_PATH_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME,
                                      gConfig.ShowRoute);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                case MOVE_REMINDER_ID:
                    gConfig.MoveReminder ^= 1;
                    GetWidget(MOVE_REMINDER_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME,
                                      gConfig.MoveReminder);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                case QUICK_COMBAT_ID:
                    gConfig.QuickCombat ^= 1;
                    GetWidget(QUICK_COMBAT_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME,
                                      gConfig.QuickCombat);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                case TOWN_OUTLINES_ID:
                    gConfig.TownOutlines ^= 1;
                    GetWidget(TOWN_OUTLINES_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME,
                                      gConfig.TownOutlines);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                case VIDEO_SUBTITLES_ID:
                    gConfig.VideoSubtitles ^= 1;
                    GetWidget(VIDEO_SUBTITLES_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME,
                                      gConfig.VideoSubtitles);
                    prefsChanged = true;
                    bPrefsChanged = true;
                    break;
                case ANIMATE_SPELLBOOK_ID:
                    gConfig.AnimateSpellBook ^= 1;
                    GetWidget(ANIMATE_SPELLBOOK_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME,
                                      gConfig.AnimateSpellBook);
                    prefsChanged = true;
                    bPrefsChanged = true;
                }

                if (prefsChanged)
                {
                    UpdateSystemOptions(false);
                }
            }
            break;
        }
        }
    }
    if (exitFlag)
    {
        msg.id = MESSAGE_WIDGET;
        gpWindowManager->dialogReturn = msg.codeY;
        msg.codeY = widget::WIDGET_END_DIALOG;
        msg.codeX = widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }
    return MESSAGE_DISPATCH_CONSUME;
}

void TSystemOptionsWindow::UpdateSystemOptions(bool bFirstUpdate)
{
    message msg;
    msg.id = MESSAGE_WIDGET;
    if (bFirstUpdate && gbRemoteOn) {
        GetWidget(TMainMenu::RESTART_ID)->enable(false);
        // The first broadcast still addresses widget zero. This window
        // has no such widget. The next two broadcasts target Load Game.
        msg.codeX = widget::WIDGET_CLEAR_STATUS;
        msg.extra = widget::WIDGET_ACTIVE;
        BroadcastMessage(msg);
        msg.codeY = TMainMenu::LOAD_GAME_ID;
        msg.codeX = widget::WIDGET_SET_STATUS;
        msg.extra = widget::WIDGET_DIMMED_NODRAW;
        BroadcastMessage(msg);
        msg.codeX = widget::WIDGET_CLEAR_STATUS;
        msg.extra = widget::WIDGET_ACTIVE;
        BroadcastMessage(msg);
    }
    if (!bFirstUpdate)
        DrawWindow(true);
}
