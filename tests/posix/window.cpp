// Opens the port's window on the host's own screen with a picture that
// shows whether it is right, and prints what the host made of it. It
// needs no game data. With 0 seconds it checks what the keys do to the focus
// (Platform/Focus.h). A person or a screenshot judges the picture:
//
//   +--------------------------+   red, green, blue and white corners of
//   |R            G            |   20x20 pixels, a frame one pixel wide,
//   |  | | || |||  color bars  |   lines one pixel apart and 32 bars that
//   |B            W            |   go from dark to light
//   +--------------------------+
//
//     homm3_window <seconds> [full]
#include "Platform/Focus.h"
#include "Platform/Input.h"
#include "Platform/Settings.h"
#include "Platform/Window.h"

#include "../../src/Platform/Host.h"
#include "../../src/Platform/Window.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

using platform::window::kHeight;

void fill(i32 left, i32 top, i32 width, i32 height, u16 color)
{
    for (i32 y = top; y < top + height; ++y) {
        u16* row = platform::window::screen() + y * platform::window::screenPitch() / 2;
        for (i32 x = left; x < left + width; ++x)
            row[x] = color;
    }
}

void drawPicture()
{
    const u16 white = 0xffff;
    const i32 kWidth = platform::window::width();
    fill(0, 0, kWidth, kHeight, white);
    fill(1, 1, kWidth - 2, kHeight - 2, 0x2104);
    fill(0, 0, 20, 20, 0xf800);
    fill(kWidth - 20, 0, 20, 20, 0x07e0);
    fill(0, kHeight - 20, 20, 20, 0x001f);
    fill(kWidth - 20, kHeight - 20, 20, 20, white);
    for (i32 x = 100; x < 300; x += 2)
        fill(x, 100, 1, 200, white);
    for (i32 y = 100; y < 300; y += 2)
        fill(320, y, 200, 1, white);
    for (i32 i = 0; i < 32; ++i) {
        fill(80 + i * 20, 340, 20, 40, static_cast<u16>(i << 11));
        fill(80 + i * 20, 380, 20, 40, static_cast<u16>(i << 6));
        fill(80 + i * 20, 420, 20, 40, static_cast<u16>(i));
        fill(80 + i * 20, 460, 20, 40, static_cast<u16>(i << 11 | i << 6 | i));
    }
    platform::window::markDirty(platform::window::width() * platform::window::kHeight);
}

// What reached the game: "m" a move, "L" and "l" the left button down and up,
// "R" and "r" are right-button events with coordinates;
// "K" and "k" a key down and up with its number.
std::string g_got;

std::string pump()
{
    SDL_Delay(2);  // the host's events are read once in a millisecond
    g_got.clear();
    platform::InputEvent event;
    while (platform::nextInput(event)) {
        const std::string key = std::to_string(event.key) + ' ';
        if (event.kind == platform::inputPointerMove)
            g_got += "m ";
        else if (event.kind == platform::inputPointerWheel)
            g_got += "w" + std::to_string(event.x) + "," + std::to_string(event.y)
                + "," + std::to_string(event.wheelSteps) + ' ';
        else if (event.kind == platform::inputLeftDown)
            g_got += "L ";
        else if (event.kind == platform::inputLeftUp)
            g_got += "l ";
        else if (event.kind == platform::inputRightDown || event.kind == platform::inputRightUp)
            g_got += std::string(event.kind == platform::inputRightDown ? "R" : "r")
                + std::to_string(event.x) + "," + std::to_string(event.y) + ' ';
        else if (event.kind == platform::inputKeyDown)
            g_got += "K" + key;
        else if (event.kind == platform::inputKeyUp)
            g_got += "k" + key;
    }
    return g_got;
}

// --- The focus, in a window of three things side by side -------------------------

//     [0]  [1]  [2: a list]
i32 g_place = 0;
bool g_open = true;
bool g_typing = false;

platform::FocusStep stepTo(i32 place)
{
    platform::FocusStep step;
    step.taken = g_open;
    g_place = (place + 3) % 3;
    step.x = 100 + 200 * g_place;
    step.y = 50;
    return step;
}

platform::FocusFrame frameNow()
{
    platform::FocusFrame frame;
    frame.exists = frame.shown = g_open;
    frame.x = 80 + 200 * g_place;
    frame.y = 40;
    frame.width = 40;
    frame.height = 20;
    return frame;
}

