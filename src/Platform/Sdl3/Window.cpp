// The window, its 16-bit screen and its input through SDL3, with the
// replay, recording and screenshot hooks.
#include "../Window.h"
#include "Platform/Focus.h"
#include "Platform/Input.h"
#include "Platform/Settings.h"
#include "Platform/Window.h"

#include "../Controls.h"
#include "../Focus.h"
#include "../Host.h"
#include "../InputReplay.h"
#include "../Session.h"
#include "../System.h"
#include "../Touch.h"
#include "../Trace.h"
#include "../Writer.h"
#include "PerfReport.h"
#ifdef HOMM3_PIXEL_ART
#include "PixelArt.h"
#endif

#include <SDL3/SDL.h>
#include "BattlePass.h"
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace platform::window {
namespace {

// The game's key of a key on the keyboard.
struct KeyPlace {
    SDL_Scancode scancode;
    Key key;
};

const KeyPlace kKeys[] = {
    { SDL_SCANCODE_ESCAPE, keyEscape },
    { SDL_SCANCODE_MINUS, keyMinus },
    { SDL_SCANCODE_EQUALS, keyEquals },
    { SDL_SCANCODE_BACKSPACE, keyBackspace },
    { SDL_SCANCODE_TAB, keyTab },
    { SDL_SCANCODE_LEFTBRACKET, keyLeftBracket },
    { SDL_SCANCODE_RIGHTBRACKET, keyRightBracket },
    { SDL_SCANCODE_RETURN, keyEnter },
    { SDL_SCANCODE_LCTRL, keyControl },
    { SDL_SCANCODE_SEMICOLON, keySemicolon },
    { SDL_SCANCODE_APOSTROPHE, keyApostrophe },
    { SDL_SCANCODE_GRAVE, keyGrave },
    { SDL_SCANCODE_LSHIFT, keyLeftShift },
    { SDL_SCANCODE_BACKSLASH, keyBackslash },
    { SDL_SCANCODE_COMMA, keyComma },
    { SDL_SCANCODE_PERIOD, keyPeriod },
    { SDL_SCANCODE_SLASH, keySlash },
    { SDL_SCANCODE_RSHIFT, keyRightShift },
    { SDL_SCANCODE_KP_MULTIPLY, keyKeypadMultiply },
    { SDL_SCANCODE_LALT, keyAlt },
    { SDL_SCANCODE_SPACE, keySpace },
    { SDL_SCANCODE_CAPSLOCK, keyCapsLock },
    { SDL_SCANCODE_F1, keyF1 },
    { SDL_SCANCODE_F2, keyF2 },
    { SDL_SCANCODE_F3, keyF3 },
    { SDL_SCANCODE_F4, keyF4 },
    { SDL_SCANCODE_F5, keyF5 },
    { SDL_SCANCODE_F6, keyF6 },
    { SDL_SCANCODE_F7, keyF7 },
    { SDL_SCANCODE_F8, keyF8 },
    { SDL_SCANCODE_F9, keyF9 },
    { SDL_SCANCODE_F10, keyF10 },
    { SDL_SCANCODE_NUMLOCKCLEAR, keyNumLock },
    { SDL_SCANCODE_SCROLLLOCK, keyScrollLock },
    { SDL_SCANCODE_KP_7, keyHome },
    { SDL_SCANCODE_KP_8, keyUp },
    { SDL_SCANCODE_KP_9, keyPageUp },
    { SDL_SCANCODE_KP_MINUS, keyKeypadMinus },
    { SDL_SCANCODE_KP_4, keyLeft },
    { SDL_SCANCODE_KP_5, keyKeypad5 },
    { SDL_SCANCODE_KP_6, keyRight },
    { SDL_SCANCODE_KP_PLUS, keyKeypadPlus },
    { SDL_SCANCODE_KP_1, keyEnd },
    { SDL_SCANCODE_KP_2, keyDown },
    { SDL_SCANCODE_KP_3, keyPageDown },
    { SDL_SCANCODE_KP_0, keyInsert },
    { SDL_SCANCODE_KP_PERIOD, keyDelete },
    { SDL_SCANCODE_NONUSBACKSLASH, keyExtraBackslash },
    { SDL_SCANCODE_F11, keyF11 },
    { SDL_SCANCODE_F12, keyF12 },
    { SDL_SCANCODE_KP_ENTER, keyEnter },
    { SDL_SCANCODE_RCTRL, keyControl },
    { SDL_SCANCODE_KP_DIVIDE, keySlash },
    { SDL_SCANCODE_RALT, keyAlt },
    { SDL_SCANCODE_HOME, keyHome },
    { SDL_SCANCODE_UP, keyUp },
    { SDL_SCANCODE_PAGEUP, keyPageUp },
    { SDL_SCANCODE_LEFT, keyLeft },
    { SDL_SCANCODE_RIGHT, keyRight },
    { SDL_SCANCODE_END, keyEnd },
    { SDL_SCANCODE_DOWN, keyDown },
    { SDL_SCANCODE_PAGEDOWN, keyPageDown },
    { SDL_SCANCODE_INSERT, keyInsert },
    { SDL_SCANCODE_DELETE, keyDelete },
};

// The letters from A to Z and the digits from 1 to 0, as SDL counts them.
const Key kLetterKeys[] = {
    keyA, keyB, keyC, keyD, keyE, keyF, keyG, keyH, keyI, keyJ, keyK, keyL, keyM,
    keyN, keyO, keyP, keyQ, keyR, keyS, keyT, keyU, keyV, keyW, keyX, keyY, keyZ,
};
const Key kDigitKeys[] = { key1, key2, key3, key4, key5, key6, key7, key8, key9, key0 };

// None for a key that the game does not know.
std::optional<Key> lookUp(SDL_Scancode scancode)
{
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z)
        return kLetterKeys[scancode - SDL_SCANCODE_A];
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_0)
        return kDigitKeys[scancode - SDL_SCANCODE_1];
    for (const KeyPlace& place : kKeys) {
        if (place.scancode == scancode)
            return place.key;
    }
    return std::nullopt;
}

// The key of a US keyboard, by which the game knows its keys, that stands
// for the pressed one. The player's own settings decide:
//
//   a key that types nothing   what it does (Escape and Caps Lock swapped)
//   a letter, digit or sign    the US key of its unshifted character, in a
//                              layout without Latin letters the key's place
//   any other sign             the key's place on the keyboard
//
// So a shortcut is the letter printed on the key in every Latin layout.
SDL_Scancode gameKey(const SDL_KeyboardEvent& event)
{
    if (event.key & SDLK_SCANCODE_MASK)
        return static_cast<SDL_Scancode>(event.key & ~SDLK_SCANCODE_MASK);
    if (event.key == SDLK_LEFT_TAB)
        return SDL_SCANCODE_TAB;
    if (event.key == SDLK_UNKNOWN || event.key > 0x7f)
        return event.scancode;
    // The US layout itself, whatever the host's is.
    static const char kSigns[] = "-=[]\\;'`,./";
    static const SDL_Scancode kSignKeys[] = {
        SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_LEFTBRACKET,
        SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_SEMICOLON,
        SDL_SCANCODE_APOSTROPHE, SDL_SCANCODE_GRAVE, SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD,
        SDL_SCANCODE_SLASH,
    };
    char character = static_cast<char>(event.key);
    if (character >= 'a' && character <= 'z')
        return static_cast<SDL_Scancode>(SDL_SCANCODE_A + (character - 'a'));
    if (character >= '1' && character <= '9')
        return static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (character - '1'));
    switch (character) {
    case '0': return SDL_SCANCODE_0;
    case ' ': return SDL_SCANCODE_SPACE;
    case SDLK_ESCAPE: return SDL_SCANCODE_ESCAPE;
    case SDLK_TAB: return SDL_SCANCODE_TAB;
    case SDLK_BACKSPACE: return SDL_SCANCODE_BACKSPACE;
    case SDLK_RETURN: return SDL_SCANCODE_RETURN;
    case SDLK_DELETE: return SDL_SCANCODE_DELETE;
    }
    for (i32 i = 0; kSigns[i]; ++i) {
        if (kSigns[i] == character)
            return kSignKeys[i];
    }
    return event.scancode;
}

// What a held physical key was when it went down: its release is the same
// key even if the layout was switched in between.
SDL_Scancode g_held[SDL_SCANCODE_COUNT];

SDL_Scancode heldKey(const SDL_KeyboardEvent& event)
{
    if (event.scancode >= SDL_SCANCODE_COUNT)
        return event.scancode;
    SDL_Scancode& held = g_held[event.scancode];
    if (event.down) {
        if (!event.repeat || held == SDL_SCANCODE_UNKNOWN)
            held = gameKey(event);
        return held;
    }
    SDL_Scancode released = held != SDL_SCANCODE_UNKNOWN ? held : gameKey(event);
    held = SDL_SCANCODE_UNKNOWN;
    return released;
}

// The character the key types with the modifiers that are down, AltGr
// among them; 0 for a key that types none. The keypad stays the game's.
std::uint32_t typedBy(const SDL_KeyboardEvent& event)
{
    if (event.key & SDLK_SCANCODE_MASK)
        return 0;
    SDL_Keycode character = (event.mod & SDL_KMOD_CTRL) && !(event.mod & SDL_KMOD_MODE)
        ? event.key : SDL_GetKeyFromScancode(event.scancode, event.mod, false);
    if (character & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK))
        return 0;
    return character < 0x20 || character == 0x7f ? 0 : character;
}

