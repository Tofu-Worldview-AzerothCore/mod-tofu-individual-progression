/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "IndividualProgression.h"
#include "Config.h"
#include "InstanceScript.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellInfo.h"

enum SSCMisc
{
    GO_RIGHT_KAEL_DOOR  = 184327,
    GO_LEFT_KAEL_DOOR   = 184329,
    MAP_TK              = 550,
    DATA_KAEL           = 3
};

static bool IsAnyBossAliveBeforeKael(Map* map, uint32 bossId, uint32 newState)
{
    if (InstanceMap* instanceMap = map->ToInstanceMap())
    {
        if (InstanceScript* instance = instanceMap->GetInstanceScript())
        {
            uint32 bossCount = instance->GetEncounterCount() - 1;
            for (uint8 id = 0; id < bossCount; ++id)
            {
                if (id == bossId && newState == DONE)
                    continue;

                if (instance->GetBossState(id) != DONE)
                    return true;
            }
        }
    }

    return false;
}

// Patch 2.4 dropped the need to kill every boss first, so the doors stay shut only for a Progression character from before Sunwell.
static bool AreKaelDoorsLocked(Map* map, uint32 bossId = 0, uint32 newState = 0)
{
    return sConfigMgr->GetOption<int>("IndividualProgression.TheEye.RequireAllBosses", 1)
        && sIndividualProgression->hasProgressionCharacterBefore(map, PROGRESSION_TBC_TIER_4)
        && IsAnyBossAliveBeforeKael(map, bossId, newState);
}

static void UpdateKaelDoors(Map* map, uint32 bossId = 0, uint32 newState = 0)
{
    InstanceMap* instanceMap = map->ToInstanceMap();
    if (!instanceMap)
        return;

    InstanceScript* instance = instanceMap->GetInstanceScript();
    if (!instance || instance->GetBossState(DATA_KAEL) == IN_PROGRESS)
        return;

    Creature* kael = instance->GetCreature(DATA_KAEL);
    if (!kael)
        return;

    GOState state = AreKaelDoorsLocked(map, bossId, newState) ? GO_STATE_READY : GO_STATE_ACTIVE;

    for (uint32 entry : { GO_RIGHT_KAEL_DOOR, GO_LEFT_KAEL_DOOR })
        if (GameObject* door = kael->FindNearestGameObject(entry, 600.0f))
            door->SetGoState(state);
}

class GlobalTheEyeScript : public GlobalScript
{
public:
    GlobalTheEyeScript() : GlobalScript("GlobalTheEyeScript") { }

    void AfterInstanceGameObjectCreate(Map* map, GameObject* go) override
    {
        if (go->GetEntry() == GO_RIGHT_KAEL_DOOR || go->GetEntry() == GO_LEFT_KAEL_DOOR)
        {
            if (AreKaelDoorsLocked(map))
                go->SetGoState(GO_STATE_READY);
        }
    }

    void OnBeforeSetBossState(uint32 bossId, EncounterState newState, EncounterState /*oldState*/, Map* map) override
    {
        // Kael'thas' own fight closes and opens the doors in the core's instance script.
        if (map->GetEntry()->MapID == MAP_TK && bossId != DATA_KAEL)
            UpdateKaelDoors(map, bossId, newState);
    }
};

// Who is inside decides the doors, so they are set again whenever that changes.
class TheEyePlayersScript : public AllMapScript
{
public:
    TheEyePlayersScript() : AllMapScript("TheEyePlayersScript") { }

    void OnPlayerEnterAll(Map* map, Player* /*player*/) override
    {
        if (map->GetId() == MAP_TK)
            UpdateKaelDoors(map);
    }

    void OnPlayerLeaveAll(Map* map, Player* /*player*/) override
    {
        if (map->GetId() == MAP_TK)
            UpdateKaelDoors(map);
    }
};

void AddSC_the_eye_70()
{
    new GlobalTheEyeScript();
    new TheEyePlayersScript();
}