void offerFocus()
{
    platform::focusStep = [](i32 dx, i32 dy) {
        platform::FocusStep step = stepTo(g_place + dx);
        step.key = dy != 0 && g_place == 2;
        return step;
    };
    platform::focusNext = [](i32 way) { return stepTo(g_place + way); };
    platform::keepFocus = [](i32 x, i32) {
        platform::FocusStep step = stepTo(g_place);
        step.taken = g_open && x != step.x;
        return step;
    };
    platform::focusPress = [] {
        platform::FocusPress press;
        press.taken = g_open;
        press.key = g_place == 2 ? "Return" : nullptr;
        return press;
    };
    platform::fieldTakes = [](platform::FieldKey) { return g_typing; };
    platform::focusFrame = frameNow;
}

void giveKey(SDL_Scancode scancode, bool down, bool repeat = false)
{
    SDL_Event event = {};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = scancode;
    event.key.key = SDL_GetKeyFromScancode(scancode, SDL_KMOD_NONE, false);
    event.key.down = down;
    event.key.repeat = repeat;
    SDL_PushEvent(&event);
}

std::string press(SDL_Scancode scancode)
{
    giveKey(scancode, true);
    std::string got = pump();
    giveKey(scancode, false);
    return got + pump();
}

std::string moveMouse(float x, float y)
{
    SDL_Event event = {};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = x;
    event.motion.y = y;
    SDL_PushEvent(&event);
    return pump();
}

std::string mouseButton(float x,float y,bool down,u8 button=SDL_BUTTON_RIGHT)
{
    SDL_Event event={};
    event.type=down?SDL_EVENT_MOUSE_BUTTON_DOWN:SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button=button;
    event.button.down=down;
    event.button.x=x;
    event.button.y=y;
    SDL_PushEvent(&event);
    return pump();
}

std::string wheelMouse(float x, float y, float dx, float dy, SDL_MouseWheelDirection direction)
{
    SDL_Event event = {};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.mouse_x = x;
    event.wheel.mouse_y = y;
    event.wheel.x = dx;
    event.wheel.y = dy;
    event.wheel.direction = direction;
    SDL_PushEvent(&event);
    return pump();
}

