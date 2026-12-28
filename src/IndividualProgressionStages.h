#ifndef MOD_INDIVIDUAL_PROGRESSION_STAGES_H
#define MOD_INDIVIDUAL_PROGRESSION_STAGES_H

// Tofu: what the content that only some stages have shares (IndividualProgressionAlterac.cpp, IndividualProgressionHerald.cpp).
#include "IndividualProgression.h"
#include "AchievementMgr.h"
#include "DBCStores.h"

namespace Stages
{
    // The achievements this module gives in code. Their rows are the internal repo's achievement SQL; without them nothing is given.
    enum Achievements : uint32
    {
        IVUS_CALLED = 62000,     // Alliance: in the match when Ivus the Forest Lord is called
        LOKHOLAR_CALLED = 62001, // Horde: the same for Lokholar the Ice Lord
        KRUUL_KILLED = 62002,
        LOST_ARMS_ALLIANCE = 62003, // Thistlewood Bow and Thistlewood Axe held by one character at the same time
        LOST_ARMS_HORDE = 62004,    // Primitive Bow and Light Hunting Rifle, likewise
    };

    // The character is on Progression at a stage from the first to before the second. Game masters in GM mode see everything.
    inline bool Is(Player const* player, uint8 from, uint8 until)
    {
        if (!player)
            return false;
        if (player->IsGameMaster())
            return true;
        uint8 const stage = sIndividualProgression->GetPlayerProgressionFromQuests(const_cast<Player*>(player));
        return stage >= from && stage < until;
    }

    // Random and addclass bots earn nothing; altbots do.
    inline void Give(Player* player, uint32 achievement)
    {
        if (!player || player->IsGameMaster() || sIndividualProgression->isBotAccount(player) || player->HasAchieved(achievement))
            return;
        if (AchievementEntry const* entry = sAchievementStore.LookupEntry(achievement))
            player->CompletedAchievement(entry);
    }
}

#endif