PerfReport g_performance;
bool g_performanceContextDirty=false;
SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
battlelayer::Pass g_battlePass;
SDL_Texture* g_texture = nullptr;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
u32 g_cameraPeriodUs = 16667;
u64 g_cameraPeriodCheckedAt = 0;
u32 g_cameraBatchDepth = 0;
GraphicsFilter g_pictureFilter = GraphicsFilter::Fsr;
GraphicsFilter g_effectiveFilter = GraphicsFilter::Nearest;
GraphicsFilter g_fallbackFilter = GraphicsFilter::Nearest;
i32 g_graphicsWidth = 0;
bool g_ignoreWidthOverride = false;
i32 g_toldMargin = -1;
const char* const kGraphicsKey = "Software\\New World Computing\\Heroes III Complete\\New World";

bool validFilter(GraphicsFilter filter)
{
    return filter >= GraphicsFilter::Fsr && filter <= GraphicsFilter::Nearest;
}

bool validGraphicsWidth(i32 value)
{
    return value == 0 || value == 800 || value == 960 || value == 1060;
}

void loadFilter()
{
    g_graphicsWidth = 0;
    g_ignoreWidthOverride = false;
    g_toldMargin = -1;
    g_pictureFilter = GraphicsFilter::Fsr;
    Settings key;
    if (openSettingsToRead(kGraphicsKey, &key)) {
        i32 number = 0;
        u32 size = sizeof(number);
        if (readSetting(key, "Picture filter", &number, &size) && size == sizeof(number)
            && validFilter(static_cast<GraphicsFilter>(number)))
            g_pictureFilter = static_cast<GraphicsFilter>(number);
        number = -1;
        size = sizeof(number);
        if (readSetting(key, "Source width", &number, &size) && size == sizeof(number)
            && validGraphicsWidth(number))
            g_graphicsWidth = number;
        closeSettings(key);
    }
    const std::string overridden = host::environment("HOMM3_SCALE");
    if (overridden == "fsr")
        g_pictureFilter = GraphicsFilter::Fsr;
    else if (overridden == "pixelart")
        g_pictureFilter = GraphicsFilter::PixelArt;
    else if (overridden == "linear")
        g_pictureFilter = GraphicsFilter::Linear;
    else if (overridden == "nearest")
        g_pictureFilter = GraphicsFilter::Nearest;
    else if (!overridden.empty())
        host::log("unknown HOMM3_SCALE '%s', using saved filter", overridden.c_str());
}

const char* filterName(GraphicsFilter filter)
{
    switch (filter) {
    case GraphicsFilter::Fsr: return "FSR";
    case GraphicsFilter::PixelArt: return "pixelart";
    case GraphicsFilter::Linear: return "linear";
    case GraphicsFilter::Nearest: return "nearest";
    }
    return "unknown";
}
#endif
i32 g_margin = 0;
i32 g_height = kHeight;
// Texture, shader and CPU pixels form one presentation transaction. A
// pending dirty frame is not allowed to observe their intermediate sizes.
bool g_heightTransition = false;
bool g_scenePresentationHeld = false;
// Keep the proven legacy texture available for a no-allocation return.
SDL_Texture* g_legacyTexture = nullptr;
i32 g_legacyMargin = 0;
// Preserve the old-sized front allocation, just like the original back
// buffer. Returning from a battle requires no new width allocation.
std::vector<std::uint16_t> g_legacyScreen;
SDL_MouseButtonFlags g_suppressedMouseButtons = 0;
i32 g_wantedMargin = 0;
std::vector<std::uint16_t> g_screen(kGameWidth * kHeight);
bool g_dirty = true;
// Drawn since the last picture; what was drawn twice counts twice.
std::uint64_t g_changedPixels = 0;
// The window lost its picture or changed its size, so that the same picture has
// to be shown again.
bool g_exposed = true;
#ifdef HOMM3_PIXEL_ART
PixelArt* g_art = nullptr;  // draws in the texture's place, if there
#endif
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
struct FilterPreviewState {
    const GraphicsFilterPreview* owner = nullptr;
    GraphicsFilter requested = GraphicsFilter::Nearest;
    GraphicsFilter effective = GraphicsFilter::Nearest;
    GraphicsFilter fallback = GraphicsFilter::Nearest;
    SDL_ScaleMode sampling = SDL_SCALEMODE_NEAREST;
    // The original shader and its cache stay alive until accept/cancel.
    PixelArt* originalArt = nullptr;
    bool held = false;
    bool selected = false;
};
std::optional<FilterPreviewState> g_filterPreview;
#endif
std::uint64_t g_changedAt = 0;
bool g_minimized = false;
bool g_sdlVideo = false;

std::deque<InputEvent> g_events;
bool g_shiftDown = false;
bool g_controlDown = false;
bool g_altDown = false;
// Where the game counts, like the events and the replays.
ScreenPoint g_pointer = { kGameWidth / 2, kHeight / 2 };
bool g_pointerOverWindow = true;

struct Replay {
    std::vector<ReplayAction> actions;
    std::size_t next = 0;
};
std::optional<Replay> g_replay;
// A replay, or a recorded live session, fixes its camera period at open.
u32 g_sessionCameraPeriodUs = 0;
std::uint32_t g_replayStart = 0;
std::string g_shotPrefix;

const std::uint32_t kLeastAdvance = 4;
const std::uint32_t kRecordShotInterval = 5000;

// A recording: the host's input waits in pending and reaches the game at
// the first pump of the next millisecond of the game's clock,
// where a replay of the recording gives it the same input. The file is
// packed when its name ends in .gz. The writer's thread writes to it,
// so it closes after the writer has gone.
struct Recording {
    std::FILE* plain = nullptr;
    gzFile packed = nullptr;
    std::vector<ReplayAction> pending;
    std::optional<std::uint32_t> lastPump;
    bool cameraPeriodWritten = false;
    std::uint32_t lastFlush = 0;
    std::uint32_t nextShot = kRecordShotInterval;
    std::unique_ptr<Writer> writer;
};
std::optional<Recording> g_recording;

// The writer's thread compresses and writes the lines.
void writeRecording(const std::string& text)
{
    if (g_recording->packed) {
        gzwrite(g_recording->packed, const_cast<char*>(text.data()), static_cast<u32>(text.size()));
        gzflush(g_recording->packed, Z_SYNC_FLUSH);
    } else {
        std::fwrite(text.data(), 1, text.size(), g_recording->plain);
        std::fflush(g_recording->plain);
    }
}

void recordLine(Recording& recording, const std::string& line)
{
    recording.writer->add(line + "\n");
}

// Leaves nothing unwritten, for the end of the program or a crash.
void finishRecording()
{
    if (g_recording && g_recording->writer)
        g_recording->writer->finish();
}

void pointerEvent(InputKind kind, i32 x, i32 y)
{
    y = std::clamp(y, 0, height() - 1);
    g_pointer = { x, y };
    InputEvent event = {};
    event.kind = kind;
    event.x = x;
    event.y = y;
    g_events.push_back(event);
}

// A button at another place than the pointer's moves it there first.
void moveTo(i32 x, i32 y)
{
    if (x != g_pointer.x || y != g_pointer.y)
        pointerEvent(inputPointerMove, x, y);
}

// A press is one more reading of the clock: recordings were made with it,
// and they repeat only with the same number of readings (../Window.cpp).
void press(InputKind kind, i32 x, i32 y)
{
    moveTo(x, y);
    host::ticks();
    pointerEvent(kind, x, y);
}

void keyEvent(SDL_Scancode scancode, bool down, u32 typed)
{
    const std::optional<Key> key = lookUp(scancode);
    if (!key)
        return;
    if (*key == keyLeftShift || *key == keyRightShift)
        g_shiftDown = down;
    else if (*key == keyControl)
        g_controlDown = down;
    else if (*key == keyAlt)
        g_altDown = down;
    InputEvent event = {};
    event.kind = down ? inputKeyDown : inputKeyUp;
    event.key = *key;
    event.typed = typed;
    g_events.push_back(event);
}

void windowEvent(InputKind kind)
{
    InputEvent event = {};
    event.kind = kind;
    g_events.push_back(event);
}

// One action as the game sees it.
void toGame(const ReplayAction& action)
{
    switch (action.kind) {
    case ReplayAction::Kind::Move:
        pointerEvent(inputPointerMove, action.x, action.y);
        break;
    case ReplayAction::Kind::Wheel: {
        InputEvent event = {};
        event.kind = inputPointerWheel;
        event.x = action.x;
        event.y = std::clamp(action.y, 0, height() - 1);
        event.wheelSteps = action.rows;
        g_events.push_back(event);
        break;
    }
    case ReplayAction::Kind::LeftDown:
        press(inputLeftDown, action.x, action.y);
        break;
    case ReplayAction::Kind::LeftUp:
        moveTo(action.x, action.y);
        pointerEvent(inputLeftUp, action.x, action.y);
        break;
    case ReplayAction::Kind::RightDown:
        press(inputRightDown, action.x, action.y);
        break;
    case ReplayAction::Kind::RightUp:
        moveTo(action.x, action.y);
        pointerEvent(inputRightUp, action.x, action.y);
        break;
    case ReplayAction::Kind::KeyDown:
    case ReplayAction::Kind::KeyUp: {
        SDL_Scancode scancode = SDL_GetScancodeFromName(action.name.c_str());
        if (scancode == SDL_SCANCODE_UNKNOWN)
            host::report("key", "replay line %d: no key is named %s", action.line,
                         action.name.c_str());
        bool down = action.kind == ReplayAction::Kind::KeyDown;
        keyEvent(scancode, down, down ? action.typed : 0);
        break;
    }
    case ReplayAction::Kind::Screen:
        g_wantedMargin = marginOfWidth(action.width);
        break;
    case ReplayAction::Kind::Shot: {
        std::string path = g_shotPrefix + action.name + ".bmp";
        if (g_shotPrefix.empty())
            host::report("screenshot", "replay line %d: shot without HOMM3_SCREENSHOT", action.line);
        else if (!saveScreen(path))
            host::report("screenshot", "cannot write %s", path.c_str());
        trace::event("shot %s", action.name.c_str());
        break;
    }
    case ReplayAction::Kind::Close:
        windowEvent(inputClose);
        break;
    case ReplayAction::Kind::Exit:
        host::log("replay line %d: exit %d", action.line, action.status);
        finishRecording();
        trace::event("exit %d", action.status);
        trace::close();
        std::fflush(nullptr);
        std::_Exit(host::reported() ? host::kReportedStatus : action.status);
    case ReplayAction::Kind::FocusLost:
        windowEvent(inputFocusLost);
        break;
    case ReplayAction::Kind::FocusGained:
        windowEvent(inputFocusGained);
        break;
    case ReplayAction::Kind::Minimize:
    case ReplayAction::Kind::Restore:
        g_minimized = action.kind == ReplayAction::Kind::Minimize;
        break;
    case ReplayAction::Kind::Advance:
        host::advanceClock(static_cast<std::uint32_t>(action.seconds));
        break;
    case ReplayAction::Kind::Date:
    case ReplayAction::Kind::CameraPeriod:
    // Those of a gamepad and of fingers end in focus::take.
    case ReplayAction::Kind::FocusStart:
    case ReplayAction::Kind::Scroll:
    case ReplayAction::Kind::Drag:
    case ReplayAction::Kind::ScrollEnd:
    case ReplayAction::Kind::Zoom:
    case ReplayAction::Kind::MouseAway:
    case ReplayAction::Kind::MouseHome:
    case ReplayAction::Kind::Gamepad:
        break;
    }
}

