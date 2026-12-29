#ifndef HOMM3_PLATFORM_WINDOW_INTERFACE_H
#define HOMM3_PLATFORM_WINDOW_INTERFACE_H

#include "fixed_ints.h"
#include "PlatformTypes.h"

// The game's one window and its menu. What the player does in it comes
// through Input.h.
namespace platform {

struct MenuState;
typedef MenuState* Menu;

// A window that owns an editor's notice (Notice.h). The game's own window
// needs no handle: there is one.
struct WindowState;
typedef WindowState* WindowHandle;

struct WindowSetup {
    const char* title;
    bool fullScreen;
    // The menu bar in a window.
    Menu menu;
};

// False if there is no window to be had.
bool PLATFORM_CALL openWindow(const WindowSetup& setup);
// Closes the window as the player would: the next event is inputClose.
void PLATFORM_CALL closeWindow();

bool PLATFORM_CALL isMinimized();
void PLATFORM_CALL restoreWindow();
void PLATFORM_CALL raiseWindow();
void PLATFORM_CALL setFullScreen(bool fullScreen);
// Whether the caller runs on the thread that opened the window.
bool PLATFORM_CALL onWindowThread();

// Pixels of the screen on each side of the 800 x 600 in which the game has its
// windows and counts its places. ResourceManager/screen.h says what they show.
// They follow the display's shape in builds with HOMM3_WIDE_SCREEN; in the
// others there are none.
i32 windowMargin();
// Visible combat alone may extend the real source height. Auto may also
// adjust the decorative margins to that height; original 800-wide game
// content coordinates remain unchanged.
constexpr i32 kLegacyCanvasHeight = 600;
constexpr i32 kBattleCanvasHeight = 643;
i32 windowHeight();
i32 windowWidthForHeight(i32 height);
bool setWindowHeight(i32 height,i32 plannedWidth=0);
// An explicit scene replacement publishes only the fully composed destination.
// Unlike a camera batch this may span a change of source dimensions.
void holdScenePresentation(bool held);
// The display changed its shape. The margins are the old ones until the game
// takes the new ones, which leaves the screen black.
bool windowMarginWaits();
void takeWindowMargin();

// Optional graphics settings of the desktop compositor. The requested mode
// is remembered locally. On hardware without a shader the effective mode
// may be simpler; setting either mode never changes the game's logical size.
enum class GraphicsFilter : i32 { Fsr, PixelArt, Linear, Nearest };
bool graphicsSettingsAvailable();
GraphicsFilter graphicsFilter();
GraphicsFilter effectiveGraphicsFilter();
bool setGraphicsFilter(GraphicsFilter filter);

// One reversible live filter preview. It never writes preferences unless
// commit succeeds; cancel/destruction restores the previous requested and
// actual filter. On save failure commit restores that preview snapshot and
// returns false. Width changes are forbidden until this transaction ends.
class GraphicsFilterPreview {
public:
    GraphicsFilterPreview();
    ~GraphicsFilterPreview();
    GraphicsFilterPreview(const GraphicsFilterPreview&) = delete;
    GraphicsFilterPreview& operator=(const GraphicsFilterPreview&) = delete;
    bool active() const;
    bool preview(GraphicsFilter filter);
    bool commit();
    bool cancel();
};
// 0 follows the window shape; the other supported values are fixed source
// widths (always 600 high). The game adopts a pending width at its next safe
// FitScreen boundary, which cannot occur under the graphics dialog.
i32 graphicsWidthSetting();
bool setGraphicsWidthSetting(i32 width);

// Opt-in aggregate profiler, normally no-op. Zero clock when disabled.
u64 performanceClock();
void noteMapDraw(u64 begin, i32 zoom);
void noteCursorRendered();

// Live desktop camera steps follow the monitor's nominal period in
// microseconds; a recorded session freezes and saves that value for replay.
// Older replays and other platforms retain the old 8ms cadence. This does
// not set VSync or limit cursor presentations.
u32 cameraFramePeriodUs();

// A single camera step updates the minimap, map and hover in one picture.
// The live desktop defers presenting intermediate writes until the batch
// ends. Scope around one step only; input pumping never waits for a batch.
// Replays and other platforms keep their original presentation order.
class CameraFrameBatch {
public:
    CameraFrameBatch();
    ~CameraFrameBatch();
    CameraFrameBatch(const CameraFrameBatch&) = delete;
    CameraFrameBatch& operator=(const CameraFrameBatch&) = delete;
private:
    bool active = false;
};



// The window system's own pointer. The calls are counted, and it shows
// while there are no more to hide it than to show it.
void PLATFORM_CALL showSystemPointer(bool visible);

// The game's menu bar. It repeats keys and buttons of the game, and has the
// cheat menus and the about box. The player's choice comes as
// inputMenuCommand. The window does not draw a menu yet: loadMenu returns
// null, and a menu has no items.
Menu PLATFORM_CALL loadMenu(i32 id);
void PLATFORM_CALL destroyMenu(Menu menu);
void PLATFORM_CALL setMenu(Menu menu);
void PLATFORM_CALL redrawMenu();
i32 PLATFORM_CALL menuItemCount(Menu menu);
// ~0u for a submenu.
u32 PLATFORM_CALL menuItemCommand(Menu menu, i32 index);
Menu PLATFORM_CALL subMenu(Menu menu, i32 index);
void PLATFORM_CALL enableMenuItem(Menu menu, u32 command, bool enabled);
void PLATFORM_CALL checkMenuItem(Menu menu, u32 command, bool checked);

// The about box, until the player closes it. The game's work goes on in
// idle.
void PLATFORM_CALL showAbout(void (PLATFORM_CALL* idle)());

}

#endif
