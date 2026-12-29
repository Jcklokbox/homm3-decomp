#include "systemoptionswindow.h"

#include <string.h>

#include "adventuremapwindow.h"
#include "advmgr.h"
#include "border.h"
#include "bitmap16.h"
#include "bitmap816.h"
#include "button.h"
#include "cmbtmgr.h"
#include "dialogbox.h"
#include "exec.h"
#include "game.h"
#include "graphicsoptions.h"
#include "iconwdgt.h"
#include "kb.h"
#include "language.h"
#include "mainmenu.h"
#include "message.h"
#include "misc.h"
#include "prefs.h"
#include "remote.h"
#include "resourcemanager.h"
#include "netmsg.h"
#include "sample.h"
#include "soundmgr.h"
#include "terrain.h"
#include "text.h"
#include "textresource.h"
#include "textwdgt.h"
#include "widget.h"
#include "winmgr.h"
#include "wingraph.h"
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

// Reuse the actual dialog leather at runtime. Repeating/cropping its native
// bitmap keeps the texture scale constant in both the 97-pixel options and
// the 400-pixel group headings. No additional artwork belongs to the mod.
static void drawOptionLeather(Bitmap816* leather, Bitmap16Bit* screen,
                              i32 dx, i32 dy, i32 sx, i32 sy, i32 w, i32 h)
{
    const bool drawn = leather && graphicsoptions::forEachLeatherTile(
        {dx, dy, w, h}, sx, sy, leather->GetWidth(), leather->GetHeight(),
        [&](graphicsoptions::Rect source, graphicsoptions::Rect destination) {
            leather->Draw(source.x, source.y, source.width, source.height,
                          screen, destination.x, destination.y, false);
        });
    if (!drawn)
        screen->FillRect(dx, dy, w, h, static_cast<u16>(RGBto16(72, 49, 31)));
}

// A plain leather control with the native button's input/click sound and
// font resources. Its skin is drawn into the exact same rectangle as its hit
// area, rather than stretching or clipping a scenario-specific DEF sprite.
// Persistent choice, hover, keyboard focus and native pressed state are
// independent, so a selected option remains clickable and focusable.
class TLeatherButton : public button {
    std::string m_caption;
    font* m_font;
    font* m_small;
    Bitmap816* m_leather;
    bool m_chosen = false;
    bool m_hovered = false;
    bool m_focused = false;

public:
    TLeatherButton(graphicsoptions::Rect rect, i32 id, const char* caption)
        : button(), m_caption(caption), m_font(ResourceManager::GetFont("medfont.fnt")),
          m_small(ResourceManager::GetFont("smalfont.fnt")),
          m_leather(ResourceManager::GetBitmap816("diboxbck.pcx"))
    {
        // The base button supplies mouse tracking, pressed/released messages,
        // hotkeys and audio. No sprite is needed by our overridden Draw.
        widget::initialize(rect.x, rect.y, rect.width, rect.height, id, widget::BUTTON);
    }

    ~TLeatherButton() override
    {
        ResourceManager::Dispose(m_font);
        ResourceManager::Dispose(m_small);
        ResourceManager::Dispose(m_leather);
    }

    void SetCaption(const char* caption) { m_caption = caption; }

    bool SetVisual(bool chosen, bool hovered, bool focused)
    {
        const bool changed = chosen != m_chosen || hovered != m_hovered || focused != m_focused;
        m_chosen = chosen;
        m_hovered = hovered;
        m_focused = focused;
        return changed;
    }

    bool ContainsScreen(i32 sx, i32 sy) const
    {
        return graphicsoptions::Rect{x, y, width, height}.contains(sx - parentWindow->x, sy - parentWindow->y);
    }

    i32 GetRealWidth() const override { return width; }
    i32 GetRealHeight() const override { return height; }

    i32 Main(message& msg) override
    {
        // Generic icon/palette commands belong to sprite-backed buttons;
        // this control has no sprite on which to perform those operations.
        if (msg.id == MESSAGE_WIDGET && msg.codeY == id) {
            switch (msg.codeX) {
            case WIDGET_SET_TEXT:
                SetCaption(reinterpret_cast<const char*>(msg.extra));
                return MESSAGE_DISPATCH_CONSUME;
            case WIDGET_SET_PALETTE:
            case WIDGET_SET_ICON_NAME:
            case WIDGET_SET_PLAYER_PALETTE_COLORS:
                return MESSAGE_DISPATCH_CONSUME;
            }
        }
        return button::Main(msg);
    }

