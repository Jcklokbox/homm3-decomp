// DoCampaignWindow opens this chooser before selecting a campaign page.
#include "campaign.h"

#include "videogamestate.h"

t_campaign_type_window::t_campaign_type_window()
    : TNativeVideoMenu(videomenulayout::campaign(
          g_installedGameContext == GAME_CONTEXT_COMPLETE))
{
}