// One action of a replay or of the host's input. Only the main task may ask
// the game's windows.
void apply(const ReplayAction& action)
{
    focus::take(action, host::currentTask() == host::kMainTask, toGame);
}

// A replay that is also recorded gives its actions as the host's input
// (the recording test): they reach the game through the recording.
void runReplay(Replay& replay, std::uint32_t now)
{
    while (replay.next < replay.actions.size() && replay.actions[replay.next].time <= now) {
        ReplayAction action = replay.actions[replay.next++];
        if (action.kind == ReplayAction::Kind::CameraPeriod)
            continue; // read at startup, written once by open
        // Where the script's right edge is now.
        if (action.fromRight) {
            action.x += margin();
            action.fromRight = false;
        }
        if (!g_recording)
            apply(action);
        else if (action.kind != ReplayAction::Kind::Date)
            g_recording->pending.push_back(action);
    }
}

// The pending input goes to the game at the first pump of a millisecond:
// a replay gives an action its time at the first pump at or after it,
// and that is the same pump. pollInput reads the clock once per pump
// either way, so that both runs poll it the same.
void runRecording(Recording& recording, std::uint32_t now)
{
    if (recording.lastPump == now)
        return;
    recording.lastPump = now;
    bool flush = false;
    // With HOMM3_SCREENSHOT set, a recording also takes a screenshot every
    // few seconds, and its replay takes the same ones.
    if (!g_shotPrefix.empty() && !g_replay && now >= recording.nextShot) {
        char name[32];
        std::snprintf(name, sizeof(name), "rec-%08u", now);
        ReplayAction shot;
        shot.kind = ReplayAction::Kind::Shot;
        shot.name = name;
        recording.pending.insert(recording.pending.begin(), shot);
        recording.nextShot = now + kRecordShotInterval;
    }
    // The time the game spent computing since the last step.
    if (std::uint32_t lag = host::clockLag(); lag >= kLeastAdvance) {
        ReplayAction advance;
        advance.kind = ReplayAction::Kind::Advance;
        advance.seconds = lag;
        recording.pending.insert(recording.pending.begin(), advance);
    }
    for (ReplayAction& action : recording.pending) {
        action.time = now;
        recordLine(recording, formatAction(action));
        apply(action);
        flush = flush || (action.kind != ReplayAction::Kind::Move
                          && action.kind != ReplayAction::Kind::Advance);
    }
    recording.pending.clear();
    if (flush || now - recording.lastFlush >= 1000) {
        // A replay that is recorded repeats its memory too, so it waits.
        if (g_replay)
            recording.writer->finish();
        else
            recording.writer->flush();
        recording.lastFlush = now;
    }
}

// What says the margin of every window; none for one that follows it.
std::optional<i32> fixedMargin()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!g_ignoreWidthOverride)
#endif
        if (const char* width = std::getenv("HOMM3_SCREEN_WIDTH"); width && *width)
            return marginOfWidth(std::atoi(width));
    if (g_replay)
        return 0;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (g_graphicsWidth)
        return marginOfWidth(g_graphicsWidth);
#endif
    if (system::kWindow.shape == system::ScreenShape::Fixed)
        return 0;
    return std::nullopt;
}

// The host's input: to the game at once, or through a recording.
void hostInput(const ReplayAction& action)
{
    if (g_replay)
        return;
    // Moves between two pumps are one, as in the original: a mouse that
    // reports a thousand times a second must not leave the game a queue of
    // places to draw its pointer at.
    if (!g_recording) {
        if (action.kind == ReplayAction::Kind::Move && !g_events.empty()
            && g_events.back().kind == inputPointerMove && !focusLeads)
            g_events.pop_back();
        apply(action);
        return;
    }
    std::vector<ReplayAction>& pending = g_recording->pending;
    if (action.kind == ReplayAction::Kind::Move && !pending.empty()
        && pending.back().kind == ReplayAction::Kind::Move) {
        pending.back() = action;
        return;
    }
    pending.push_back(action);
}

// From a point of the screen.
ReplayAction hostAction(ReplayAction::Kind kind, i32 x = 0, i32 y = 0)
{
    ReplayAction action;
    action.kind = kind;
    action.x = std::clamp(x, 0, width() - 1) - margin();
    action.y = std::clamp(y, 0, height() - 1);
    return action;
}

// A window on its way to the full screen, or under the player's mouse, has many
// sizes. The one it rests at counts.
const std::uint64_t kSizeRests = 200000000;  // nanoseconds

void followWindow()
{
    static i32 seen = -1;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    i32& told = g_toldMargin;
#else
    static i32 told = -1;
#endif
    static std::uint64_t since = 0;
    i32 w;
    i32 h;
    if (g_minimized || !g_renderer || fixedMargin() || !SDL_GetRenderOutputSize(g_renderer, &w, &h)
        || w <= 0 || h <= 0)
        return;
    const i32 now = marginFor(w, h);
    if (now != seen) {
        seen = now;
        since = SDL_GetTicksNS();
    }
    if (told < 0)
        told = g_wantedMargin;
    if (seen == told || SDL_GetTicksNS() - since < kSizeRests)
        return;
    told = seen;
    ReplayAction action;
    action.kind = ReplayAction::Kind::Screen;
    action.width = kGameWidth + 2 * seen;
    hostInput(action);
}

// With a person at the controls the host's events are read at most once
// per kEventInterval of its time: the game asks for its input every
// millisecond while it waits, and reading the window system's queue that
// often costs more than the game. A replay does the same work at every
// pump, so that even what the game reads from uninitialized memory
// repeats.
const std::uint64_t kEventInterval = 1000000;  // nanoseconds
const std::uint64_t kGamepadInterval = 4000000;
bool g_hasGamepads = false;

// After the mouse, which takes the lead from a gamepad. While moves wait for a
// recording the game's pointer is not where the last one put it.
void gamepadInput(bool mouse)
{
    static std::uint64_t s_next = 0;
    static bool s_mouse = false;
    s_mouse = s_mouse || mouse;
    const std::uint64_t now = SDL_GetTicksNS();
    if (!g_hasGamepads || g_replay || host::currentTask() != host::kMainTask || now < s_next
        || (g_recording && !g_recording->pending.empty()))
        return;
    s_next = now + kGamepadInterval;
    controls::poll(s_mouse, hostInput);
    s_mouse = false;
}

// A trackpad's fingers are none on the screen, and a pen is a mouse to SDL.
bool isOnScreen(SDL_TouchID device)
{
    return device != SDL_MOUSE_TOUCHID && device != SDL_PEN_TOUCHID
        && SDL_GetTouchDeviceType(device) == SDL_TOUCH_DEVICE_DIRECT;
}

// Those that the main task has yet to see.
std::vector<SDL_Event> g_fingers;

void fingerEvent(SDL_Event event)
{
    SDL_ConvertEventToRenderCoordinates(g_renderer, &event);
    const SDL_TouchFingerEvent& finger = event.tfinger;
    // One that lands on the bars beside the picture does nothing. One that
    // slides onto them goes on.
    const bool inside = finger.x >= 0 && finger.x < static_cast<float>(width())
        && finger.y >= 0 && finger.y < static_cast<float>(height());
    const float left = static_cast<float>(margin());
    const touch::Point at = { std::clamp(finger.x, 0.0f, static_cast<float>(width() - 1)) - left,
                              std::clamp(finger.y, 0.0f, static_cast<float>(height() - 1)) };
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN:
        if (inside)
            touch::down(finger.fingerID, at, finger.timestamp, hostInput);
        break;
    case SDL_EVENT_FINGER_MOTION:
        touch::move(finger.fingerID, at, finger.timestamp, hostInput);
        break;
    case SDL_EVENT_FINGER_UP:
        touch::up(finger.fingerID, finger.timestamp, hostInput);
        break;
    default:
        touch::cancel(finger.fingerID, hostInput);
        break;
    }
}