    void Draw() const override
    {
        if (!(status & WIDGET_DRAWN))
            return;
        Bitmap16Bit* screen = gpWindowManager->screenBitmap;
        const i32 dx = parentWindow->x + x;
        const i32 dy = parentWindow->y + y;
        const bool pressed = (status & WIDGET_SELECTED) != 0;
        const bool disabled = (status & (WIDGET_DISABLED | WIDGET_DIMMED)) != 0;
        const auto rgb = [](i32 r, i32 g, i32 b) { return static_cast<u16>(RGBto16(r, g, b)); };
        const u16 edge = rgb(30, 20, 13);
        const u16 highlight = rgb(143, 109, 73);
        const u16 selectedEdge = rgb(241, 216, 166);
        screen->FillRect(dx, dy, width, height, edge);
        drawOptionLeather(m_leather, screen, dx + 1, dy + 1, x + 1, y + 1, width - 2, height - 2);
        if (!m_chosen || pressed || disabled)
            screen->Darken(dx + 1, dy + 1, width - 2, height - 2);
        if ((!m_chosen && pressed) || disabled)
            screen->Darken(dx + 1, dy + 1, width - 2, height - 2);
        if (m_chosen && !disabled) {
            screen->FrameRect(dx, dy, width, height, selectedEdge);
            screen->FrameRect(dx + 1, dy + 1, width - 2, height - 2, selectedEdge);
        } else {
            screen->FillRect(dx + 1, dy + 1, width - 2, 1, highlight);
            screen->FillRect(dx + 1, dy + 1, 1, height - 2, highlight);
            if ((m_focused || m_hovered) && !disabled)
                screen->FrameRect(dx + 2, dy + 2, width - 4, height - 4, highlight);
        }
        if (m_focused && m_chosen && !disabled)
            screen->FrameRect(dx + 3, dy + 3, width - 6, height - 6, highlight);
        const graphicsoptions::Rect caption = graphicsoptions::captionRect({dx, dy, width, height}, pressed);
        font* captionFont = m_font->LongestLineWidth(m_caption.c_str()) <= caption.width
                         && m_font->fs.height <= caption.height ? m_font : m_small;
        const font::TColor color = disabled ? font::PRIMARY_DIM
                                : m_chosen ? font::HEADING
                                : m_hovered ? font::PRIMARY_HIGHLIGHT : font::PRIMARY;
        captionFont->DrawBoundedString(m_caption.c_str(), screen,
            caption.x, caption.y, caption.width, caption.height, color,
            font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    }
};

namespace {

using platform::GraphicsFilter;
using namespace graphicsoptions;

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

const char* graphicsFilterHint(GraphicsFilter filter)
{
    switch (filter) {
    case GraphicsFilter::Fsr: return language::Tr("graphics.hint.fsr");
    case GraphicsFilter::PixelArt: return language::Tr("graphics.hint.pixel_art");
    case GraphicsFilter::Linear: return language::Tr("graphics.hint.linear");
    case GraphicsFilter::Nearest: return language::Tr("graphics.hint.nearest");
    }
    return language::Tr("graphics.hint.nearest");
}

const char* movieQualityCaption()
{
    if (!platform::graphicsSettingsAvailable())
        return (*GameText)[GENERAL_TEXT_VIDEO_QUALITY];
    const char* translated = language::Tr("graphics.movie_quality");
    // Existing official language packs cannot contain the new port label.
    // Keep their original localized movie-video label instead of switching
    // one unrelated line in the old System Options to English.
    if (language::Current() != 0 && strcmp(translated, language::English("graphics.movie_quality")) == 0)
        return (*GameText)[GENERAL_TEXT_VIDEO_QUALITY];
    return translated;
}

class TLeatherHeading : public textWidget {
    Bitmap816* m_leather;
public:
    TLeatherHeading(Rect rect, const char* caption, const char* fontName)
        : textWidget(rect.x, rect.y, rect.width, rect.height, caption, fontName,
                     font::HEADING, NO_WIDGET_ID, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED),
          m_leather(ResourceManager::GetBitmap816("diboxbck.pcx"))
    {
        status &= ~WIDGET_ACTIVE;
    }

    ~TLeatherHeading() override { ResourceManager::Dispose(m_leather); }

