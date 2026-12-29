// The game's window on the host: one 16-bit screen presented through
// SDL3, and its input as the events of Platform/Input.h. C++17,
// platform only.
#ifndef HOMM3_PLATFORM_WINDOW_H
#define HOMM3_PLATFORM_WINDOW_H

#include <cstdint>
#include <string>

#include "fixed_ints.h"
#include "Platform/Window.h"

namespace platform {
struct InputEvent;
}

namespace platform::window {

// Reads the replay script, if there is one, and starts SDL's video.
// A replay drives the game alone: the host's own mouse and keys are
// ignored, and a script that fails to parse stops the program. Without
// a replay, a record path names the file that keeps the host's input.
bool startup(const std::string& replayPath, const std::string& recordPath,
             const std::string& screenshotPrefix);
void shutdown();

// The screen is width() x kHeight pixels of 5:6:5 RGB, pitch bytes apart.
// On a wide display the game's own 800 x 600 has a margin on each side:
//
//     0   margin()         margin() + 800
//     +-----+-----------------+-----+
//     |     |  game's 800x600 |     |
//     +-----+-----------------+-----+
//
// The width follows the shape of the window, from 4:3 to 21:9. The game takes
// a new one when nothing of it holds a place on the screen (takeMargin).
const i32 kGameWidth = 800;
const i32 kHeight = platform::kLegacyCanvasHeight; // legacy game source, not current framebuffer
const i32 kBattleHeight = platform::kBattleCanvasHeight;
i32 height();
i32 widthForHeight(i32 height);
bool setHeight(i32 height,i32 plannedWidth=0);
const i32 kMostMargin = 300;
i32 margin();
i32 width();
// The margin of a screen that wide, or a little less: the width is a multiple
// of four. Always 0 without HOMM3_WIDE_SCREEN.
i32 marginOfWidth(i32 width);
// The margin that shows no bars in a window of this size.
i32 marginFor(i32 windowWidth, i32 windowHeight);
i32 marginForHeight(i32 windowWidth,i32 windowHeight,i32 sourceHeight);
// Whether another margin waits. takeMargin makes the screen that wide, black.
bool marginWaits();
void takeMargin();
const std::uint32_t kRedMask = 0xf800;
const std::uint32_t kGreenMask = 0x07e0;
const std::uint32_t kBlueMask = 0x001f;
std::uint16_t* screen();
i32 screenPitch();

bool open(const char* title, bool fullscreen);
void setFullscreen(bool fullscreen);
bool minimized();
// Puts the window back from its icon, and in front of the others.
void restore();
void raise();

// Something drew on the screen, so many pixels; present shows it, on the main
// thread.
void markDirty(i32 pixels);
void present();
// Asset-free framebuffer regression: execute the exact presentation draw
// (including shader/native fallback) and flush, without swapping away the
// backbuffer before a test can read its pixels.
bool drawForTest();
// The desktop camera gets a display-rate hint independent of presenting
// the rest of the game. Preserve fractional rates such as 59.94Hz.
constexpr u32 cameraPeriodForRefresh(double hz)
{
    if (!(hz > 0.0 && hz < 10000.0))
        return 16667;
    if (hz < 49.9)
        hz = 60.0;
    // A high-refresh panel can show every second (or third...) camera
    // update evenly. Don't cap at an unrelated frequency and introduce
    // a slow beat. Keep simulation updates at at most 125Hz.
    if (hz > 125.0) {
        u32 divisor = static_cast<u32>(hz / 125.0);
        if (hz > 125.0 * divisor)
            ++divisor;
        hz /= divisor;
    }
    return static_cast<u32>(1000000.0 / hz + 0.5);
}
bool cameraFrameBatchActive();
// Timestamp (host nanoseconds) at the end of the last completed present.
u64 lastPresentedPictureTime();
// The game draws straight on the screen, and the player saw each change at
// once. A change is presented at the next empty pump, but the game
// also computes, loads and sleeps without pumping. So where it waits, reads
// the clock or is about to draw again, a change that has stood for
// kStanding is presented first: longer than the pieces of one picture take,
// so that no half-drawn one is shown.
void presentStanding();

// The pointer of the window system, shown or not. The game draws its
// own pointer on the screen.
void showSystemCursor(bool visible);

// The next event from the host or the replay; false when there is
// none for now. Also takes the screenshots the replay asks for.
bool pollInput(InputEvent& event);
// The game closes its window itself: inputClose comes before the events
// that wait.
void requestClose();

// Writes the screen as a 24-bit BMP.
bool saveScreen(const std::string& path);

}

#endif