void hostEvents()
{
    bool mouse = false;
    static bool closing = false;
    static std::uint64_t last = 0;
    if (!g_replay) {
        std::uint64_t now = SDL_GetTicksNS();
        if (now - last < kEventInterval)
            return;
        last = now;
    }
    if (!g_replay)
        followWindow();
    SDL_Event event;
    while (g_sdlVideo && SDL_PollEvent(&event)) {
        switch (event.type) {
        // Closing the last window also sends SDL_EVENT_QUIT; the game gets
        // one inputClose and asks once whether to quit.
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            closing = true;
            hostInput(hostAction(ReplayAction::Kind::Close));
            break;
        case SDL_EVENT_QUIT:
            if (!closing)
                hostInput(hostAction(ReplayAction::Kind::Close));
            closing = false;
            break;
        // The screen keeps its pixels, so an exposed window is presented
        // again instead of being repainted by the game. So is one of another
        // size: a Mac's window grows to the full screen in steps, and would
        // stretch what it last showed on the way.
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
            g_cameraPeriodCheckedAt = 0;
#endif
            g_performanceContextDirty = true;
            break;
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            g_performanceContextDirty = true;
            g_dirty = true;
            g_exposed = true;
            break;
        case SDL_EVENT_WINDOW_MINIMIZED:
            host::log("the window is minimized");
            hostInput(hostAction(ReplayAction::Kind::Minimize));
            break;
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
            g_dirty = true;
            g_exposed = true;
            hostInput(hostAction(ReplayAction::Kind::Restore));
            break;
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            g_pointerOverWindow = event.type == SDL_EVENT_WINDOW_MOUSE_ENTER;
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            hostInput(hostAction(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED
                                     ? ReplayAction::Kind::FocusGained
                                     : ReplayAction::Kind::FocusLost));
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            SDL_Scancode scancode = heldKey(event.key);
            // AltGr, the Windows key, media keys: the game has none of them.
            if (!lookUp(scancode))
                break;
            ReplayAction action = hostAction(event.key.down ? ReplayAction::Kind::KeyDown
                                                            : ReplayAction::Kind::KeyUp);
            action.name = SDL_GetScancodeName(scancode);
            if (event.key.down)
                action.typed = typedBy(event.key);
            hostInput(action);
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            // SDL reports inverted (natural scrolling) deltas separately.
            const float delta = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                ? -event.wheel.y : event.wheel.y;
            if (!(delta > 0 || delta < 0))
                break; // horizontal-only or empty motion
            float fx, fy;
            if (!SDL_RenderCoordinatesFromWindow(g_renderer,
                    event.wheel.mouse_x + 0.5f, event.wheel.mouse_y + 0.5f, &fx, &fy))
                break;
            if (fx < 0 || fy < 0 || fx >= width() || fy >= height())
                break; // outside the rendered picture
            ReplayAction action = hostAction(ReplayAction::Kind::Wheel,
                static_cast<i32>(SDL_floorf(fx)), static_cast<i32>(SDL_floorf(fy)));
            // A fraction counts as a step; bound unusually large reports.
            const float magnitude = std::min(SDL_fabsf(delta), 6.0f);
            action.rows = static_cast<i32>(SDL_ceilf(magnitude)) * (delta > 0 ? 1 : -1);
            hostInput(action);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            if (g_performance.enabled())
                g_performance.motion(event.motion.timestamp, SDL_GetTicksNS());
            [[fallthrough]];
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            mouse = true;
            if (event.type != SDL_EVENT_MOUSE_MOTION) {
                const SDL_MouseButtonFlags button = SDL_BUTTON_MASK(event.button.button);
                if (g_suppressedMouseButtons & button) {
                    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
                        g_suppressedMouseButtons &= ~button;
                    break;
                }
            }
            // Render coordinates are the 800x600 screen's; outside the
            // letterboxed picture they hold to its edge. The pointer is at
            // the centre of its window pixel, which shows the game's pixel
            // that the nearest-neighbour scaling sampled there.
            if (event.type == SDL_EVENT_MOUSE_MOTION) {
                event.motion.x += 0.5f;
                event.motion.y += 0.5f;
            } else {
                event.button.x += 0.5f;
                event.button.y += 0.5f;
            }
            SDL_ConvertEventToRenderCoordinates(g_renderer, &event);
            float fx = event.type == SDL_EVENT_MOUSE_MOTION ? event.motion.x : event.button.x;
            float fy = event.type == SDL_EVENT_MOUSE_MOTION ? event.motion.y : event.button.y;
            i32 x = static_cast<i32>(SDL_floorf(fx));
            i32 y = static_cast<i32>(SDL_floorf(fy));
            if (event.type == SDL_EVENT_MOUSE_MOTION) {
                hostInput(hostAction(ReplayAction::Kind::Move, x, y));
            } else if (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) {
                bool right = event.button.button == SDL_BUTTON_RIGHT;
                bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                hostInput(hostAction(right ? (down ? ReplayAction::Kind::RightDown : ReplayAction::Kind::RightUp)
                                           : (down ? ReplayAction::Kind::LeftDown : ReplayAction::Kind::LeftUp),
                                     x, y));
            }
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            // As a mouse, they take the lead from a gamepad.
            if (!g_replay && isOnScreen(event.tfinger.touchID)) {
                mouse = true;
                g_fingers.push_back(event);
            }
            break;
        default:
            break;
        }
    }
    // The gestures ask the game's windows, as a gamepad does.
    if (!g_replay && host::currentTask() == host::kMainTask) {
        for (const SDL_Event& finger : std::exchange(g_fingers, {}))
            fingerEvent(finger);
        touch::poll(SDL_GetTicksNS(), hostInput);
    }
    gamepadInput(mouse);
}

// Reads a script, compressed or not. A recording cut short by a crash
// ends at its last whole line.
bool readFile(const std::string& path, std::string& text)
{
    gzFile file = gzopen(path.c_str(), "rb");
    if (!file)
        return false;
    char buffer[65536];
    i32 got;
    while ((got = gzread(file, buffer, sizeof(buffer))) > 0)
        text.append(buffer, static_cast<std::size_t>(got));
    gzclose(file);
    if (got < 0)
        text.erase(text.rfind('\n') == std::string::npos ? 0 : text.rfind('\n') + 1);
    return true;
}

}

bool startup(const std::string& replayPath, const std::string& recordPath,
             const std::string& screenshotPrefix)
{
    g_shotPrefix = screenshotPrefix;
    g_sessionCameraPeriodUs = 0;
    g_performance.open(host::environment("HOMM3_PERF_REPORT"));
    if (!replayPath.empty()) {
        std::string text;
        std::string error;
        if (!readFile(replayPath, text)) {
            host::log("HOMM3_INPUT_REPLAY: cannot read %s", replayPath.c_str());
            return false;
        }
        Replay replay;
        if (!parseReplay(text, replay.actions, error)) {
            host::log("HOMM3_INPUT_REPLAY %s: %s", replayPath.c_str(), error.c_str());
            return false;
        }
        g_sessionCameraPeriodUs = replayCameraPeriod(replay.actions);
        for (const ReplayAction& action : replay.actions) {
            if (action.kind == ReplayAction::Kind::Date)
                host::setVirtualDate(action.seconds);
        }
        g_replay = std::move(replay);
        g_replayStart = host::ticks();
    }
    if (!recordPath.empty()) {
        bool compressed = recordPath.size() > 3
            && recordPath.compare(recordPath.size() - 3, 3, ".gz") == 0;
        Recording& recording = g_recording.emplace();
        if (compressed)
            recording.packed = gzopen(recordPath.c_str(), "wb6");
        else
            recording.plain = std::fopen(recordPath.c_str(), "w");
        if (!recording.packed && !recording.plain) {
            host::log("HOMM3_INPUT_RECORD: cannot write %s", recordPath.c_str());
            g_recording.reset();
            return false;
        }
        recording.writer = std::make_unique<Writer>(writeRecording);
        recordLine(recording, "# Heroes III input, recorded from the game's start (docs/porting.md)");
        ReplayAction date;
        date.kind = ReplayAction::Kind::Date;
        date.seconds = host::virtualDate();
        recordLine(recording, formatAction(date));
        recording.writer->flush();
        session::setRecordingFlush(finishRecording);
        if (!g_replay)
            g_replayStart = host::ticks();
    }
    system::setSdlHints();
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    loadFilter();
    // Prefer a shader-capable renderer even for a plain nearest/linear
    // setting so the player can switch it on in System Options at any time.
    if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER))
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2,opengl,software");
#endif

    // Fingers are no mouse here (Touch.h).
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        host::log("SDL_Init: %s", SDL_GetError());
        return false;
    }
    g_sdlVideo = true;
    // A replay has what the gamepad did.
    g_hasGamepads = !g_replay && controls::startDevices();
    if (g_hasGamepads)
        controls::start();
    return true;
}

void shutdown()
{
    g_performance.finish(SDL_GetTicksNS());
    if (g_recording) {
        g_recording->writer.reset();
        if (g_recording->packed)
            gzclose(g_recording->packed);
        else
            std::fclose(g_recording->plain);
        g_recording.reset();
    }
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (g_filterPreview && g_filterPreview->held)
        destroyPixelArt(g_filterPreview->originalArt);
    g_filterPreview.reset();
#endif
#ifdef HOMM3_PIXEL_ART
    destroyPixelArt(g_art);
    g_art = nullptr;
#endif
    if (g_texture)
        SDL_DestroyTexture(g_texture);
    if (g_legacyTexture) SDL_DestroyTexture(g_legacyTexture);
    g_legacyTexture = nullptr;
    if(g_height==kBattleHeight)g_margin=g_legacyMargin;
    g_legacyMargin=0;g_legacyScreen.clear();
    g_height = kHeight;
    g_screen.resize(static_cast<std::size_t>(width()) * height());
    g_battlePass.close();
    if (g_renderer)
        SDL_DestroyRenderer(g_renderer);
    if (g_window)
        SDL_DestroyWindow(g_window);
    g_texture = nullptr;
    g_renderer = nullptr;
    g_window = nullptr;
    if (g_sdlVideo)
        SDL_Quit();
    g_sdlVideo = false;
}