std::string shown(const std::string& folder)
{
    const std::string path = folder + "/homm3-window.bmp";
    if (!platform::window::saveScreen(path))
        return "";
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

i32 g_wrong = 0;

void check(bool right, const char* what, const std::string& got = "")
{
    if (right)
        return;
    std::fprintf(stderr, "%s; the game got \"%s\"\n", what, got.c_str());
    ++g_wrong;
}

void expect(const std::string& got, const char* wanted, const char* what)
{
    check(got == wanted, what, got);
}

bool mouseAt(i32 x, i32 y)
{
    const platform::ScreenPoint now = platform::pointerPosition();
    return now.x == x && now.y == y;
}

void checkFocus(const std::string& folder)
{
    offerFocus();
    moveMouse(400, 300);
    const std::string plain = shown(folder);

    expect(press(SDL_SCANCODE_RIGHT), "K77 k77 ", "before Tab an arrow is the game's key");
    expect(press(SDL_SCANCODE_RETURN), "K28 k28 ", "before Tab Return is the game's key");
    check(shown(folder) == plain, "before Tab there is no frame");
    g_typing = true;
    expect(press(SDL_SCANCODE_TAB), "K15 k15 ", "a field that goes on with Tab keeps it");
    g_typing = false;

    expect(press(SDL_SCANCODE_TAB), "m ", "Tab moves the mouse to the focus");
    check(platform::focusLeads && mouseAt(100, 50), "Tab lets the focus lead");
    check(platform::drawnPointer.held && platform::drawnPointer.x == 400 && platform::drawnPointer.y == 300,
          "the drawn pointer stays");
    check(shown(folder) != plain, "the focus has a frame");

    expect(press(SDL_SCANCODE_RIGHT), "m ", "an arrow moves the focus");
    check(mouseAt(300, 50), "to the right");
    expect(press(SDL_SCANCODE_SPACE), "L l ", "Space clicks");
    giveKey(SDL_SCANCODE_RETURN, true);
    expect(pump(), "L ", "Return presses the button");
    giveKey(SDL_SCANCODE_RETURN, true, true);
    giveKey(SDL_SCANCODE_RIGHT, true);
    giveKey(SDL_SCANCODE_RIGHT, false);
    expect(pump(), "", "nothing moves or repeats while it is down");
    giveKey(SDL_SCANCODE_RETURN, false);
    expect(pump(), "l ", "and releases it");

    expect(press(SDL_SCANCODE_TAB), "m ", "Tab goes on");
    check(mouseAt(500, 50), "to the list");
    expect(press(SDL_SCANCODE_DOWN), "K80 k80 ", "a list gets its arrow key");
    expect(press(SDL_SCANCODE_RETURN), "K28 k28 ", "what is chosen gets the key that answers");
    expect(press(SDL_SCANCODE_ESCAPE), "K1 k1 ", "other keys stay the game's");
    g_typing = true;
    expect(press(SDL_SCANCODE_SPACE), "K57 k57 ", "a field takes Space");
    expect(press(SDL_SCANCODE_LEFT), "K75 k75 ", "and the arrows for its caret");
    g_typing = false;
    giveKey(SDL_SCANCODE_LSHIFT, true);
    pump();
    expect(press(SDL_SCANCODE_TAB), "m ", "Shift and Tab go back");
    check(mouseAt(300, 50), "to the one before");
    giveKey(SDL_SCANCODE_LSHIFT, false);
    pump();

    // Held, the focus goes slower than the keyboard repeats.
    giveKey(SDL_SCANCODE_LEFT, true);
    pump();
    giveKey(SDL_SCANCODE_LEFT, true, true);
    expect(pump(), "", "a repeated step waits");
    // The window closes meanwhile. The mouse returns to the pointer, and the
    // game sees nothing of the key.
    g_open = false;
    expect(pump(), "m ", "without a focus the mouse returns");
    check(mouseAt(400, 300) && !platform::drawnPointer.held, "to the drawn pointer");
    check(shown(folder) == plain, "a window that closes takes its frame along");
    giveKey(SDL_SCANCODE_LEFT, true, true);
    giveKey(SDL_SCANCODE_LEFT, false);
    expect(pump(), "", "a key stays with the focus until its release");
    // And the other way round.
    giveKey(SDL_SCANCODE_DOWN, true);
    expect(pump(), "K80 ", "without a focus an arrow is the game's key");
    g_open = true;
    expect(pump(), "m ", "a window that opens has a focus");
    giveKey(SDL_SCANCODE_DOWN, true, true);
    giveKey(SDL_SCANCODE_DOWN, false);
    expect(pump(), "K80 k80 ", "a key stays with the game until its release");

    // A game that is busy asks for no input.
    check(shown(folder) != plain, "the new focus has a frame");
    platform::focusEnded = true;
    platform::window::presentStanding();
    check(shown(folder) == plain, "a closed window's frame goes at once");
    pump();
    SDL_Delay(60);
    platform::window::presentStanding();
    check(shown(folder) == plain, "a busy game's frame goes after a while");
    pump();

    moveMouse(400, 300);
    check(platform::focusLeads, "a mouse that has not moved changes nothing");
    expect(moveMouse(410, 300), "m ", "the mouse moves");
    check(!platform::focusLeads && !platform::drawnPointer.held && mouseAt(410, 300), "and leads again");
    check(shown(folder) == plain, "without a frame");
    expect(press(SDL_SCANCODE_RIGHT), "K77 k77 ", "and an arrow is the game's key again");

    platform::arrowsLead = [] { return true; };
    expect(press(SDL_SCANCODE_RETURN), "K28 k28 ", "in a choice Return is still the game's key");
    g_place = 0;
    expect(press(SDL_SCANCODE_RIGHT), "m m ", "but an arrow gives it the focus and moves on");
    check(platform::focusLeads && mouseAt(300, 50), "to the next of the choice");
    expect(moveMouse(420, 300), "m ", "the mouse leads again");
    platform::arrowsLead = nullptr;

    // The battlefield, with places but no focus. Of its own keys it loses only
    // the arrows and Return, and those not before left or right.
    g_open = false;
    platform::arrowsPoint = [] { return true; };
    platform::focusStep = [](i32 dx, i32 dy) {
        platform::FocusStep step;
        step.taken = step.pointer = true;
        step.x = 420 + 44 * dx;
        step.y = 300 + 42 * dy;
        return step;
    };
    platform::focusPress = [] {
        platform::FocusPress press;
        press.taken = true;
        return press;
    };
    expect(press(SDL_SCANCODE_TAB), "K15 k15 ", "Tab is the battle's key");
    expect(press(SDL_SCANCODE_UP), "K72 k72 ", "up is, until left or right begins");
    expect(press(SDL_SCANCODE_RETURN), "K28 k28 ", "and so is Return");
    expect(press(SDL_SCANCODE_RIGHT), "m ", "right goes to a hex");
    check(platform::focusLeads && mouseAt(464, 300) && !platform::drawnPointer.held, "with the pointer");
    expect(pump(), "", "where it stays");
    expect(press(SDL_SCANCODE_UP), "m ", "then up does, too");
    check(mouseAt(420, 258), "to the hex above");
    expect(press(SDL_SCANCODE_RETURN), "L l ", "Return clicks there");
    expect(press(SDL_SCANCODE_SPACE), "K57 k57 ", "Space is still the battle's key");
    expect(press(SDL_SCANCODE_TAB), "K15 k15 ", "and Tab");
    expect(moveMouse(430, 300), "m ", "the mouse leads again");
    expect(press(SDL_SCANCODE_UP), "K72 k72 ", "and up is the battle's key again");
    platform::arrowsPoint = nullptr;
    platform::focusStep = nullptr;
    platform::focusNext = nullptr;
    platform::keepFocus = nullptr;
    platform::focusPress = nullptr;
    platform::fieldTakes = nullptr;
    platform::focusFrame = nullptr;
    expect(press(SDL_SCANCODE_TAB), "K15 k15 ", "a game without windows keeps Tab");
}

// A window of another shape asks for another width, which the screen has only
// once the game takes it.
bool followsItsShape(SDL_Window* window)
{
    using namespace platform::window;
    if (!HOMM3_WIDE_SCREEN)
        return marginFor(1280, 720) == 0 && marginOfWidth(1064) == 0 && !marginWaits() && width() == 800;
    if (marginFor(1440, 1080) != 0 || marginFor(1280, 720) != 132 || marginFor(1728, 1080) != 80
        || marginFor(600, 900) != 0 || marginFor(5120, 1440) != kMostMargin)
        return false;
    const i32 before = width();
    const auto rests = [] {
        const Uint64 end = SDL_GetTicks() + 400;
        while (SDL_GetTicks() < end) {
            platform::InputEvent event;
            platform::nextInput(event);
            SDL_Delay(2);
        }
    };
    SDL_SetWindowSize(window, 960, 540);
    rests();
    if (!marginWaits() || width() != before)
        return false;
    takeMargin();
    if (width() != 1064 || screenPitch() != 2 * 1064 || marginWaits())
        return false;
    SDL_SetWindowSize(window, 800, 600);
    rests();
    takeMargin();
    return width() == 800;
}

}

