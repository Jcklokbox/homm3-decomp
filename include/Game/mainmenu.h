#ifndef HOMM3_MAINMENU_H
#define HOMM3_MAINMENU_H

#include "fixed_ints.h"
#include "videomenu.h"

struct message;

// The front end clears the pending command after taking it from gGameCommand.
#define NO_GAME_COMMAND (-1)

class TMainMenu : public TNativeVideoMenu {
public:
    enum EGameCommandIDs {
        NEW_GAME_ID = videomenulayout::mainNew,
        LOAD_GAME_ID = videomenulayout::mainLoad,
        HIGH_SCORE_ID = videomenulayout::mainHighScore,
        CREDITS_ID = videomenulayout::mainCredits,
        QUIT_ID = videomenulayout::mainQuit,
        SAVE_GAME_ID,
        RESTART_ID,
        MAIN_MENU_ID
    };

    enum EOtherWidgetIDs {
        BACKGROUND_ID = 200,
        TITLE_ID,
        VERSION_ID,
        ROLLOVER_ID
    };

    enum { NWIDGETS = 10 };

    TMainMenu();
    using TNativeVideoMenu::DoModal;

protected:
    std::optional<i32> BeforeMenuMessage() override;
};

#endif