i32 margin()
{
    return g_margin;
}

i32 height() { return g_height; }

i32 width()
{
    return kGameWidth + 2 * g_margin;
}

// Four pixels are a whole number of words in the lines of a BMP too.
i32 marginOfWidth(i32 width)
{
    return HOMM3_WIDE_SCREEN ? std::clamp((width - kGameWidth) / 4 * 2, 0, kMostMargin) : 0;
}

i32 marginForHeight(i32 windowWidth,i32 windowHeight,i32 sourceHeight)
{
    if(windowWidth<=0||windowHeight<=0||sourceHeight<=0)return 0;
    const i64 whole=static_cast<i64>(sourceHeight)*windowWidth/windowHeight;
    return marginOfWidth(static_cast<i32>(std::min<i64>(whole,kGameWidth+2*kMostMargin)));
}
i32 marginFor(i32 windowWidth,i32 windowHeight)
{
    // Adventure and pending Screen actions always describe the legacy
    // source height, even if an extended battle is on top of the map.
    return marginForHeight(windowWidth,windowHeight,kHeight);
}
i32 widthForHeight(i32 nextHeight)
{
    if(nextHeight==height())return width();
    if(nextHeight==kHeight&&height()==kBattleHeight)return kGameWidth+2*g_legacyMargin;
    if(nextHeight!=kBattleHeight||fixedMargin()||!g_renderer)return width();
    // Auto chooses width for the actual source height, not 600 in a
    // 643-pixel battle. A manually fixed/replayed width remains fixed.
    i32 w=0,h=0;if(!SDL_GetRenderOutputSize(g_renderer,&w,&h)||w<=0||h<=0)return width();
    return kGameWidth+2*marginForHeight(w,h,nextHeight);
}

bool marginWaits()
{
    if (height() != kHeight) return false;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    // FitScreen must not rebuild the source while a preview keeps the
    // original source-sized shader. Preserve the wanted margin for later.
    if (g_filterPreview)
        return false;
#endif
    return g_wantedMargin != g_margin;
}

namespace {

#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
bool applyFilter(GraphicsFilter requested)
{
    // SDL's software backend treats pixelart like nearest. Use truthful
    // linear fallback there, rather than claiming the unavailable filter.
    const char* rendererName = SDL_GetRendererName(g_renderer);
    const bool software = rendererName && std::strcmp(rendererName, "software") == 0;
    GraphicsFilter fallback = requested == GraphicsFilter::Nearest ? GraphicsFilter::Nearest
        : ((requested == GraphicsFilter::Linear || software) ? GraphicsFilter::Linear
                                                               : GraphicsFilter::PixelArt);
    const SDL_ScaleMode sampling = fallback == GraphicsFilter::Nearest ? SDL_SCALEMODE_NEAREST
        : (fallback == GraphicsFilter::Linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_PIXELART);
    if (!SDL_SetTextureScaleMode(g_texture, sampling)) {
        // Drivers need not support SDL's pixelart mode. Choose an actual
        // supported fallback before committing any runtime state.
        if (fallback != GraphicsFilter::PixelArt)
            return false;
        if (SDL_SetTextureScaleMode(g_texture, SDL_SCALEMODE_LINEAR))
            fallback = GraphicsFilter::Linear;
        else if (SDL_SetTextureScaleMode(g_texture, SDL_SCALEMODE_NEAREST))
            fallback = GraphicsFilter::Nearest;
        else
            return false;
    }
    PixelArt* next = nullptr;
    GraphicsFilter effective = fallback;
    if (requested == GraphicsFilter::Fsr) {
        next = makePixelArt(g_renderer, width(), height(), PictureFilter::Fsr);
        if (next)
            effective = GraphicsFilter::Fsr;
    }
    if (!next && (requested == GraphicsFilter::Fsr || requested == GraphicsFilter::PixelArt)) {
        next = makePixelArt(g_renderer, width(), height(), PictureFilter::PixelArt);
        if (next)
            effective = GraphicsFilter::PixelArt;
    }
    destroyPixelArt(g_art);
    g_art = next;
    g_pictureFilter = requested;
    g_fallbackFilter = fallback;
    g_effectiveFilter = effective;
    host::log("picture scaling: %s (%s; requested %s)", filterName(g_effectiveFilter),
              g_art ? "shader" : "SDL texture", filterName(g_pictureFilter));
    g_dirty = true;
    g_exposed = true;
    return true;
}

#endif

void describePerformance()
{
    if (!g_performance.enabled() || !g_renderer || !g_window)
        return;
    i32 pixelW=0,pixelH=0,vsync=-2;
    SDL_GetRenderOutputSize(g_renderer,&pixelW,&pixelH);
    SDL_GetRenderVSync(g_renderer,&vsync);
    const SDL_DisplayMode* display = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_window));
    const char* backend = SDL_GetCurrentVideoDriver();
    const char* renderer = SDL_GetRendererName(g_renderer);
    char line[256];
    std::snprintf(line,sizeof(line),"SDL video=%s renderer=%s vsync=%d refresh=%.2f Hz\nSource=%dx%d output=%dx%d\n",
                  backend?backend:"?",renderer?renderer:"?",vsync,
                  display?display->refresh_rate:0.0,width(),height(),pixelW,pixelH);
    std::string info=line;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    info += std::string("Filter requested=")+filterName(g_pictureFilter)+" effective="+filterName(g_effectiveFilter)+"\n";
#endif
    if (renderer && (std::strcmp(renderer,"opengles2")==0 || std::strcmp(renderer,"opengl")==0)
        && SDL_FlushRenderer(g_renderer)) {
        using GLString = const unsigned char* (*)(unsigned int);
        const auto getString = reinterpret_cast<GLString>(SDL_GL_GetProcAddress("glGetString"));
        if (getString) {
            for (const auto& tag : std::array<std::pair<const char*,unsigned int>,3>{{
                    {"GL_VENDOR",0x1f00},{"GL_RENDERER",0x1f01},{"GL_VERSION",0x1f02}}}) {
                if (const unsigned char* value=getString(tag.second)) {
                    std::string clean(reinterpret_cast<const char*>(value));
                    clean.resize(std::min<std::size_t>(clean.size(),180));
                    for (char& c:clean) if (c<' ' || c==127) c=' ';
                    info += std::string(tag.first)+"="+clean+"\n";
                }
            }
        }
    }
    // Only driver-selection variables, no paths or other user environment.
    for (const char* name : {"LIBGL_ALWAYS_SOFTWARE","MESA_LOADER_DRIVER_OVERRIDE","SDL_RENDER_DRIVER"}) {
        std::string value=host::environment(name);
        if (!value.empty() && value.size()<=60 &&
            value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789,_-. ")==std::string::npos)
            info += std::string(name)+"="+value+"\n";
    }
    g_performance.context(info,SDL_GetTicksNS());
    g_performanceContextDirty=false;
}

#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
bool canPreview()
{
    return g_renderer && g_texture && host::currentTask() == host::kMainTask;
}

bool restorePreview(FilterPreviewState& saved)
{
    if (!saved.held)
        return true;
    // No logical width adoption is allowed while the preview is active.
    // Reuse the original shader instead of attempting to recreate a
    // previously working (or previously failed/fallback) renderer.
    if (!canPreview())
        return false;
    const bool flushed = SDL_FlushRenderer(g_renderer);
    destroyPixelArt(g_art);
    g_art = saved.originalArt;
    saved.originalArt = nullptr;
    saved.held = false;
    g_pictureFilter = saved.requested;
    g_effectiveFilter = saved.effective;
    g_fallbackFilter = saved.fallback;
    const bool sampled = SDL_SetTextureScaleMode(g_texture, saved.sampling);
    if (!sampled) {
        SDL_ScaleMode actual;
        if (SDL_GetTextureScaleMode(g_texture, &actual)) {
            g_fallbackFilter = actual == SDL_SCALEMODE_LINEAR ? GraphicsFilter::Linear
                : (actual == SDL_SCALEMODE_PIXELART ? GraphicsFilter::PixelArt : GraphicsFilter::Nearest);
            if (!g_art)
                g_effectiveFilter = g_fallbackFilter;
        }
    }
    g_dirty = true;
    g_exposed = true;
    g_performanceContextDirty = true;
    // No allocation-heavy profiling in a rollback/destructor.
    if (!flushed || !sampled)
        host::log("could not fully restore graphics sampling: %s", SDL_GetError());
    return flushed && sampled;
}
#endif

// The texture as wide as the screen, in the middle of the window.
bool showWidth()
{
    if (g_texture)
        SDL_DestroyTexture(g_texture);
    SDL_SetRenderLogicalPresentation(g_renderer, width(), height(),
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGB565,
                                  SDL_TEXTUREACCESS_STREAMING, width(), height());
    if (!g_texture) {
        host::report("window", "SDL_CreateTexture: %s", SDL_GetError());
        return false;
    }
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!applyFilter(g_pictureFilter)) {
        host::report("window", "cannot set picture sampling: %s", SDL_GetError());
        return false;
    }
#else
    SDL_SetTextureScaleMode(g_texture, system::kWindow.scaling);
#ifdef HOMM3_PIXEL_ART
    destroyPixelArt(g_art);
    g_art = makePixelArt(g_renderer, width(), height());
    if (!g_art)
        host::log("no pixel art, the picture is scaled by SDL");
