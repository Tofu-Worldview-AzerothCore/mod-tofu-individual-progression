// Tofu: the achievements for the starter weapons that vanilla took away again (tofu_2026_12_27_01_eras_restored_content, block 5). A character needs both of its faction's at the same time, in its bags, worn, or in its bank. They bind when picked up and only its own faction's vendors sell them, so there is one achievement for each faction.
#include "IndividualProgressionStages.h"

namespace
{
    enum LostArms : uint32
    {
        THISTLEWOOD_AXE = 1386,
        THISTLEWOOD_BOW = 12447,
        LIGHT_HUNTING_RIFLE = 12448,
        PRIMITIVE_BOW = 12449,
    };

    void Check(Player* player)
    {
        bool const alliance = player->GetTeamId() == TEAM_ALLIANCE;
        if (player->HasItemCount(alliance ? THISTLEWOOD_AXE : LIGHT_HUNTING_RIFLE, 1, true) && player->HasItemCount(alliance ? THISTLEWOOD_BOW : PRIMITIVE_BOW, 1, true))
            Stages::Give(player, alliance ? Stages::LOST_ARMS_ALLIANCE : Stages::LOST_ARMS_HORDE);
    }
}

class ProgressionLostArms_PlayerScript : public PlayerScript
{
public:
    ProgressionLostArms_PlayerScript() : PlayerScript("ProgressionLostArms_PlayerScript", { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_STORE_NEW_ITEM }) { }

    void OnPlayerLogin(Player* player) override { Check(player); }

    void OnPlayerStoreNewItem(Player* player, Item* item, uint32 /*count*/) override
    {
        if (!item)
            return;
        switch (item->GetEntry())
        {
            case THISTLEWOOD_AXE:
            case THISTLEWOOD_BOW:
            case LIGHT_HUNTING_RIFLE:
            case PRIMITIVE_BOW:
                Check(player);
                break;
            default:
                break;
        }
    }
};

void AddSC_mod_individual_progression_lost_arms()
{
    new ProgressionLostArms_PlayerScript();
}
