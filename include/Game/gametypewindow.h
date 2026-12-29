#ifndef HOMM3_GAMETYPEWINDOW_H
#define HOMM3_GAMETYPEWINDOW_H

#include "videomenu.h"

class TGameTypeWindow : public TNativeVideoMenu {
public:
    // Kept as the public result IDs consumed by the new/load workflows.
    enum EWidgetIDs {
        SINGLE_ID = videomenulayout::typeSingle,
        CAMPAIGN_ID = videomenulayout::typeCampaign,
        MULTIPLAYER_ID = videomenulayout::typeMultiplayer,
        TUTORIAL_ID = videomenulayout::typeTutorial,
        QUIT_ID = videomenulayout::typeBack,
        NEW_LOAD_ID = videomenulayout::typeBanner
    };

    TGameTypeWindow(bool loadGameMode);
    using TNativeVideoMenu::DoModal;
};

#endif