#endif
#endif
    g_dirty = true;
    g_exposed = true;
    describePerformance();
    return true;
}

}

bool setHeight(i32 nextHeight,i32 plannedWidth)
{
    if (g_heightTransition) return false;
    if (nextHeight == height()) return true;
    if ((nextHeight != kHeight && nextHeight != kBattleHeight) || !g_renderer || !g_texture
        || host::currentTask() != host::kMainTask || cameraFrameBatchActive())
        return false;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (g_filterPreview) return false;
#endif
    struct HeightTransition {
        HeightTransition() { g_heightTransition = true; }
        ~HeightTransition() { g_heightTransition = false; }
    } transition;
    if (!SDL_FlushRenderer(g_renderer)) return false;
    const bool entering = nextHeight == kBattleHeight;
    const i32 oldWidth=width(),oldHeight=height(),oldMargin=margin();
    const i32 nextWidth=plannedWidth?plannedWidth:widthForHeight(nextHeight);
    if(nextWidth<kGameWidth||nextWidth>kGameWidth+2*kMostMargin||
       nextWidth!=kGameWidth+2*marginOfWidth(nextWidth))return false;
    if(!entering&&(nextWidth!=kGameWidth+2*g_legacyMargin||
       g_legacyScreen.size()!=static_cast<size_t>(nextWidth)*nextHeight))return false;
    const i32 nextMargin=(nextWidth-kGameWidth)/2;
    // Rows are copied around their fixed 800-wide centre. Changing pitch
    // must never treat a linear prefix of the previous image as a new row.
    const auto centerCopy=[](const std::vector<std::uint16_t>& from,i32 fw,i32 fh,
                             std::vector<std::uint16_t>& to,i32 tw,i32 th){
        const i32 count=std::min(fw,tw),rows=std::min(fh,th);
        const i32 sx=(fw-count)/2,dx=(tw-count)/2;
        std::fill(to.begin(),to.end(),0);
        for(i32 y=0;y<rows;++y)
            std::copy_n(from.data()+static_cast<size_t>(y)*fw+sx,count,
                        to.data()+static_cast<size_t>(y)*tw+dx);
    };
    std::vector<std::uint16_t> larger;
    SDL_Texture* nextTexture = g_legacyTexture;
    if (entering) {
        try {
            larger.resize(static_cast<std::size_t>(nextWidth) * nextHeight);
            centerCopy(g_screen,oldWidth,oldHeight,larger,nextWidth,nextHeight);
        } catch (...) { return false; }
        nextTexture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGB565,
            SDL_TEXTUREACCESS_STREAMING, nextWidth, nextHeight);
        if (!nextTexture) return false;
    } else if (!nextTexture) {
        return false;
    }
    SDL_Texture* previous = g_texture;
    if (!SDL_SetRenderLogicalPresentation(g_renderer, nextWidth, nextHeight,
                                           SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        if (entering) SDL_DestroyTexture(nextTexture);
        SDL_SetRenderLogicalPresentation(g_renderer,oldWidth,oldHeight,SDL_LOGICAL_PRESENTATION_LETTERBOX);
        return false;
    }
#ifdef HOMM3_PIXEL_ART
    PixelArt* previousArt = g_art;
    g_art = nullptr;
#endif
    g_texture = nextTexture;
    g_height = nextHeight;
    g_margin = nextMargin;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!applyFilter(g_pictureFilter)) {
        // The previously proven legacy texture permits a no-allocation return.
        if (!entering && SDL_SetTextureScaleMode(g_texture,SDL_SCALEMODE_NEAREST)) {
            g_effectiveFilter = g_fallbackFilter = GraphicsFilter::Nearest;
        } else {
            g_texture = previous;
            g_height = oldHeight;
            g_margin = oldMargin;
#ifdef HOMM3_PIXEL_ART
            g_art = previousArt;
#endif
            SDL_SetRenderLogicalPresentation(g_renderer,oldWidth,oldHeight,SDL_LOGICAL_PRESENTATION_LETTERBOX);
            if (entering) SDL_DestroyTexture(nextTexture);
            return false;
        }
    }
#else
    SDL_SetTextureScaleMode(g_texture, system::kWindow.scaling);
#ifdef HOMM3_PIXEL_ART
    g_art = makePixelArt(g_renderer,width(),height());
#endif
#endif
#ifdef HOMM3_PIXEL_ART
    destroyPixelArt(previousArt);
#endif
    if (entering) {
        g_legacyTexture = previous;
        g_legacyMargin=oldMargin;
        g_legacyScreen.swap(g_screen);
        g_screen.swap(larger);
    } else {
        // Reuse the preserved old allocation; no resize allocation needed.
        centerCopy(g_screen,oldWidth,oldHeight,g_legacyScreen,nextWidth,nextHeight);
        g_screen.swap(g_legacyScreen);
        std::vector<std::uint16_t>().swap(g_legacyScreen);
        g_legacyTexture = nullptr;
        g_legacyMargin=0;
        SDL_DestroyTexture(previous);
    }
    // A tap or wheel queued under the previous geometry must not activate
    // the new menu. Retain close/focus/key events, release any focus-held
    // key, discard old pointer events and cancel touch gestures.
    focus::resetCanvas([](const ReplayAction& action) { toGame(action); });
    touch::resetCanvas();
    controls::comeBackFromKeyboard();
    const auto oldPointerEvent = [](const InputEvent& e) {
        return e.kind == inputPointerMove || e.kind == inputPointerWheel
            || e.kind == inputLeftDown || e.kind == inputLeftUp
            || e.kind == inputRightDown || e.kind == inputRightUp;
    };
    g_events.erase(std::remove_if(g_events.begin(),g_events.end(),oldPointerEvent),g_events.end());
    if (g_recording) {
        auto& events = g_recording->pending;
        events.erase(std::remove_if(events.begin(),events.end(),[](const ReplayAction& a) {
            using Kind = ReplayAction::Kind;
            return a.kind == Kind::Move || a.kind == Kind::Wheel || a.kind == Kind::LeftDown
                || a.kind == Kind::LeftUp || a.kind == Kind::RightDown || a.kind == Kind::RightUp
                || a.kind == Kind::Scroll || a.kind == Kind::Drag || a.kind == Kind::Zoom
                || a.kind == Kind::ScrollEnd || a.kind == Kind::MouseAway || a.kind == Kind::MouseHome;
        }),events.end());
    }
    SDL_FlushEvents(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_WHEEL);
    SDL_FlushEvents(SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_CANCELED);
    g_fingers.clear();
    float mouseX=0,mouseY=0;
    g_suppressedMouseButtons = SDL_GetMouseState(&mouseX,&mouseY);
    if (!g_replay && SDL_GetMouseFocus()==g_window) {
        float x=0,y=0;
        if (SDL_RenderCoordinatesFromWindow(g_renderer,mouseX+0.5f,mouseY+0.5f,&x,&y)) {
            g_pointer.x=std::clamp(static_cast<i32>(SDL_floorf(x)),0,width()-1)-margin();
            g_pointer.y=static_cast<i32>(SDL_floorf(y));
        }
    }
    g_pointer.x = std::clamp(g_pointer.x,-margin(),kGameWidth+margin()-1);
    g_pointer.y = std::clamp(g_pointer.y,0,height()-1);
    g_dirty = true;
    g_exposed = true;
    g_changedPixels = 0;
    g_performanceContextDirty = true;
    host::log("screen %dx%d",width(),height());
    return true;
}

void takeMargin()
{
    if (!marginWaits())
        return;
    g_margin = g_wantedMargin;
    g_screen.assign(static_cast<std::size_t>(width()) * height(), 0);
    if (g_renderer)
        showWidth();
    host::log("screen %dx%d", width(), height());
}

std::uint16_t* screen()
{
    return g_screen.data();
}

i32 screenPitch()
{
    return width() * 2;
}

bool open(const char* title, bool fullscreen)
{
    if (g_window)
        return true;
    const bool fills = fullscreen && !g_replay
        && system::kWindow.fullScreen == system::FullScreen::ByGame;
    const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | system::kWindow.flags
        | (fills ? SDL_WINDOW_FULLSCREEN : 0);
    SDL_Rect bounds;
    const bool known = SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &bounds);
    if (const std::optional<i32> fixed = fixedMargin())
        g_wantedMargin = *fixed;
    // A console's window has the size of the display from the start.
    else if (known && (flags & SDL_WINDOW_FULLSCREEN))
        g_wantedMargin = marginFor(bounds.w, bounds.h);
    if (g_replay) {
        for (const ReplayAction& action : g_replay->actions) {
            if (action.kind == ReplayAction::Kind::Screen && action.time == 0)
                g_wantedMargin = marginOfWidth(action.width);
        }
    }
    if (!SDL_CreateWindowAndRenderer(title, kGameWidth + 2 * g_wantedMargin,
                                     kHeight, flags, &g_window, &g_renderer)) {
        host::report("window", "SDL_CreateWindowAndRenderer: %s", SDL_GetError());
        return false;
    }
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    g_cameraPeriodCheckedAt = 0;
#endif
    // The game draws nothing before the display has its last shape. A Mac takes
    // its time to fill the screen, and keeps the strip beside the camera:
    //
    //     display 1728 x 1117   ->  928
    //     what the game gets    ->  956
    if (fills) {
        SDL_RenderClear(g_renderer);
        SDL_RenderPresent(g_renderer);
        SDL_SyncWindow(g_window);
        i32 w;
        i32 h;
        if (!fixedMargin() && SDL_GetRenderOutputSize(g_renderer, &w, &h))
            g_wantedMargin = marginFor(w, h);
    }
    takeMargin();
    if (g_recording && !g_recording->cameraPeriodWritten) {
        // Freeze the display period before any camera movement and keep
        // it in time-zero metadata. A replay of an older script uses 8ms;
        // re-recording it makes that default explicit without changing it.
        g_sessionCameraPeriodUs = platform::cameraFramePeriodUs();
        ReplayAction camera;
        camera.kind = ReplayAction::Kind::CameraPeriod;
        camera.periodUs = g_sessionCameraPeriodUs;
        recordLine(*g_recording, formatAction(camera));
        g_recording->cameraPeriodWritten = true;
    }
    if (g_recording && !g_replay) {
        ReplayAction action;
        action.kind = ReplayAction::Kind::Screen;
        action.width = width();
        recordLine(*g_recording, formatAction(action));
    }
    host::log("window %s, screen %dx%d, renderer %s",
              fills ? "full screen" : "in a frame", width(), kHeight,
              SDL_GetRendererName(g_renderer));
    // A full-screen game keeps the pointer on its screen; SDL lets it go while
    // the window has no focus.
    SDL_SetWindowMouseGrab(g_window, fills);
    return showWidth();
}

