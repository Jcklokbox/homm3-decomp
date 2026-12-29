#include "mainmenu.h"

#include "kb.h"
#include "misc.h"
#include "text.h"
#include "textresource.h"
#include "winmgr.h"

TMainMenu::TMainMenu()
    : TNativeVideoMenu(videomenulayout::main())
{
}

std::optional<i32> TMainMenu::BeforeMenuMessage()
{
    // This installation warning has always been checked once per process,
    // even if a new main-menu window is constructed after a game.
    static bool checkDiskSpace=true;
    if (!checkDiskSpace) return std::nullopt;
    checkDiskSpace=false;
    if (get_available_disk_space()<5*1024*1024) {
        NormalDialog((*GameText)[GENERAL_TEXT_MAIN_MENU_LOW_DISK],NORMAL_DIALOG_DEFAULT);
        return QUIT_ID;
    }
    return std::nullopt;
}
