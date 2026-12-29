#include "combatoptionswindow.h"

#include "border.h"
#include "battlescenarioexit.h"
#include "mainmenu.h"
#include "button.h"
#include "cmbtmgr.h"
#include "combatoptionslayout.h"
#include "combatwindow.h"
#include "systemoptionswindow.h"
#include "language.h"
#include "Platform/Window.h"
#include "iconwdgt.h"
#include "kb.h"
#include "misc.h"
#include "mousemgr.h"
#include "prefs.h"
#include "resourcemanager.h"
#include "sample.h"
#include "soundmgr.h"
#include "terrain.h"
#include "textresource.h"
#include "textwdgt.h"
#include "widget.h"
#include "winmgr.h"

// The callback uses this pointer only while the dialog is open.
static TCombatOptionsWindow* g_combatOptionsScreen;

namespace {
namespace layout = combatoptionslayout;

const char* fittingFont(const char* text, layout::Rect rect, const char* preferred)
{
    const char* candidates[] = {preferred, "smalfont.fnt", "tiny.fnt"};
    for (const char* name : candidates) {
        font* face = ResourceManager::GetFont(name);
        const bool fits = face && face->fs.height <= rect.height
            && face->LongestLineWidth(text) <= rect.width;
        ResourceManager::Dispose(face);
        if (fits)
            return name;
    }
    return "tiny.fnt";
}

textWidget* caption(layout::Rect rect, const char* text, const char* preferred,
                    font::TColor color, u32 justification)
{
    const char* name = fittingFont(text, rect, preferred);
    auto* label = new textWidget(rect.x, rect.y, rect.width, rect.height, text,
        name, color, NO_WIDGET_ID, justification);
    if (label->Font->fs.height > rect.height)
        label->Justify &= ~font::VERT_CENTER_JUSTIFIED;
    label->status &= ~widget::WIDGET_ACTIVE;
    return label;
}

// Keep the localized stock DEF pixels, but do not let placement metadata
// from the original window move a button back onto another control.
button* nativeButton(layout::Rect slot, i32 id, const char* asset, i32 normal,
                     i32 selected, i32 key, const char* fallbackCaption = nullptr)
{
    auto* item = new button();
    item->initialize(slot.x, slot.y, slot.width, slot.height, id, asset,
        normal, selected, false, key, widget::BUTTON);
    const i32 w = item->GetRealWidth(), h = item->GetRealHeight();
    const auto envelope = fallbackCaption ? layout::actionEnvelope(slot) : slot;
    if (layout::fitsSprite(envelope, w, h)) {
        const auto actual = layout::centeredSprite(slot, w, h);
        item->x = actual.x; item->y = actual.y;
        item->width = actual.width; item->height = actual.height;
        return item;
    }
    // If a nonstandard language pack replaces a text-bearing DEF with an
    // unusually large one, never crop its inscription or overlap controls.
    // Fall back to the same native caption button used for Graphics.
    if (fallbackCaption) {
        delete item;
        auto* text = new textButton(slot.x, slot.y, slot.width, slot.height,
            id, "OvButn3.def", fallbackCaption, "smalfont.fnt",
            0, 1, false, key, widget::BUTTON, font::HEADING);
        text->SetFittedTextSkin(3, 3, "tiny.fnt");
        return text;
    }
    // The three speed controls contain glyphs, not translated inscriptions.
    item->SetFittedSkin(3, 3);
    return item;
}
}