i32 main(i32 argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "homm3_window <seconds> [full]\n");
        return 2;
    }
    const std::string folder = std::filesystem::temp_directory_path().string();
    setenv("HOMM3_DATA", folder.c_str(), 1);
    setenv("HOMM3_USER_DATA", (folder + "/homm3-window").c_str(), 1);
    setenv("HOMM3_INPUT_RECORD", "off", 1);
    unsetenv("HOMM3_INPUT_REPLAY");
    if (!platform::host::startup())
        return 1;
    platform::WindowSetup setup = {};
    setup.title = "homm3_window";
    setup.fullScreen = argc > 2 && std::strcmp(argv[2], "full") == 0;
    if (!platform::openWindow(setup))
        return 1;
    // A camera step batches its own writes only, with nested scopes
    // restored on ordinary exit. It never alters the cursor's cadence.
    check(!platform::window::cameraFrameBatchActive(), "no camera batch outside a step");
    {
        platform::CameraFrameBatch outer;
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
        check(platform::window::cameraFrameBatchActive(), "live desktop camera batch entered");
#else
        check(!platform::window::cameraFrameBatchActive(), "other platforms keep presentation order");
#endif
        {
            platform::CameraFrameBatch nested;
        }
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
        check(platform::window::cameraFrameBatchActive(), "outer camera batch still active");
#endif
    }
    check(!platform::window::cameraFrameBatchActive(), "camera batch exited");
