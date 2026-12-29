#include "gametypewindow.h"

#include "game.h"

namespace {
videomenulayout::Page gameTypePage(bool loadGameMode)
{
    // As in the original constructor, clear this before registering widgets.
    gpGame->is_tutorial = false;
    return videomenulayout::gameType(loadGameMode);
}
}

TGameTypeWindow::TGameTypeWindow(bool loadGameMode)
    : TNativeVideoMenu(gameTypePage(loadGameMode))
{
}