TCombatOptionsWindow::TCombatOptionsWindow()
    : TDialogBox(layout::x, layout::y, layout::width, layout::height,
                 SAVEBACK | DROP_SHADOW, layout::frameFirstId),
      bPrefsChanged(false)
{
    g_combatOptionsScreen = this;
    // Preserve the existing options-window backdrop/modal behavior. The
    // reusable dialog skin is visual only, not a normal-message-box mode.
    type &= ~MESSAGE_BOX;
    const auto skinCount = Widgets.size();
    Widgets.reserve(skinCount + NWIDGETS + 8);
    const i32 color = gpCombatManager->iPlayer[gpCombatManager->currControl];
    const bool playerColor = color >= 0 && color < kNumPlayers;
    if (playerColor)
        for (i32 id = beginID; id <= endID; ++id)
            BroadcastMessage(MESSAGE_WIDGET, widget::WIDGET_SET_PLAYER_PALETTE_COLORS, id, color);
    for (auto* item : Widgets)
        item->status &= ~widget::WIDGET_ACTIVE;

    // Insets and tracks are the original indexed combat-options bitmap.
    // The full surrounding leather and corners are native dialog widgets,
    // rather than stretched slices of the old red bottom border.
    for (const auto& panel : layout::panels) {
        const auto dst = panel.target;
        const auto src = panel.source;
        auto* inset = new bitmapBorder(dst.x, dst.y, dst.width, dst.height,
            NO_WIDGET_ID, "comopbck.pcx", widget::BITMAP_BORDER);
        inset->SetFittedSource(src.x, src.y, src.width, src.height, panel.edgeX, 0);
        if (playerColor)
            inset->SetPlayerPaletteColors(color);
        inset->status &= ~widget::WIDGET_ACTIVE;
        Widgets.push_back(inset);
    }

    const auto addCheck = [&](layout::Rect rect, i32 id, i32 frame = 0) {
        Widgets.push_back(new iconWidget(rect.x, rect.y, rect.width, rect.height,
            id, "sysopchk.def", frame));
    };
    const auto addLabel = [&](layout::Rect rect, const char* text) {
        Widgets.push_back(caption(rect, text, "medfont.fnt", font::PRIMARY,
            font::VERT_CENTER_JUSTIFIED));
    };
    const auto addHeader = [&](layout::Rect rect, const char* text, const char* face = "medfont.fnt") {
        Widgets.push_back(caption(rect, text, face, font::HEADING,
            font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED));
    };

    // The HD-style grouping keeps Queue with the ordinary battle display
    // checks and retains spellbook animation as a fifth native check.
    const i32 leftIds[] = {VIEW_HEX_ID, MOVEMENT_SHADOW_ID, SHADOW_CURSOR_ID,
        QUEUE_ID, ANIMATE_SPELLBOOK_ID};
    const char* leftTexts[] = {(*GameText)[GENERAL_TEXT_VIEW_HEX_GRID],
        (*GameText)[GENERAL_TEXT_MOVEMENT_SHADOW], (*GameText)[GENERAL_TEXT_CURSOR_SHADOW],
        language::Tr("combat.queue"), (*GameText)[GENERAL_TEXT_SPELL_BOOK_ANIMATION]};
    for (i32 row = 0; row < 5; ++row) {
        addCheck(layout::leftCheck(row), leftIds[row], row == 3
            && gpCombatManager->mainWindow && gpCombatManager->mainWindow->QueueEnabled());
        addLabel(layout::leftLabel(row), leftTexts[row]);
    }

    const i32 autoText[] = {GENERAL_TEXT_CREATURES, GENERAL_TEXT_SPELLS,
        GENERAL_TEXT_CATAPULT, GENERAL_TEXT_COMBAT_BALLISTA_OPTION, GENERAL_TEXT_FIRST_AID_TENT};
    for (i32 row = 0; row < 5; ++row) {
        addCheck(layout::autoCheck(row), AUTO_CREATURES_ID + row);
        addLabel(layout::autoLabel(row), (*GameText)[autoText[row]]);
    }
    addCheck(layout::infoCheck(0), CREATURE_INFO_STATS_ID);
    addCheck(layout::infoCheck(1), CREATURE_INFO_SPELLS_ID);
    addLabel(layout::infoLabel(0), (*GameText)[GENERAL_TEXT_ALL_STATISTICS]);
    addLabel(layout::infoLabel(1), (*GameText)[GENERAL_TEXT_SPELLS_ONLY]);

    addHeader(layout::title, (*GameText)[GENERAL_TEXT_COMBAT_OPTIONS], "bigfont.fnt");
    addHeader(layout::autoHeader, (*GameText)[GENERAL_TEXT_AUTO_COMBAT_OPTIONS]);
    addHeader(layout::creatureHeader, (*GameText)[GENERAL_TEXT_CREATURE_INFO]);
    addHeader(layout::animationHeading, (*GameText)[GENERAL_TEXT_ANIMATION_SPEED]);
    addHeader(layout::musicHeading, (*GameText)[GENERAL_TEXT_MUSIC_VOLUME]);
    addHeader(layout::effectsHeading, (*GameText)[GENERAL_TEXT_EFFECTS_VOLUME]);

    const char* speedAssets[] = {"sysopb9.def", "sysob10.def", "sysob11.def"};
    for (i32 speed = 0; speed < 3; ++speed)
        Widgets.push_back(nativeButton(layout::animationSpeed(speed),
            ANIMATION_SPEED_0_ID + speed, speedAssets[speed], 0, 1, 0));

    for (bool music : {true, false}) {
        const i32 first = music ? MUSIC_VOLUME_0_ID : EFFECTS_VOLUME_0_ID;
        for (i32 i = 0; i < VOLUME_STEPS; ++i) {
            const auto rect = layout::volume(music, i);
            Widgets.push_back(new iconWidget(rect.x, rect.y, rect.width, rect.height,
                first + i, "syslb.def"));
        }
    }

    if (platform::graphicsSettingsAvailable()) {
        const auto rect = layout::graphics;
        Widgets.push_back(MakeGraphicsSettingsButton(rect.x, rect.y,
            rect.width, rect.height, GRAPHICS_ID));
    }

    // One aligned row of the original gold command buttons, with Default
    // above Return (as in the HD reference). No gameplay/permission changes.
    const auto footer = layout::footer({0,0,width,height});
    Widgets.push_back(nativeButton(footer.actions[0], TMainMenu::LOAD_GAME_ID,
        "soload.def", 1, 0, KEYCODE_L, gSystemOptionsHelp[1].Rollover));
    Widgets.push_back(nativeButton(footer.actions[1], TMainMenu::RESTART_ID,
        "sorstrt.def", 1, 0, KEYCODE_R, gSystemOptionsHelp[3].Rollover));
    Widgets.push_back(nativeButton(footer.actions[2], TMainMenu::MAIN_MENU_ID,
        "somain.def", 1, 0, KEYCODE_M, gSystemOptionsHelp[0].Rollover));
    button* accept = nativeButton(footer.actions[3], DIALOG_RETURN_OK,
        "soretrn.def", 1, 0, KEYCODE_ENTER, gCombatOptionsHelp[0].Rollover);
    accept->set_hotkey(KEYCODE_ESCAPE);
    Widgets.push_back(accept);
    Widgets.push_back(nativeButton(footer.reset, DEFAULT_ID,
        "codefaul.def", 1, 0, 0, gCombatOptionsHelp[1].Rollover));

    // TDialogBox has already registered the skin. Add only our contents.
    for (auto i = skinCount; i < Widgets.size(); ++i) {
        if (Widgets[i])
            AddWidget(Widgets[i], APPEND_PRIORITY);
        else
            MemError();
    }

    for (i32 id : {TMainMenu::LOAD_GAME_ID, TMainMenu::RESTART_ID, TMainMenu::MAIN_MENU_ID})
        GetWidget(id)->enable(CanExitBattleScenario());

    i32 i;
    // The volume sliders send status messages directly, as in System Options.
    for (i = MUSIC_VOLUME_0_ID; i <= MUSIC_VOLUME_9_ID; ++i)
        GetWidget(i)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.musicOn + MUSIC_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.musicOn);

    for (i = EFFECTS_VOLUME_0_ID; i <= EFFECTS_VOLUME_9_ID; ++i)
        GetWidget(i)->send_message(
            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
    GetWidget(gConfig.soundOn + EFFECTS_VOLUME_0_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.soundOn);

    HighlightCombatSpeed();
    HighlightGrid();
    HighlightMovementShadow();
    HighlightMouseShadow();
    GetWidget(AUTO_CREATURES_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoCreatures);
    GetWidget(AUTO_SPELLS_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoSpells);
    GetWidget(AUTO_CATAPULT_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoCatapult);
    GetWidget(AUTO_BALLISTA_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.AutoBallista);
    GetWidget(AUTO_FIRST_AID_TENT_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.AutoFirstAidTent);
    GetWidget(CREATURE_INFO_STATS_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME,
        gConfig.iCombatViewArmy == CREATURE_INFO_LEVEL_VERBOSE);
    GetWidget(CREATURE_INFO_SPELLS_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME,
        gConfig.iCombatViewArmy == CREATURE_INFO_LEVEL_COMPACT);
    GetWidget(ANIMATE_SPELLBOOK_ID)->send_message(
        widget::WIDGET_SET_ICON_FRAME, gConfig.AnimateSpellBook);

    gpMouseManager->SetPointer(mouseManager::DEFAULT_ARROW_POINTER,
                               mouseManager::DEFAULT_SET);
}

