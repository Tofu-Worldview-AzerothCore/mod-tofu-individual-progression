/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "AreaTriggerScript.h"
#include "Creature.h"
#include "CreatureAI.h"
#include "IndividualProgression.h"
#include "InstanceScript.h"
#include "Player.h"
#include "ScriptMgr.h"

enum BlackUrn
{
    DATA_NIGHTBANE     = 11,
    NPC_NIGHTBANE      = 17225,
    ITEM_BLACKENED_URN = 24140
};

class go_blackened_urn_70 : public GameObjectScript
{
public:
    go_blackened_urn_70() : GameObjectScript("go_blackened_urn") { }

    //if we summon an entity instead of using a sort of invisible entity, we could unsummon boss on reset
    //right now that doesn't work because of how the urn works
    bool OnGossipHello(Player* player, GameObject* go) override
    {

        if (player->HasItemCount(ITEM_BLACKENED_URN, 1))
        {
            if (InstanceScript* pInstance = go->GetInstanceScript())
            {
                if (pInstance->GetData(DATA_NIGHTBANE) != DONE && !go->FindNearestCreature(NPC_NIGHTBANE, 40.0f))
                    if (Creature* cr = ObjectAccessor::GetCreature(*player, pInstance->GetGuidData(DATA_NIGHTBANE)))
                        cr->AI()->DoAction(0 /*ACTION_START_INTRO */);
            }
        }
        else
        {
            player->SendSystemMessage("You must possess a Blackened Urn in order to summon Nightbane!");
        }
        return false;
    }
};

// Tofu: Prince Tenris Mirkblood, the boss of the week before Wrath, is there for characters before the Wrath stages only (visibility conditions in the internal repo, tofu_2026_12_26_07_mirkblood_progression.sql). His room's two area triggers are the core's (boss_tenris_mirkblood.cpp) but for that check: without it he would wake up and attack characters that cannot see him.
enum Mirkblood
{
    DATA_MIRKBLOOD_70 = 45, // karazhan.h
    SAY_APPROACH_70   = 0
};

namespace
{
    Creature* MirkbloodFor(Player* player)
    {
        if (sIndividualProgression->enabled && !player->IsGameMaster() && !sIndividualProgression->isBeforeProgression(player, PROGRESSION_TBC_TIER_5))
            return nullptr;
        InstanceScript* instance = player->GetInstanceScript();
        Creature* mirkblood = instance ? instance->GetCreature(DATA_MIRKBLOOD_70) : nullptr;
        return mirkblood && mirkblood->IsAlive() ? mirkblood : nullptr;
    }
}

class at_ipp_mirkblood_approach : public AreaTriggerScript
{
public:
    at_ipp_mirkblood_approach() : AreaTriggerScript("at_ipp_mirkblood_approach") { }

    bool OnTrigger(Player* player, AreaTrigger const* /*trigger*/) override
    {
        if (Creature* mirkblood = MirkbloodFor(player))
            if (!mirkblood->IsInCombat())
                mirkblood->AI()->Talk(SAY_APPROACH_70, player);
        return false;
    }
};

class at_ipp_mirkblood_entrance : public AreaTriggerScript
{
public:
    at_ipp_mirkblood_entrance() : AreaTriggerScript("at_ipp_mirkblood_entrance") { }

    bool OnTrigger(Player* player, AreaTrigger const* /*trigger*/) override
    {
        if (Creature* mirkblood = MirkbloodFor(player))
            if (mirkblood->IsImmuneToPC())
                mirkblood->SetImmuneToPC(false);
        return false;
    }
};

void AddSC_karazhan_70()
{
    new at_ipp_mirkblood_approach();
    new at_ipp_mirkblood_entrance();
    new go_blackened_urn_70();
}