void setFullscreen(bool fullscreen)
{
    if (!g_window || g_replay || system::kWindow.fullScreen != system::FullScreen::ByGame)
        return;
    if (!SDL_SetWindowFullscreen(g_window, fullscreen))
        host::report("full screen", "%s: %s", fullscreen ? "on" : "off", SDL_GetError());
    SDL_SetWindowMouseGrab(g_window, fullscreen);
}

bool minimized()
{
    return g_minimized;
}

void restore()
{
    if (g_window && !SDL_RestoreWindow(g_window))
        host::log("SDL_RestoreWindow: %s", SDL_GetError());
}

void raise()
{
    if (g_window && !SDL_RaiseWindow(g_window))
        host::log("SDL_RaiseWindow: %s", SDL_GetError());
}

void markDirty(i32 pixels)
{
    g_dirty = true;
    g_changedPixels += static_cast<std::uint64_t>(pixels);
    g_changedAt = SDL_GetTicksNS();
}

// With a person at the controls the screen goes to the window at most
// once per kPresentInterval of the host's time; a change since waits for
// the next idle pump after it, so that a game redrawing at every pump
// does not redraw the window as often. A replay presents at every pump
// with a change (see hostEvents).
const std::uint64_t kPresentInterval = 4000000;  // nanoseconds
std::uint64_t g_lastPresent = 0;

// What the player sees: the game's screen, and the frame around the focus.
const std::vector<std::uint16_t>& picture()
{
    if (!focus::hasFrame())
        return g_screen;
    static std::vector<std::uint16_t> framed;
    framed = g_screen;
    focus::drawFrame(framed);
    return framed;
}

// Where showing a picture waits for the display, each one takes a frame. The
// game draws the map and, once that is shown, the text and the pointer for the
// square that came under it. So small a change waits for the next map, which
// goes at once, or is shown alone near the end of the frame:
//
//     display   |                |                |
//     before    | map ----> show | text show      | map ----> show
//     now       | map ----> show | text  map ---> show
//
// While the map stands still there is no next one to wait for. The pointer then
// waits only a little, for its latest place, and has the rest of the frame to
// be drawn and shown in.
const std::uint64_t kNextPicture = 12000000;  // nanoseconds
const std::uint64_t kNextPointer = 4000000;
// So long after its last picture the map stands still.
const std::uint64_t kMapStands = 100000000;
std::uint64_t smallChange() { return static_cast<std::uint64_t>(kGameWidth) * height() / 4; }
std::uint64_t g_shownAt = 0;
std::uint64_t g_largeShownAt = 0;

// The game marks its screen as written also when it drew the same again, as the
// pointer over a map that moved. To show that takes a frame from the next one.
bool alreadyShown()
{
    static std::vector<std::uint16_t> shown;
    const std::vector<std::uint16_t>& now = picture();
    if (!std::exchange(g_exposed, false) && shown == now)
        return true;
    shown = now;
    return false;
}

bool isDue(std::uint64_t now)
{
    const std::uint64_t waits = now - g_largeShownAt < kMapStands ? kNextPicture : kNextPointer;
    if (g_changedPixels < smallChange() && !g_exposed && now - g_shownAt < waits)
        return false;
    if (!alreadyShown())
        return true;
    g_dirty = false;
    g_changedPixels = 0;
    return false;
}

bool drawScene(const std::uint16_t* pixels)
{
#ifdef HOMM3_PIXEL_ART
    if (g_art) {
        if (updatePixelArt(*g_art, pixels) && SDL_RenderClear(g_renderer) && drawPixelArt(*g_art))
            return true;
        host::log("picture shader failed; falling back to SDL texture scaling");
        destroyPixelArt(g_art);
        g_art = nullptr;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
        g_effectiveFilter = g_fallbackFilter;
        g_performanceContextDirty = true;
#endif
    }
#endif
    return SDL_UpdateTexture(g_texture, nullptr, pixels, screenPitch())
        && SDL_RenderClear(g_renderer)
        && SDL_RenderTexture(g_renderer, g_texture, nullptr, nullptr);
}

bool draw(const std::uint16_t* pixels)
{
    if (!drawScene(pixels)) return false;
    if (height()==kBattleHeight && !g_battlePass.draw(g_renderer,pixels,width(),margin())) {
        host::log("combat UI pass failed: %s",SDL_GetError());
        battlelayer::panel().clear();
        g_battlePass.close();
    }
    return true;
}

// Never pass a short CPU image to either SDL_UpdateTexture or GL upload.
// It is not legal to inspect picture() during a height transaction.
bool completePicture()
{
    return !g_heightTransition && g_screen.size()==static_cast<std::size_t>(width())*height();
}
bool drawForTest()
{
    return g_renderer && g_texture && completePicture()
        && draw(picture().data()) && SDL_FlushRenderer(g_renderer);
}

u64 lastPresentedPictureTime()
{
    return g_shownAt;
}

bool cameraFrameBatchActive()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    return g_cameraBatchDepth != 0;
#else
    return false;
#endif
}

void present()
{
    if (g_heightTransition || g_scenePresentationHeld || cameraFrameBatchActive())
        return;
    if (!g_dirty || !g_texture || host::currentTask() != host::kMainTask)
        return;
    if (!completePicture()) {
        host::report("screen geometry", "CPU picture size does not match source geometry");
        return;
    }
    if (!g_replay) {
        std::uint64_t now = SDL_GetTicksNS();
        if (now - g_lastPresent < kPresentInterval)
            return;
        if (system::kWindow.showing == system::Showing::WaitsForDisplay && !isDue(now))
            return;
        g_lastPresent = now;
    }
    g_dirty = false;
    std::int64_t before = trace::now();
    const bool profile = g_performance.enabled();
    if (profile && g_performanceContextDirty)
        describePerformance();
    const u64 perfStart = profile ? SDL_GetTicksNS() : 0;
    const bool drawn = draw(picture().data());
    const u64 submitted = profile ? SDL_GetTicksNS() : 0;
    const bool shown = drawn && SDL_RenderPresent(g_renderer);
    if (!shown)
        host::report("screen", "cannot be shown: %s", SDL_GetError());
    g_shownAt = SDL_GetTicksNS();
    if (profile && shown) {
        i32 filteredPixels = -1;
#ifdef HOMM3_PIXEL_ART
        if (g_art) filteredPixels = lastFsrFilteredPixels(*g_art);
#endif
        g_performance.frame(perfStart, submitted, g_shownAt, filteredPixels);
    }
    if (g_changedPixels >= smallChange())
        g_largeShownAt = g_shownAt;
    g_changedPixels = 0;
    if (system::pictureShown)
        system::pictureShown();
    trace::event("shown %d", static_cast<i32>(trace::now() - before));
}

const std::uint64_t kStanding = 4000000;  // nanoseconds

void presentStanding()
{
    if (g_heightTransition) return;
    if (!g_replay && host::currentTask() == host::kMainTask && focus::dropOldFrame())
        g_dirty = true;
    if (g_dirty && !g_replay && SDL_GetTicksNS() - g_changedAt >= kStanding)
        present();
}

namespace {

void traceInput(const InputEvent& event)
{
    if (!trace::on())
        return;
    switch (event.kind) {
    case inputPointerWheel: trace::event("in wheel %d %d %d", event.x, event.y, event.wheelSteps); break;
    case inputPointerMove: trace::event("in move %d %d", event.x, event.y); break;
    case inputLeftDown: trace::event("in left-down %d %d", event.x, event.y); break;
    case inputLeftUp: trace::event("in left-up %d %d", event.x, event.y); break;
    case inputRightDown: trace::event("in right-down %d %d", event.x, event.y); break;
    case inputRightUp: trace::event("in right-up %d %d", event.x, event.y); break;
    case inputKeyDown: trace::event("in key-down %d", static_cast<i32>(event.key)); break;
    case inputKeyUp: trace::event("in key-up %d", static_cast<i32>(event.key)); break;
    case inputFocusGained: trace::event("in focus 1"); break;
    case inputFocusLost: trace::event("in focus 0"); break;
    case inputMenuCommand:
    case inputClose: break;
    }
}

}

void showSystemCursor(bool visible)
{
    if (!g_sdlVideo)
        return;
    if (visible)
        SDL_ShowCursor();
    else
        SDL_HideCursor();
}

