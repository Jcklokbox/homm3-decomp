#ifndef HOMM3_CAMPAIGN_H
#define HOMM3_CAMPAIGN_H

#include "videomenu.h"

// DoCampaignWindow creates the campaign-set chooser on the stack.
class t_campaign_type_window : public TNativeVideoMenu {
public:
    // The first three results open a campaign page. The fourth opens
    // the custom campaign chooser.
    enum ECampaignSetResults {
        CAMPAIGN_SET_SOD_ID = videomenulayout::campaignSod,
        CAMPAIGN_SET_AB_ID = videomenulayout::campaignAb,
        CAMPAIGN_SET_ROE_ID = videomenulayout::campaignRoe,
        CUSTOM_CAMPAIGN_ID = videomenulayout::campaignCustom
    };
    // Only a Complete installation shows the Armageddon's Blade plate.
    // Omitting it moves each following plate down one ID.
    enum EWidgetIDs {
        SOD_PLATE_ID = videomenulayout::campaignFirstPlate,
        LAST_PLATE_ID = SOD_PLATE_ID + 3,
        LAST_PLATE_WITH_AB_ID = SOD_PLATE_ID + 4
    };

    t_campaign_type_window();
    using TNativeVideoMenu::DoModal;
};

#endif