    void Draw() const override
    {
        if (!(status & WIDGET_DRAWN))
            return;
        Bitmap16Bit* screen = gpWindowManager->screenBitmap;
        const i32 dx = parentWindow->x + x;
        const i32 dy = parentWindow->y + y;
        drawOptionLeather(m_leather, screen, dx, dy, x, y, width, height);
        screen->Darken(dx, dy, width, height);
        screen->FrameRect(dx, dy, width, height, static_cast<u16>(RGBto16(132, 101, 71)));
        textWidget::Draw();
    }
};

// The two rows share exactly one layout and button primitive. The resolution
// is staged, while the filter previews through the backend's reversible
// transaction; every exit (including timeout/network abort) rolls back
// unless the player expressly accepts it.
class TGraphicsOptionsDialog : public TDialogBox {
    static constexpr i32 choices = optionCount;
    platform::GraphicsFilterPreview& m_preview;
    Selection m_state;
    TLeatherButton* m_widthOptions[choices] = {};
    TLeatherButton* m_filterOptions[choices] = {};
    textWidget* m_widthHint = nullptr;
    textWidget* m_filterHint = nullptr;
    i32 m_hovered = -1;
    bool m_keyboardFocus = false;
    bool m_accepted = false;
    bool m_previewFailed = false;

    void add(widget* item)
    {
        Widgets.push_back(item);
        AddWidget(item, APPEND_PRIORITY);
    }