bool pollInput(InputEvent& event)
{
    if (g_events.empty()) {
        hostEvents();
        if (g_replay || g_recording) {
            std::uint32_t now = host::ticks() - g_replayStart;
            if (g_replay)
                runReplay(*g_replay, now);
            if (g_recording)
                runRecording(*g_recording, now);
        }
    }
    if (host::currentTask() == host::kMainTask) {
        if (g_events.empty())
            focus::keep(toGame);
        if (focus::followFrame())
            g_dirty = true;
    }
    if (g_events.empty())
        return false;
    event = g_events.front();
    g_events.pop_front();
    traceInput(event);
    return true;
}

void requestClose()
{
    InputEvent event = {};
    event.kind = inputClose;
    g_events.push_front(event);
}

bool saveScreen(const std::string& path)
{
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    const i32 rowBytes = width() * 3;
    const std::uint32_t imageBytes = rowBytes * height();
    u8 header[54] = { 'B', 'M' };
    auto put32 = [&](i32 at, std::uint32_t value) {
        for (i32 i = 0; i < 4; ++i)
            header[at + i] = static_cast<u8>(value >> (8 * i));
    };
    put32(2, 54 + imageBytes);
    put32(10, 54);
    put32(14, 40);
    put32(18, width());
    put32(22, height());
    header[26] = 1;
    header[28] = 24;
    put32(34, imageBytes);
    std::fwrite(header, 1, sizeof(header), file);
    std::vector<u8> row(rowBytes);
    const std::vector<std::uint16_t>& shown = picture();
    for (i32 y = height() - 1; y >= 0; --y) {
        const std::uint16_t* pixels = &shown[y * width()];
        for (i32 x = 0; x < width(); ++x) {
            std::uint16_t pixel = pixels[x];
            i32 r = (pixel >> 11) & 0x1f;
            i32 g = (pixel >> 5) & 0x3f;
            i32 b = pixel & 0x1f;
            row[x * 3 + 0] = static_cast<u8>((b << 3) | (b >> 2));
            row[x * 3 + 1] = static_cast<u8>((g << 2) | (g >> 4));
            row[x * 3 + 2] = static_cast<u8>((r << 3) | (r >> 2));
        }
        std::fwrite(row.data(), 1, row.size(), file);
    }
    return std::fclose(file) == 0;
}

}

// Input.h: the state that the events above leave.
bool platform::isModifierDown(Modifier modifier)
{
    switch (modifier) {
    case modifierShift: return window::g_shiftDown;
    case modifierControl: return window::g_controlDown;
    case modifierAlt: return window::g_altDown;
    }
    return false;
}

platform::ScreenPoint platform::pointerPosition()
{
    return window::g_pointer;
}

void platform::holdScenePresentation(bool held)
{
    window::g_scenePresentationHeld=held;
    if(!held) window::markDirty(window::width()*window::height());
}

bool platform::pointerOverWindow()
{
    return window::g_pointerOverWindow || window::g_replay || focusLeads;
}


bool platform::graphicsSettingsAvailable()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    return true;
#else
    return false;
#endif
}

platform::GraphicsFilter platform::graphicsFilter()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    return window::g_pictureFilter;
#else
    return GraphicsFilter::Nearest;
#endif
}

platform::GraphicsFilter platform::effectiveGraphicsFilter()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    return window::g_effectiveFilter;
#else
    return GraphicsFilter::Nearest;
#endif
}

platform::GraphicsFilterPreview::GraphicsFilterPreview()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!window::canPreview() || window::g_filterPreview)
        return;
    SDL_ScaleMode sampling;
    if (!SDL_GetTextureScaleMode(window::g_texture, &sampling))
        return;
    window::FilterPreviewState saved;
    saved.owner = this;
    saved.requested = window::g_pictureFilter;
    saved.effective = window::g_effectiveFilter;
    saved.fallback = window::g_fallbackFilter;
    saved.sampling = sampling;
    window::g_filterPreview = saved;
#endif
}

platform::GraphicsFilterPreview::~GraphicsFilterPreview()
{
    if (active())
        cancel();
}

bool platform::GraphicsFilterPreview::active() const
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    return window::g_filterPreview && window::g_filterPreview->owner == this;
#else
    return false;
#endif
}

bool platform::GraphicsFilterPreview::preview(GraphicsFilter filter)
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!active() || !window::canPreview() || !window::validFilter(filter))
        return false;
    auto& saved = *window::g_filterPreview;
    if (filter == window::g_pictureFilter) {
        saved.selected = true;
        return true;
    }
    if (filter == saved.requested) {
        const bool restored = window::restorePreview(saved);
        if (restored)
            saved.selected = true;
        return restored;
    }
    if (!SDL_FlushRenderer(window::g_renderer))
        return false;
    const bool firstChange = !saved.held;
    if (firstChange) {
        saved.originalArt = window::g_art;
        window::g_art = nullptr;
        saved.held = true;
    }
    if (!window::applyFilter(filter)) {
        if (firstChange)
            window::restorePreview(saved);
        return false;
    }
    saved.selected = true;
    window::describePerformance();
    return true;
#else
    (void)filter;
    return false;
#endif
}

bool platform::GraphicsFilterPreview::commit()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!active() || !window::canPreview())
        return false;
    if (!SDL_FlushRenderer(window::g_renderer)) {
        cancel();
        return false;
    }
    auto& saved = *window::g_filterPreview;
    if (saved.selected && !window::g_replay) {
        const i32 number = static_cast<i32>(window::g_pictureFilter);
        if (!writeNumberChecked(window::kGraphicsKey, "Picture filter", &number)) {
            cancel();
            return false;
        }
    }
    if (saved.held)
        window::destroyPixelArt(saved.originalArt);
    window::g_filterPreview.reset();
    return true;
#else
    return false;
#endif
}

bool platform::GraphicsFilterPreview::cancel()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!active())
        return true;
    if (!window::canPreview())
        return false;
    const bool restored = window::restorePreview(*window::g_filterPreview);
    window::g_filterPreview.reset();
    return restored;
#else
    return true;
#endif
}

bool platform::setGraphicsFilter(GraphicsFilter filter)
{
    GraphicsFilterPreview preview;
    return preview.preview(filter) && preview.commit();
}


i32 platform::graphicsWidthSetting()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!window::g_ignoreWidthOverride) {
        if (const char* value = std::getenv("HOMM3_SCREEN_WIDTH"); value && *value) {
            const i32 requested = std::atoi(value);
            if (window::validGraphicsWidth(requested))
                return requested;
        }
    }
    return window::g_graphicsWidth;
#else
    return 0;
#endif
}

bool platform::setGraphicsWidthSetting(i32 width)
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!window::validGraphicsWidth(width) || !window::g_renderer || window::g_filterPreview
        || host::currentTask() != host::kMainTask)
        return false;
    i32 target = window::marginOfWidth(width);
    if (width == 0 && !window::g_replay) {
        i32 w = 0, h = 0;
        if (!SDL_GetRenderOutputSize(window::g_renderer, &w, &h) || h <= 0)
            return false;
        target = window::marginFor(w, h);
    }
    // Do not post a resize or change the requested value until the disk
    // replacement has succeeded. Replay settings remain runtime-only.
    if (!window::g_replay && !writeNumberChecked(window::kGraphicsKey, "Source width", &width))
        return false;
    window::g_graphicsWidth = width;
    window::g_ignoreWidthOverride = true;
    if (!window::g_replay) {
        // The recorded Screen action is consumed by the usual window path;
        // adopting the margin remains subject to the game's modal guards.
        window::g_toldMargin = target;
        ReplayAction action;
        action.kind = ReplayAction::Kind::Screen;
        action.width = window::kGameWidth + 2 * target;
        window::hostInput(action);
    }
    return true;
#else
    (void)width;
    return false;
#endif
}


u32 platform::cameraFramePeriodUs()
{
    if (window::g_sessionCameraPeriodUs)
        return window::g_sessionCameraPeriodUs;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    if (!window::g_replay) {
        if (!window::g_window || host::currentTask() != host::kMainTask)
            return window::cameraPeriodForRefresh(0.0);

        // SDL returns the current display's precise fractional refresh when
        // available. Avoid polling it for every game-loop iteration.
        const u64 now = SDL_GetTicksNS();
        if (!window::g_cameraPeriodCheckedAt
            || now - window::g_cameraPeriodCheckedAt >= 1000000000ULL) {
            window::g_cameraPeriodCheckedAt = now;
            const SDL_DisplayID display = SDL_GetDisplayForWindow(window::g_window);
            const SDL_DisplayMode* mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
            double hz = 0.0;
            if (mode) {
                hz = mode->refresh_rate;
                if (mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0)
                    hz = static_cast<double>(mode->refresh_rate_numerator) / mode->refresh_rate_denominator;
            }
            window::g_cameraPeriodUs = window::cameraPeriodForRefresh(hz);
        }
        return window::g_cameraPeriodUs;
    }
#endif
    return 8000;
}

platform::CameraFrameBatch::CameraFrameBatch()
{
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    active = !window::g_replay && window::g_window
        && host::currentTask() == host::kMainTask;
    if (active)
        ++window::g_cameraBatchDepth;
#endif
}

platform::CameraFrameBatch::~CameraFrameBatch()
{
    if (!active)
        return;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    --window::g_cameraBatchDepth;
    // The next normal pump presents the complete dirty frame. Do not render
    // or call input callbacks from a destructor, including during unwind.
#endif
}

u64 platform::performanceClock()
{
    return window::g_performance.enabled() && host::currentTask()==host::kMainTask
        ? SDL_GetTicksNS() : 0;
}

void platform::noteMapDraw(u64 begin, i32 zoom)
{
    if (begin) window::g_performance.mapDraw(begin, SDL_GetTicksNS(), zoom);
}

void platform::noteCursorRendered()
{
    if (window::g_performance.enabled() && host::currentTask()==host::kMainTask)
        window::g_performance.cursorRendered();
}