TCombatOptionsWindow::~TCombatOptionsWindow()
{
    g_combatOptionsScreen = NULL;
    // The native dialog base owns the skin and all appended controls.
}

i32 TCombatOptionsWindow::convertID2HelpID(i32 id) const
{
    if (id < 0)
        return -1;
    if (id == DIALOG_RETURN_OK)
        return 0;
    if (id >= DEFAULT_ID && id <= ANIMATE_SPELLBOOK_ID)
        return id - BACKGROUND_ID;
    return -1;
}

static void UpdateCombatOptions(i32 bFirstUpdate);

void TCombatOptionsWindow::DoModal()
{
    bPrefsChanged = false;
    UpdateCombatOptions(1);
    gpWindowManager->DoDialog(this, CombatOptionsWindowHandler);
    if (bPrefsChanged)
        WritePrefs();
}

void TCombatOptionsWindow::HighlightCombatSpeed()
{
    for (i32 speed = ANIMATION_SPEED_0_ID; speed <= ANIMATION_SPEED_2_ID; ++speed)
        GetWidget(speed)->send_message(widget::WIDGET_CLEAR_STATUS,
            widget::WIDGET_DIMMED_NODRAW);
    GetWidget(gConfig.iCombatSpeed + ANIMATION_SPEED_0_ID)->send_message(
        widget::WIDGET_SET_STATUS, widget::WIDGET_DIMMED_NODRAW);
}