#ifdef HOMM3_DESKTOP_GRAPHICS_FILTER
    // A real dirty frontbuffer write cannot present while the batch is
    // held, even after both the normal interval and standing interval pass.
    // Releasing the scope preserves the dirty frame for the next pump.
    SDL_Delay(6);
    platform::window::present();
    const u64 beforeBatch = platform::window::lastPresentedPictureTime();
    {
        platform::CameraFrameBatch batch;
        platform::window::screen()[0] ^= 0xffff;
        platform::window::markDirty(1);
        SDL_Delay(6);
        platform::window::present();
        platform::window::presentStanding();
        check(platform::window::lastPresentedPictureTime() == beforeBatch,
              "a dirty camera frame is not presented mid-step");
    }
    check(platform::window::lastPresentedPictureTime() == beforeBatch,
          "batch release does not render in its destructor");
    platform::window::present();
    check(platform::window::lastPresentedPictureTime() > beforeBatch,
          "the next pump still presents a dirty camera frame");
#endif
    const u32 period = platform::cameraFramePeriodUs();
    check(period >= 8000 && period <= 20050, "camera period is bounded, including nominal 50Hz");
    drawPicture();

    const Uint64 end = SDL_GetTicks() + static_cast<Uint64>(std::atoi(argv[1])) * 1000;
    platform::InputEvent event;
    do {
        platform::nextInput(event);
    } while (SDL_GetTicks() < end);
    // A person's own mouse and keys would get in between.
    if (std::atoi(argv[1]) == 0) {
        checkFocus(folder);
        expect(wheelMouse(400, 300, 0, 1, SDL_MOUSEWHEEL_NORMAL),
               "w400,300,1 ", "wheel up is not a click or a move");
        expect(wheelMouse(400, 300, 0, 2, SDL_MOUSEWHEEL_FLIPPED),
               "w400,300,-2 ", "a flipped wheel reverses its steps");
        expect(wheelMouse(400, 300, 1, 0, SDL_MOUSEWHEEL_NORMAL),
               "", "horizontal wheel motion is not a zoom");
        // Raw SDL input preserves the precise LMB gesture sequence. The
        // executive, not SDL, decides whether it is a click or camera pan.
        moveMouse(400,300);
        expect(mouseButton(400,300,true,SDL_BUTTON_LEFT),"L ","LMB down");
        expect(moveMouse(402,301),"m ","subthreshold left-button movement");
        expect(moveMouse(450,340),"m ","LMB drag movement");
        expect(mouseButton(453,342,false,SDL_BUTTON_LEFT),"m l ","LMB up retains final displacement");
        moveMouse(400,300);
        for (int click=0;click<2;++click) {
            expect(mouseButton(400,300,true,SDL_BUTTON_LEFT),"L ","ordinary LMB down");
            expect(mouseButton(400,300,false,SDL_BUTTON_LEFT),"l ","ordinary LMB up");
        }
        expect(mouseButton(400,300,true),"R400,300 ","RMB down delivered immediately");
        expect(mouseButton(400,300,false),"r400,300 ","RMB original release");
        if (g_wrong)
            return 1;
    }

    i32 count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    if (count != 1) {
        std::fprintf(stderr, "%d windows instead of one\n", count);
        return 1;
    }
    if (!setup.fullScreen && !followsItsShape(windows[0])) {
        std::fprintf(stderr, "the screen does not follow the window's shape\n");
        return 1;
    }
    if (std::atoi(argv[1]) == 0 && platform::graphicsSettingsAvailable()) {
        using platform::GraphicsFilter;
        check(platform::setGraphicsFilter(GraphicsFilter::Nearest)
              && platform::graphicsFilter() == GraphicsFilter::Nearest
              && platform::effectiveGraphicsFilter() == GraphicsFilter::Nearest,
              "graphics settings: switch immediately to nearest");
        drawPicture();
        platform::window::presentStanding();
        check(platform::setGraphicsFilter(GraphicsFilter::Linear)
              && platform::effectiveGraphicsFilter() == GraphicsFilter::Linear,
              "graphics settings: switch immediately to linear");
        drawPicture();
        platform::window::presentStanding();
        platform::Settings settings;
        bool read = platform::openSettingsToRead(
            "Software\\New World Computing\\Heroes III Complete\\New World", &settings);
        i32 saved = -1;
        if (read) {
            u32 size = sizeof(saved);
            read = platform::readSetting(settings, "Picture filter", &saved, &size)
                && size == sizeof(saved);
            platform::closeSettings(settings);
        }
        check(read && saved == static_cast<i32>(GraphicsFilter::Linear),
              "graphics settings: filter persisted");
        check(!platform::setGraphicsFilter(static_cast<GraphicsFilter>(99))
              && platform::graphicsFilter() == GraphicsFilter::Linear,
              "graphics settings: invalid filter rejected");

        const std::filesystem::path registry = std::filesystem::path(platform::host::userRoot()) / "registry.reg";
        const auto savedBytes = [&] {
            std::ifstream file(registry, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(file), {});
        };
        const auto storedFilter = [] {
            platform::Settings key;
            i32 filter = -1;
            if (platform::openSettingsToRead(
                    "Software\\New World Computing\\Heroes III Complete\\New World", &key)) {
                u32 size = sizeof(filter);
                if (!platform::readSetting(key, "Picture filter", &filter, &size) || size != sizeof(filter))
                    filter = -1;
                platform::closeSettings(key);
            }
            return filter;
        };
        const std::string linearSaved = savedBytes();
        {
            platform::GraphicsFilterPreview preview;
            check(preview.active() && preview.preview(GraphicsFilter::Nearest)
                  && platform::graphicsFilter() == GraphicsFilter::Nearest
                  && platform::effectiveGraphicsFilter() == GraphicsFilter::Nearest,
                  "graphics preview switches the live runtime filter");
            check(storedFilter() == static_cast<i32>(GraphicsFilter::Linear)
                  && savedBytes() == linearSaved,
                  "preview does not modify saved preferences");
            platform::GraphicsFilterPreview nested;
            check(!nested.active() && !platform::setGraphicsFilter(GraphicsFilter::Fsr)
                  && !platform::setGraphicsWidthSetting(960),
                  "nested preview, immediate persist and width change blocked");
            check(!preview.preview(static_cast<GraphicsFilter>(99))
                  && platform::graphicsFilter() == GraphicsFilter::Nearest,
                  "invalid preview leaves current preview untouched");
            drawPicture();
            SDL_Delay(6);
            platform::window::present();
            check(preview.cancel() && !preview.active()
                  && platform::graphicsFilter() == GraphicsFilter::Linear
                  && platform::effectiveGraphicsFilter() == GraphicsFilter::Linear
                  && savedBytes() == linearSaved,
                  "cancel restores requested/effective filter without any write");
        }
        {
            platform::GraphicsFilterPreview accepted;
            check(accepted.active() && accepted.preview(GraphicsFilter::Nearest)
                  && savedBytes() == linearSaved && accepted.commit() && !accepted.active(),
                  "accept commits the active preview only");
            check(storedFilter() == static_cast<i32>(GraphicsFilter::Nearest),
                  "accepted preview persisted");
        }
        check(platform::setGraphicsFilter(GraphicsFilter::Fsr)
              && platform::graphicsFilter() == GraphicsFilter::Fsr,
              "graphics settings: restore FSR request, allowing fallback");
        drawPicture();
        platform::window::presentStanding();

        // The previous effective path might be an actual FSR shader or a
        // native fallback. Either must be restored exactly by an early exit.
        const GraphicsFilter fsrEffective = platform::effectiveGraphicsFilter();
        const std::string fsrSaved = savedBytes();
        {
            platform::GraphicsFilterPreview preview;
            check(preview.active() && preview.preview(GraphicsFilter::Nearest),
                  "preview away from FSR");
            drawPicture();
            platform::window::screen()[100] ^= 0xffff;
            platform::window::markDirty(1);
            SDL_Delay(6);
            platform::window::present();
            check(preview.preview(GraphicsFilter::Fsr)
                  && platform::effectiveGraphicsFilter() == fsrEffective,
                  "returning to original request restores original effective path");
            SDL_Delay(6);
            platform::window::present();
            check(preview.preview(GraphicsFilter::Linear), "preview another path");
            platform::window::screen()[120] ^= 0xffff;
            platform::window::markDirty(1);
            // Implicit cancellation simulates an exception or network close.
        }
        drawPicture();
        SDL_Delay(6);
        platform::window::present();
        check(platform::graphicsFilter() == GraphicsFilter::Fsr
              && platform::effectiveGraphicsFilter() == fsrEffective && savedBytes() == fsrSaved,
              "destructor restores the original shader/fallback and preferences");

        // Force an actual atomic settings write failure without touching
        // the old registry. The in-memory value and pending width must
        // likewise remain the original ones, not merely report success.
        const std::filesystem::path obstruction = registry.string() + ".new";
        std::error_code fileError;
        std::filesystem::remove(obstruction, fileError);
        fileError.clear();
        const bool blocked = std::filesystem::create_directory(obstruction, fileError);
        check(blocked && !fileError, "block the temporary settings file");
        if (blocked) {
            {
                platform::GraphicsFilterPreview preview;
                check(preview.active() && preview.preview(GraphicsFilter::Nearest)
                      && !preview.commit() && !preview.active(),
                      "failed filter save rolls back and reports failure");
                check(platform::graphicsFilter() == GraphicsFilter::Fsr
                      && platform::effectiveGraphicsFilter() == fsrEffective
                      && storedFilter() == static_cast<i32>(GraphicsFilter::Fsr)
                      && savedBytes() == fsrSaved,
                      "failed save restores renderer and retains disk/in-memory preferences");
            }
#if HOMM3_WIDE_SCREEN
            const i32 widthBefore = platform::graphicsWidthSetting();
            const i32 sourceBefore = platform::window::width();
            const bool pendingBefore = platform::windowMarginWaits();
            check(!platform::setGraphicsWidthSetting(widthBefore == 960 ? 800 : 960)
                  && platform::graphicsWidthSetting() == widthBefore
                  && platform::window::width() == sourceBefore
                  && platform::windowMarginWaits() == pendingBefore
                  && savedBytes() == fsrSaved,
                  "failed width save neither posts nor applies a source-size change");
#endif
            std::filesystem::remove(obstruction, fileError);
        }
#if HOMM3_WIDE_SCREEN
        const i32 before = platform::window::width();
        check(platform::setGraphicsWidthSetting(960)
              && platform::graphicsWidthSetting() == 960
              && platform::window::width() == before,
              "graphics settings: width remains unchanged until safe fit");
        {
            platform::GraphicsFilterPreview held;
            check(held.active() && !platform::windowMarginWaits(),
                  "pending source resize waits outside an active preview");
            platform::takeWindowMargin();
            check(platform::window::width() == before, "preview retains source-sized shaders");
        }
        check(platform::windowMarginWaits(), "pending resize becomes visible after preview");
        platform::takeWindowMargin();
        check(platform::window::width() == 960,
              "graphics settings: fixed 960x600 applied");
        read = platform::openSettingsToRead(
            "Software\\New World Computing\\Heroes III Complete\\New World", &settings);
        saved = -1;
        if (read) {
            u32 size = sizeof(saved);
            read = platform::readSetting(settings, "Source width", &saved, &size)
                && size == sizeof(saved);
            platform::closeSettings(settings);
        }
        check(read && saved == 960, "graphics settings: width persisted");
        check(!platform::setGraphicsWidthSetting(1062) && platform::graphicsWidthSetting() == 960,
              "graphics settings: unsupported width rejected");
        check(platform::setGraphicsWidthSetting(0), "graphics settings: restore automatic width");
        platform::takeWindowMargin();
        check(platform::window::width() == before && platform::graphicsWidthSetting() == 0,
              "graphics settings: automatic width restored");
        drawPicture();
        platform::window::presentStanding();
#endif
        if (g_wrong)
            return 1;
    }
    i32 width = 0, height = 0, pixelWidth = 0, pixelHeight = 0;
    SDL_GetWindowSize(windows[0], &width, &height);
    SDL_GetWindowSizeInPixels(windows[0], &pixelWidth, &pixelHeight);
    std::printf("%s: window %dx%d, %dx%d pixels, driver %s, renderer %s\n", SDL_GetPlatform(),
                width, height, pixelWidth, pixelHeight, SDL_GetCurrentVideoDriver(),
                SDL_GetRendererName(SDL_GetRenderer(windows[0])));
    SDL_free(windows);
    const bool wrong = platform::host::reported();
    platform::host::shutdown();
    return wrong ? 1 : 0;
}
