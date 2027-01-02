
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
    GO_LADY_VASHJ_BRIDGE_CONSOLE = 184568,
    MAP_SSC                      = 548,
    DATA_VASHJ                   = 5
};

static bool IsAnyBossAliveBeforeVashj(Map* map, uint32 bossId, uint32 newState)
{
    if (InstanceMap* instanceMap = map->ToInstanceMap())
    {
        if (InstanceScript* instance = instanceMap->GetInstanceScript())
        {
            for (uint8 id = 0; id <= 4; ++id) // check boss data id 0-4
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

// Patch 2.4 dropped the need to kill every boss first, so the console stays locked only for a Progression character from before Sunwell.
static bool IsVashjConsoleLocked(Map* map, uint32 bossId = 0, uint32 newState = 0)
{
    return sConfigMgr->GetOption<int>("IndividualProgression.SerpentshrineCavern.RequireAllBosses", 1)
        && sIndividualProgression->hasProgressionCharacterBefore(map, PROGRESSION_TBC_TIER_4)
        && IsAnyBossAliveBeforeVashj(map, bossId, newState);
}

static void SetVashjConsoleLock(GameObject* console, bool locked)
{
    if (locked)
        console->SetGameObjectFlag(GO_FLAG_NOT_SELECTABLE);
    else
        console->RemoveGameObjectFlag(GO_FLAG_NOT_SELECTABLE);
}

static void UpdateVashjConsole(Map* map, uint32 bossId = 0, uint32 newState = 0)
{
    InstanceMap* instanceMap = map->ToInstanceMap();
    if (!instanceMap)
        return;

    InstanceScript* instance = instanceMap->GetInstanceScript();
    if (!instance)
        return;

    if (Creature* vashj = instance->GetCreature(DATA_VASHJ))
        if (GameObject* console = vashj->FindNearestGameObject(GO_LADY_VASHJ_BRIDGE_CONSOLE, 600.0f))
            SetVashjConsoleLock(console, IsVashjConsoleLocked(map, bossId, newState));
}

class GlobalSerpentshrineScript : public GlobalScript
{
public:
    GlobalSerpentshrineScript() : GlobalScript("GlobalSerpentshrineScript") { }

    void AfterInstanceGameObjectCreate(Map* map, GameObject* go) override
    {
        if (go->GetEntry() == GO_LADY_VASHJ_BRIDGE_CONSOLE && IsVashjConsoleLocked(map))
            SetVashjConsoleLock(go, true);
    }

    void OnBeforeSetBossState(uint32 bossId, EncounterState newState, EncounterState /*oldState*/, Map* map) override
    {
        if (map->GetEntry()->MapID == MAP_SSC)
            UpdateVashjConsole(map, bossId, newState);
    }
};

// Who is inside decides the console, so it is set again whenever that changes.
class SerpentshrinePlayersScript : public AllMapScript
{
public:
    SerpentshrinePlayersScript() : AllMapScript("SerpentshrinePlayersScript") { }

    void OnPlayerEnterAll(Map* map, Player* /*player*/) override
    {
        if (map->GetId() == MAP_SSC)
            UpdateVashjConsole(map);
    }

    void OnPlayerLeaveAll(Map* map, Player* /*player*/) override
    {
        if (map->GetId() == MAP_SSC)
            UpdateVashjConsole(map);
    }
};

void AddSC_serpentshrine_cavern_70()
{
    new GlobalSerpentshrineScript();
    new SerpentshrinePlayersScript();
}