void TCombatOptionsWindow::HighlightGrid()
{
    GetWidget(VIEW_HEX_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.bCombatShowEntireGrid);
}

void TCombatOptionsWindow::HighlightMovementShadow()
{
    GetWidget(MOVEMENT_SHADOW_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.iCombatGridLevel);
}

void TCombatOptionsWindow::HighlightMouseShadow()
{
    GetWidget(SHADOW_CURSOR_ID)->send_message(widget::WIDGET_SET_ICON_FRAME,
        gConfig.bCombatShowMouseHex);
}

// Each change updates the controls immediately. DoModal writes preferences
// once, on closing the dialog.
i32 TCombatOptionsWindow::CombatOptionsWindowHandler(message& msg)
{
    i32 i;
    bool exitFlag = false;
    PollSound();

    if (msg.qualifier & MESSAGE_MODIFIER_RIGHT) {
        if (msg.codeX == widget::WIDGET_SELECT
                || msg.codeX == widget::WIDGET_RIGHT_SELECT) {
            // The additional native command buttons use the stock System
            // Options help entries, independent of the Combat Options table.
            i32 systemHelp = -1;
            switch (msg.codeY) {
            case TMainMenu::MAIN_MENU_ID: systemHelp = 0; break;
            case TMainMenu::LOAD_GAME_ID: systemHelp = 1; break;
            case TMainMenu::RESTART_ID: systemHelp = 3; break;
            default: break;
            }
            if (systemHelp >= 0) {
                NormalDialog(gSystemOptionsHelp[systemHelp].RightClick, NORMAL_DIALOG_POPUP);
            } else {
                i32 helpID = g_combatOptionsScreen->convertID2HelpID(msg.codeY);
                if (helpID >= 0)
                    NormalDialog(gCombatOptionsHelp[helpID].RightClick, NORMAL_DIALOG_POPUP);
            }
        }
    } else if (msg.id == MESSAGE_KEY_DOWN) {
    } else if (msg.id == MESSAGE_WIDGET) {
        switch (msg.codeX) {
        case widget::WIDGET_SELECT: {
            i32 id = g_combatOptionsScreen->findWidget(msg.mouseX, msg.mouseY);
            if (((id >= TCombatOptionsWindow::AUTO_CREATURES_ID
                    && id <= TCombatOptionsWindow::ANIMATE_SPELLBOOK_ID)
                    || id == TCombatOptionsWindow::QUEUE_ID)
                    && button::click_sample) {
                button::click_sample->memSample.memVolume = BUTTON_CLICK_VOLUME;
                button::click_sample->memSample.memLooping = MILES_PLAY_ONCE;
                button::click_sample->memSample.memCindex = SOUND_CHANNEL_EFFECTS;
                gpSoundManager->MemorySample(button::click_sample);
            }
            break;
        }
        case widget::WIDGET_DESELECT: {
            if (msg.codeY == DIALOG_RETURN_OK) {
                exitFlag = true;
            } else if (msg.codeY == TMainMenu::LOAD_GAME_ID
                    || msg.codeY == TMainMenu::RESTART_ID
                    || msg.codeY == TMainMenu::MAIN_MENU_ID) {
                if (CanExitBattleScenario()) {
                    const i32 previousReturn = gpWindowManager->dialogReturn;
                    const auto previousInDialog = gbInDialog;
                    const i32 command = msg.codeY;
                    NormalDialog((*GameText)[command == TMainMenu::RESTART_ID
                        ? GENERAL_TEXT_RESTART_GAME_PROMPT
                        : GENERAL_TEXT_UNSAVED_GAME_COMMAND_CONFIRM], NORMAL_DIALOG_YESNO);
                    exitFlag = gpWindowManager->dialogReturn == DIALOG_RETURN_ACCEPT
                        && CanExitBattleScenario();
                    gpWindowManager->dialogReturn = previousReturn;
                    gbInDialog = previousInDialog;
                    msg.codeY = command;
                    if (!exitFlag)
                        g_combatOptionsScreen->DrawWindow(true);
                }
            } else {
                bool prefsChanged = false;
                switch (msg.codeY) {
                case TCombatOptionsWindow::GRAPHICS_ID:
                    if (platform::graphicsSettingsAvailable())
                        ShowGraphicsSettings(*g_combatOptionsScreen);
                    break;

                case TCombatOptionsWindow::QUEUE_ID: {
                    TCombatWindow* combat = gpCombatManager->mainWindow;
                    if (combat) {
                        combat->SetQueueEnabled(!combat->QueueEnabled());
                        g_combatOptionsScreen->GetWidget(TCombatOptionsWindow::QUEUE_ID)
                            ->send_message(widget::WIDGET_SET_ICON_FRAME, combat->QueueEnabled());
                        prefsChanged = true;
                        g_combatOptionsScreen->bPrefsChanged = true;
                    }
                    break;
                }

                case TCombatOptionsWindow::DEFAULT_ID: {
                    // Apply the same queue setting as the Z hotkey, without
                    // touching unrelated platform graphics preferences.
                    if (gpCombatManager->mainWindow)
                        gpCombatManager->mainWindow->SetQueueEnabled(true);
                    SetDefaultCombatOptions();
                    g_combatOptionsScreen->GetWidget(TCombatOptionsWindow::QUEUE_ID)
                        ->send_message(widget::WIDGET_SET_ICON_FRAME, gConfig.bCombatBattleQueue);
                    g_combatOptionsScreen->HighlightCombatSpeed();
                    g_combatOptionsScreen->HighlightGrid();
                    g_combatOptionsScreen->HighlightMovementShadow();
                    g_combatOptionsScreen->HighlightMouseShadow();
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CREATURES_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCreatures);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoSpells);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CATAPULT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCatapult);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_BALLISTA_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoBallista);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_FIRST_AID_TENT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoFirstAidTent);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_STATS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT);
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::ANIMATE_SPELLBOOK_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AnimateSpellBook);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::MUSIC_VOLUME_0_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_1_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_2_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_3_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_4_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_5_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_6_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_7_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_8_ID:
                case TCombatOptionsWindow::MUSIC_VOLUME_9_ID: {
                    if (!gConfig.musicOn && !gpSoundManager->ds) {
                        NormalDialog(
                            (*GameText)[
                                GENERAL_TEXT_SYSTEM_OPTIONS_AUDIO_UNAVAILABLE],
                            NORMAL_DIALOG_DEFAULT);
                        break;
                    }
                    gConfig.musicOn = msg.codeY - TCombatOptionsWindow::MUSIC_VOLUME_0_ID;
                    for (i = TCombatOptionsWindow::MUSIC_VOLUME_0_ID;
                         i <= TCombatOptionsWindow::MUSIC_VOLUME_9_ID; ++i)
                        g_combatOptionsScreen->GetWidget(i)->send_message(
                            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.musicOn
                            + TCombatOptionsWindow::MUSIC_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.musicOn
                            + TCombatOptionsWindow::MUSIC_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME, gConfig.musicOn);
                    gpSoundManager->AdjustMusicVolumes();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::EFFECTS_VOLUME_0_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_1_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_2_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_3_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_4_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_5_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_6_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_7_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_8_ID:
                case TCombatOptionsWindow::EFFECTS_VOLUME_9_ID: {
                    if (!gConfig.soundOn && !gpSoundManager->ds) {
                        NormalDialog(
                            (*GameText)[
                                GENERAL_TEXT_SYSTEM_OPTIONS_AUDIO_UNAVAILABLE],
                            NORMAL_DIALOG_DEFAULT);
                        break;
                    }
                    gConfig.soundOn = msg.codeY - TCombatOptionsWindow::EFFECTS_VOLUME_0_ID;
                    gConfig.lastSoundVolume = gConfig.soundOn;
                    for (i = TCombatOptionsWindow::EFFECTS_VOLUME_0_ID;
                         i <= TCombatOptionsWindow::EFFECTS_VOLUME_9_ID; ++i)
                        g_combatOptionsScreen->GetWidget(i)->send_message(
                            widget::WIDGET_CLEAR_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.soundOn
                            + TCombatOptionsWindow::EFFECTS_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_STATUS, widget::WIDGET_DRAWN);
                    g_combatOptionsScreen->GetWidget(gConfig.soundOn
                            + TCombatOptionsWindow::EFFECTS_VOLUME_0_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME, gConfig.soundOn);
                    gpSoundManager->AdjustSoundVolumes();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::ANIMATE_SPELLBOOK_ID:
                    gConfig.AnimateSpellBook ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::ANIMATE_SPELLBOOK_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AnimateSpellBook);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_CREATURES_ID:
                    gConfig.AutoCreatures ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CREATURES_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCreatures);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_SPELLS_ID:
                    gConfig.AutoSpells ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoSpells);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_CATAPULT_ID:
                    gConfig.AutoCatapult ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_CATAPULT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoCatapult);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_BALLISTA_ID:
                    gConfig.AutoBallista ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_BALLISTA_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoBallista);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::AUTO_FIRST_AID_TENT_ID:
                    gConfig.AutoFirstAidTent ^= 1;
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::AUTO_FIRST_AID_TENT_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.AutoFirstAidTent);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::ANIMATION_SPEED_0_ID:
                case TCombatOptionsWindow::ANIMATION_SPEED_1_ID:
                case TCombatOptionsWindow::ANIMATION_SPEED_2_ID: {
                    gConfig.iCombatSpeed =
                        msg.codeY - TCombatOptionsWindow::ANIMATION_SPEED_0_ID;
                    g_combatOptionsScreen->HighlightCombatSpeed();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;
                }

                case TCombatOptionsWindow::CREATURE_INFO_STATS_ID:
                    if (gConfig.iCombatViewArmy
                            != TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE) {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE;
                        g_combatOptionsScreen->GetWidget(
                            TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID)
                            ->send_message(widget::WIDGET_SET_ICON_FRAME, 0);
                    } else {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_NONE;
                    }
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_STATS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID:
                    if (gConfig.iCombatViewArmy
                            != TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT) {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT;
                        g_combatOptionsScreen->GetWidget(
                            TCombatOptionsWindow::CREATURE_INFO_STATS_ID)
                            ->send_message(widget::WIDGET_SET_ICON_FRAME, 0);
                    } else {
                        gConfig.iCombatViewArmy =
                            TCombatOptionsWindow::CREATURE_INFO_LEVEL_NONE;
                    }
                    g_combatOptionsScreen->GetWidget(
                        TCombatOptionsWindow::CREATURE_INFO_SPELLS_ID)->send_message(
                        widget::WIDGET_SET_ICON_FRAME,
                        gConfig.iCombatViewArmy
                            == TCombatOptionsWindow::CREATURE_INFO_LEVEL_COMPACT);
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::VIEW_HEX_ID:
                    gConfig.bCombatShowEntireGrid ^= 1;
                    g_combatOptionsScreen->HighlightGrid();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::MOVEMENT_SHADOW_ID:
                    gConfig.iCombatGridLevel ^= 1;
                    g_combatOptionsScreen->HighlightMovementShadow();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                case TCombatOptionsWindow::SHADOW_CURSOR_ID:
                    gConfig.bCombatShowMouseHex ^= 1;
                    g_combatOptionsScreen->HighlightMouseShadow();
                    prefsChanged = true;
                    g_combatOptionsScreen->bPrefsChanged = true;
                    break;

                default:
                    break;
                }
                if (prefsChanged)
                    UpdateCombatOptions(0);
            }
        }
        break;
        }
    }
    if (exitFlag) {
        msg.id = MESSAGE_WIDGET;
        gpWindowManager->dialogReturn = msg.codeY;
        msg.codeY = widget::WIDGET_END_DIALOG;
        msg.codeX = widget::WIDGET_END_DIALOG;
        return MESSAGE_DISPATCH_FORWARD;
    }
    return MESSAGE_DISPATCH_CONSUME;
}

static void UpdateCombatOptions(i32 bFirstUpdate)
{
    if (!bFirstUpdate) {
        g_combatOptionsScreen->DrawWindow(true);
    }
}