    textWidget* addHint(Rect rect, const char* text)
    {
        textWidget* item = new textWidget(rect.x, rect.y, rect.width, rect.height, text,
            "smalfont.fnt", font::PRIMARY, NO_WIDGET_ID,
            font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
        item->status &= ~widget::WIDGET_ACTIVE;
        add(item);
        return item;
    }

    void updateHints()
    {
        char description[256];
        if (HOMM3_WIDE_SCREEN) {
            if (m_state.widthIndex == 0) {
                // Auto may choose a different source when the options close.
                // While a fixed width is active, report the real current
                // source explicitly rather than guessing Auto's future size.
                const char* text = platform::graphicsWidthSetting() == 0
                    ? language::Tr("graphics.width.auto_hint")
                    : language::Tr("graphics.width.auto_current_hint");
                language::FormatText(description, text, canvasWidth(), SCREEN_HEIGHT);
            } else {
                language::FormatText(description, language::Tr("graphics.width.selected_hint"),
                                     widthChoices[m_state.widthIndex], SCREEN_HEIGHT);
            }
            m_widthHint->SetText(description);
        } else {
            m_widthHint->SetText(language::Tr("graphics.width.fixed"));
        }
        const auto selected = static_cast<GraphicsFilter>(m_state.filterIndex);
        if (!m_preview.active() || m_previewFailed) {
            m_filterHint->SetText(language::Tr("graphics.preview_failed"));
        } else if (platform::effectiveGraphicsFilter() != selected) {
            language::FormatText(description, language::Tr("graphics.current_fallback"),
                                 graphicsFilterName(platform::effectiveGraphicsFilter()),
                                 graphicsFilterName(selected));
            m_filterHint->SetText(description);
        } else {
            m_filterHint->SetText(graphicsFilterHint(selected));
        }
    }

    bool refreshSelection()
    {
        bool changed = false;
        for (i32 index = 0; index < choices; ++index) {
            changed |= m_widthOptions[index]->SetVisual(m_state.selected(true, index),
                m_hovered == optionId(true, index), m_keyboardFocus && m_state.focused(true, index));
            changed |= m_filterOptions[index]->SetVisual(m_state.selected(false, index),
                m_hovered == optionId(false, index), m_keyboardFocus && m_state.focused(false, index));
        }
        return changed;
    }

    void choose(bool widthRow, i32 index)
    {
        if (index < 0 || index >= choices || (widthRow && !HOMM3_WIDE_SCREEN))
            return;
        if (widthRow) {
            m_state.activate(true, index);
        } else if (m_preview.active()) {
            m_previewFailed = !m_preview.preview(static_cast<GraphicsFilter>(index));
            if (!m_previewFailed)
                m_state.activate(false, index);
        }
        refreshSelection();
        updateHints();
        DrawWindow(true);
    }

    i32 finish(message& msg, bool accepted)
    {
        m_accepted = accepted;
        gpWindowManager->dialogReturn = accepted ? DIALOG_RETURN_OK : DIALOG_RETURN_CANCEL;
        msg.id = MESSAGE_WIDGET;
        msg.codeX = msg.codeY = widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }

    void addNativeButton(Rect rect, i32 id, const char* image, i32 hotkey)
    {
        // initialize, rather than button's image constructor, preserves this
        // dialog's positions even when a language has other button placements.
        button* action = new button();
        action->initialize(rect.x, rect.y, rect.width, rect.height, id, image,
                           button::eButtonNormal, button::eButtonSelected,
                           false, hotkey, widget::BUTTON);
        add(action);
    }

public:
    explicit TGraphicsOptionsDialog(platform::GraphicsFilterPreview& preview)
        : TDialogBox((SCREEN_WIDTH - dialogWidth) / 2, (SCREEN_HEIGHT - dialogHeight) / 2,
                     dialogWidth, dialogHeight, SAVEBACK | DROP_SHADOW), m_preview(preview)
    {
        // Like the normal dialog, color the frame for the local player.
        if (gpGame->GetLocalPlayer()) {
            for (i32 id = beginID; id <= endID; ++id)
                BroadcastMessage(MESSAGE_WIDGET, widget::WIDGET_SET_PLAYER_PALETTE_COLORS,
                                 id, gpGame->GetLocalPlayerGamePos());
        }
        m_state.filterIndex = static_cast<i32>(platform::graphicsFilter());
        m_state.widthIndex = HOMM3_WIDE_SCREEN ? 0 : 1;
        if (HOMM3_WIDE_SCREEN) {
            const i32 currentWidth = platform::graphicsWidthSetting();
            for (i32 index = 0; index < choices; ++index)
                if (currentWidth == widthChoices[index])
                    m_state.widthIndex = index;
        }
        m_state.focusWidth = HOMM3_WIDE_SCREEN;
        m_state.focusIndex = m_state.focusWidth ? m_state.widthIndex : m_state.filterIndex;

        add(new TLeatherHeading(title, language::Tr("graphics.title"), "bigfont.fnt"));
        add(new TLeatherHeading(widthHeader, language::Tr("graphics.width.title"), "medfont.fnt"));
        for (i32 index = 0; index < choices; ++index) {
            char label[64];
            const char* caption = language::Tr("graphics.width.auto");
            if (widthChoices[index]) {
                language::FormatText(label, language::Tr("graphics.width.dimensions"),
                                     widthChoices[index], SCREEN_HEIGHT);
                caption = label;
            }
            m_widthOptions[index] = new TLeatherButton(optionRect(true, index), optionId(true, index), caption);
            add(m_widthOptions[index]);
            if (!HOMM3_WIDE_SCREEN)
                m_widthOptions[index]->enable(false);
        }
        m_widthHint = addHint(widthHint, "");

        add(new TLeatherHeading(filterHeader, language::Tr("graphics.scaling.title"), "medfont.fnt"));
        for (i32 index = 0; index < choices; ++index) {
            m_filterOptions[index] = new TLeatherButton(optionRect(false, index), optionId(false, index),
                graphicsFilterName(static_cast<GraphicsFilter>(index)));
            add(m_filterOptions[index]);
            if (!m_preview.active())
                m_filterOptions[index]->enable(false);
        }
        m_filterHint = addHint(filterHint, "");
        refreshSelection();
        updateHints();
        addNativeButton(ok, DIALOG_RETURN_OK, "iOkay.def", KEYCODE_ENTER);
        addNativeButton(cancel, DIALOG_RETURN_CANCEL, "iCancel.def", KEYCODE_ESCAPE);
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
        if (msg.id == MESSAGE_MOUSE_MOVE) {
            i32 hovered = -1;
            for (i32 index = 0; index < choices; ++index) {
                if (m_widthOptions[index]->ContainsScreen(msg.mouseX, msg.mouseY))
                    hovered = firstWidth + index;
                if (m_filterOptions[index]->ContainsScreen(msg.mouseX, msg.mouseY))
                    hovered = firstFilter + index;
            }
            if (hovered != m_hovered || m_keyboardFocus) {
                m_hovered = hovered;
                m_keyboardFocus = false;
                if (refreshSelection())
                    DrawWindow(true);
            }
        } else if (msg.id == MESSAGE_KEY_DOWN) {
            i32 dx = 0, dy = 0;
            switch (msg.codeX) {
            case KEYCODE_LEFT: dx = -1; break;
            case KEYCODE_RIGHT: dx = 1; break;
            case KEYCODE_UP: dy = -1; break;
            case KEYCODE_DOWN: dy = 1; break;
            case KEYCODE_SPACE:
                m_keyboardFocus = true;
                choose(m_state.focusWidth, m_state.focusIndex);
                break;
            }
            if (dx || dy) {
                m_keyboardFocus = true;
                m_state.moveFocus(dx, dy, HOMM3_WIDE_SCREEN);
                if (refreshSelection())
                    DrawWindow(true);
            }
        } else if (msg.id == MESSAGE_WIDGET && msg.codeX == widget::WIDGET_DESELECT) {
            if (msg.codeY == DIALOG_RETURN_OK || msg.codeY == DIALOG_RETURN_CANCEL)
                return finish(msg, msg.codeY == DIALOG_RETURN_OK);
            m_keyboardFocus = false;
            if (msg.codeY >= firstFilter && msg.codeY < firstFilter + choices)
                choose(false, msg.codeY - firstFilter);
            else if (msg.codeY >= firstWidth && msg.codeY < firstWidth + choices)
                choose(true, msg.codeY - firstWidth);
        }
        return MESSAGE_DISPATCH_CONSUME;
    }

    bool accepted() const { return m_accepted; }
    i32 widthSelection() const { return widthChoices[m_state.widthIndex]; }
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
    m_movieQualityLabel = new textWidget(26, 254, 193, 20, movieQualityCaption(), "medfont.fnt",
        font::HEADING, NO_WIDGET_ID, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    m_movieQualityLabel->status &= ~widget::WIDGET_ACTIVE;
    Widgets.push_back(m_movieQualityLabel);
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
        m_graphicsButton = new TLeatherButton(graphicsoptions::mainButton, GRAPHICS_ID,
                                               language::Tr("graphics.menu_button"));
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
    m_movieQualityLabel->SetText(movieQualityCaption());
    if (m_graphicsButton)
        m_graphicsButton->SetCaption(language::Tr("graphics.menu_button"));
    ReplaceBackground();
    DrawWindow(false);
    gpWindowManager->UpdateScreen();
}

void TSystemOptionsWindow::ShowGraphicsOptions()
{
    const i32 widthBefore = platform::graphicsWidthSetting();
    const i32 outerReturn = gpWindowManager->dialogReturn;
    const auto wasInDialog = gbInDialog;
    i32 widthSelected = widthBefore;
    bool accepted = false;
    platform::GraphicsFilterPreview preview;
    {
        TGraphicsOptionsDialog graphics(preview);
        graphics.DoModal(false);
        accepted = graphics.accepted();
        if (HOMM3_WIDE_SCREEN)
            widthSelected = graphics.widthSelection();
    }
    gbInDialog = wasInDialog;
    gpWindowManager->dialogReturn = outerReturn;
    // The dialog's saved background is restored before commit/cancel. Even
    // exceptions and network expiry automatically cancel the preview.
    if (preview.active()) {
        if (accepted) {
            if (!preview.commit()) {
                // A failed transaction normally restores itself. If the
                // renderer was temporarily busy, also attempt explicit
                // rollback before applying any deferred width preference.
                if (preview.active())
                    preview.cancel();
                NormalDialog(language::Tr("graphics.change_failed"), NORMAL_DIALOG_DEFAULT);
            }
        } else if (!preview.cancel()) {
            NormalDialog(language::Tr("graphics.restore_failed"), NORMAL_DIALOG_DEFAULT);
        }
        gbInDialog = wasInDialog;
        gpWindowManager->dialogReturn = outerReturn;
    }
    // Width is still only a preference while modal windows cover the map.
    if (graphicsoptions::shouldCommitWidth(accepted, widthBefore, widthSelected)) {
        if (!platform::setGraphicsWidthSetting(widthSelected))
            NormalDialog(language::Tr("graphics.width.change_failed"), NORMAL_DIALOG_DEFAULT);
        gbInDialog = wasInDialog;
        gpWindowManager->dialogReturn = outerReturn;
    }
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
    if (m_graphicsButton && msg.id == MESSAGE_MOUSE_MOVE
        && m_graphicsButton->SetVisual(false, m_graphicsButton->ContainsScreen(msg.mouseX, msg.mouseY), false)) {
        m_graphicsButton->Draw();
        gpWindowManager->UpdateScreen(x + m_graphicsButton->x, y + m_graphicsButton->y,
                                       m_graphicsButton->width, m_graphicsButton->height);
    }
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
