// Tofu: Ivus the Forest Lord and Lokholar the Ice Lord in Alterac Valley, for characters before stage 8 (Naxxramas 40 not done).
//
// Arch Druid Renferal and Primalist Thurloga stand in their bases for those characters alone and take Storm Crystals and Stormpike Soldier's Blood. When a side has handed in enough of them in one match, its lord appears on the Field of Strife, waits a minute, and marches on the enemy's base along the path of VMaNGOS. Everyone in the match sees him, since bots count as Wrath characters and could not fight him otherwise.
// The core's own counter of these quests (BattlegroundAV::HandleQuestComplete) calls nothing and credits the quest for 5 as 10, so this file counts for itself.
// The lord carries five items that left the game in patch 1.6. They drop for whoever kills him, which is the other side, so each character before stage 8 that handed something in gets one of them by mail when he comes (Chris, 2026-12-27).
#include "IndividualProgressionStages.h"
#include "AllBattlegroundScript.h"
#include "Battleground.h"
#include "Containers.h"
#include "DatabaseEnv.h"
#include "Item.h"
#include "Mail.h"
#include <array>
#include <mutex>
#include <unordered_set>

namespace
{
    constexpr uint32 NEEDED = 200;     // handed in by one side in one match (Chris, 2026-12-27)
    constexpr uint32 AMOUNT_TELL = 25; // the side hears of every so many

    struct Lord
    {
        TeamId team;
        uint32 giver;
        Position giverAt;
        uint32 questOne;
        uint32 questFive;
        uint32 entry;
        Position at;
        uint32 path; // waypoint_data, tofu_2026_12_27_02_alterac_lords
        uint32 achievement;
        char const* name;
        char const* giverName;
        char const* what;
        char const* arrival;
        char const* subject; // of the letter
        char const* letter;
    };

    std::array<uint32, 5> constexpr LOST_ITEMS = { 19105, 19109, 19111, 19112, 19113 };

    std::array<Lord, 2> const LORDS =
    { {
        { TEAM_ALLIANCE, 13442, { 729.2f, -78.812f, 51.6335f, 3.97935f }, 6881, 7386, 13419, { -260.0f, -290.0f, 6.7f, 3.1f }, 7001700, Stages::IVUS_CALLED,
            "Ivus the Forest Lord", "Arch Druid Renferal", "Storm Crystals", "Wicked, wicked, mortals! The forest weeps. The elements recoil at the destruction. Ivus must purge you from this world!",
            "The forest remembers", "$N,$B$BIvus walks because you carried the storm to me with your own hands. He gave me this before he turned south, and he left no doubt about who it is for. Wear it, and stay behind him. He does not look down.$B$BArch Druid Renferal" },
        { TEAM_HORDE, 13236, { -1319.6f, -342.752f, 60.2629f, 1.63049f }, 6801, 7385, 13256, { -252.564f, -298.18f, 6.66753f, 0.0f }, 7001701, Stages::LOKHOLAR_CALLED,
            "Lokholar the Ice Lord", "Primalist Thurloga", "Stormpike Soldier's Blood", "WHO DARES SUMMON LOKHOLAR? The blood of a thousand Alliance soldiers I shall spill... None shall stand against the might of the Ice Lord!",
            "The Ice Lord pays", "$N,$B$BLokholar has tasted what you brought to my altar, and he marches. He leaves gifts in the snow where he wakes, and this one lay at my feet. It is yours. You bled them for it.$B$BPrimalist Thurloga" },
    } };

    struct Match
    {
        std::array<uint32, 2> given = { 0, 0 };
        std::array<bool, 2> called = { false, false };
        std::array<std::unordered_set<ObjectGuid>, 2> givers;
    };

    std::mutex matchesLock; // matches run on their maps' threads
    std::unordered_map<uint32, Match> matches; // by instance

    bool IsVanilla(Player const* player) { return Stages::Is(player, PROGRESSION_START, PROGRESSION_PRE_TBC); }
    bool IsAlterac(Battleground const* bg) { return bg && bg->GetBgTypeID(true) == BATTLEGROUND_AV; }

    void Tell(Battleground* bg, TeamId team, std::string const& text)
    {
        for (auto const& [guid, player] : bg->GetPlayers())
            if (player && player->GetBgTeamId() == team && player->GetSession())
                ChatHandler(player->GetSession()).SendSysMessage(text);
    }

    // One of the lost items, one the character has not got yet if there is one.
    void Reward(Player* player, Lord const& lord)
    {
        std::vector<uint32> choice;
        for (uint32 item : LOST_ITEMS)
            if (!player->HasItemCount(item, 1, true))
                choice.push_back(item);
        if (choice.empty())
            choice.assign(LOST_ITEMS.begin(), LOST_ITEMS.end());

        Item* item = Item::CreateItem(Acore::Containers::SelectRandomContainerElement(choice), 1, player);
        if (!item)
            return;
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        item->SaveToDB(trans);
        MailDraft(lord.subject, lord.letter).AddItem(item).SendMailTo(trans, MailReceiver(player), MailSender(MAIL_CREATURE, lord.giver));
        CharacterDatabase.CommitTransaction(trans);
    }

    void Call(Battleground* bg, Lord const& lord, std::unordered_set<ObjectGuid> const& givers)
    {
        Creature* creature = bg->GetBgMap()->SummonCreature(lord.entry, lord.at);
        if (!creature)
        {
            LOG_ERROR("module", "mod-individual-progression: {} could not be summoned in Alterac Valley", lord.name);
            return;
        }

        creature->SetHomePosition(lord.at);
        creature->SetSpeedRate(MOVE_WALK, 1.6f); // its template walks four times as fast as anyone
        creature->Yell(lord.arrival, LANG_UNIVERSAL);
        uint32 const path = lord.path;
        creature->m_Events.AddEventAtOffset([creature, path]()
        {
            if (creature->IsAlive())
                creature->GetMotionMaster()->MoveWaypoint(path, false);
        }, 60s);

        for (auto const& [guid, player] : bg->GetPlayers())
            if (player && player->GetBgTeamId() == lord.team && IsVanilla(player))
            {
                Stages::Give(player, lord.achievement);
                if (givers.count(guid) && !sIndividualProgression->isBotAccount(player))
                    Reward(player, lord);
            }

        LOG_INFO("module", "mod-individual-progression: {} was called in Alterac Valley (instance {})", lord.name, bg->GetInstanceID());
    }
}

class ProgressionAlterac_PlayerScript : public PlayerScript
{
public:
    ProgressionAlterac_PlayerScript() : PlayerScript("ProgressionAlterac_PlayerScript", { PLAYERHOOK_ON_PLAYER_COMPLETE_QUEST }) { }

    void OnPlayerCompleteQuest(Player* player, Quest const* quest) override
    {
        for (std::size_t side = 0; side < LORDS.size(); ++side)
        {
            Lord const& lord = LORDS[side];
            uint32 const amount = quest->GetQuestId() == lord.questOne ? 1 : quest->GetQuestId() == lord.questFive ? 5 : 0;
            if (!amount)
                continue;

            Battleground* bg = player->GetBattleground();
            if (!IsAlterac(bg) || bg->GetStatus() != STATUS_IN_PROGRESS)
                return;

            uint32 before = 0;
            uint32 now = 0;
            bool call = false;
            std::unordered_set<ObjectGuid> givers;
            {
                std::lock_guard<std::mutex> guard(matchesLock);
                Match& match = matches[bg->GetInstanceID()];
                if (match.called[side])
                    return;
                before = match.given[side];
                now = match.given[side] += amount;
                match.givers[side].insert(player->GetGUID());
                call = match.called[side] = now >= NEEDED;
                if (call)
                    givers = match.givers[side];
            }

            if (call)
            {
                Tell(bg, lord.team, Acore::StringFormat("|cffffd200{}: {} answers! He marches from the Field of Strife in a minute.|r", lord.giverName, lord.name));
                Call(bg, lord, givers);
            }
            else if (before / AMOUNT_TELL != now / AMOUNT_TELL)
                Tell(bg, lord.team, Acore::StringFormat("|cffffd200{}: {} of {} {} for {}.|r", lord.giverName, now, NEEDED, lord.what, lord.name));
            else
                ChatHandler(player->GetSession()).PSendSysMessage("|cffffd200{} of {} {} for {}.|r", now, NEEDED, lord.what, lord.name);
            return;
        }
    }
};

class ProgressionAlterac_BattlegroundScript : public AllBattlegroundScript
{
public:
    ProgressionAlterac_BattlegroundScript() : AllBattlegroundScript("ProgressionAlterac_BattlegroundScript", { ALLBATTLEGROUNDHOOK_ON_BATTLEGROUND_START, ALLBATTLEGROUNDHOOK_ON_BATTLEGROUND_DESTROY }) { }

    void OnBattlegroundStart(Battleground* bg) override
    {
        if (!IsAlterac(bg) || !sIndividualProgression->enabled)
            return;

        {
            std::lock_guard<std::mutex> guard(matchesLock);
            matches[bg->GetInstanceID()] = Match();
        }
        for (Lord const& lord : LORDS)
            bg->GetBgMap()->SummonCreature(lord.giver, lord.giverAt);
    }

    void OnBattlegroundDestroy(Battleground* bg) override
    {
        if (!IsAlterac(bg))
            return;
        std::lock_guard<std::mutex> guard(matchesLock);
        matches.erase(bg->GetInstanceID());
    }
};

// Renferal and Thurloga: there for characters before stage 8, and nobody can attack them, so a side can always hand in.
struct npc_ipp_alterac_caller : public ScriptedAI
{
    npc_ipp_alterac_caller(Creature* creature) : ScriptedAI(creature)
    {
        me->SetReactState(REACT_PASSIVE);
        me->SetImmuneToAll(true);
    }

    bool CanBeSeen(Player const* player) override { return IsVanilla(player); }
    void AttackStart(Unit* /*who*/) override { }
    void MoveInLineOfSight(Unit* /*who*/) override { }
    void UpdateAI(uint32 /*diff*/) override { }
};

// Ivus, with the spells and timers VMaNGOS gives him. Lokholar has his in smart_scripts.
struct npc_ipp_ivus : public ScriptedAI
{
    npc_ipp_ivus(Creature* creature) : ScriptedAI(creature) { }

    enum Spells : uint32
    {
        SPELL_ENTANGLING_ROOTS = 20654,
        SPELL_FAERIE_FIRE = 21670,
        SPELL_MOONFIRE = 21669,
        SPELL_STARFIRE = 21668,
        SPELL_WRATH = 21667,
    };

    void Reset() override { events.Reset(); }

    void JustEngagedWith(Unit* /*who*/) override
    {
        events.ScheduleEvent(SPELL_WRATH, 1s);
        events.ScheduleEvent(SPELL_FAERIE_FIRE, 5500ms);
        events.ScheduleEvent(SPELL_MOONFIRE, 7s);
        events.ScheduleEvent(SPELL_ENTANGLING_ROOTS, 8500ms);
        events.ScheduleEvent(SPELL_STARFIRE, 10s);
    }

    void UpdateAI(uint32 diff) override
    {
        if (!UpdateVictim())
            return;

        events.Update(diff);
        if (me->HasUnitState(UNIT_STATE_CASTING))
            return;

        switch (uint32 const spell = events.ExecuteEvent())
        {
            case SPELL_ENTANGLING_ROOTS:
                DoCastVictim(spell);
                events.ScheduleEvent(spell, 6s, 8s);
                break;
            case SPELL_FAERIE_FIRE:
            case SPELL_STARFIRE:
                DoCastVictim(spell);
                events.ScheduleEvent(spell, 3s, 7s);
                break;
            case SPELL_MOONFIRE:
                DoCastVictim(spell);
                events.ScheduleEvent(spell, 8s, 12s);
                break;
            case SPELL_WRATH:
                DoCastVictim(spell);
                events.ScheduleEvent(spell, 2s, 4s);
                break;
            default:
                break;
        }
        DoMeleeAttackIfReady();
    }
};

void AddSC_mod_individual_progression_alterac()
{
    new ProgressionAlterac_PlayerScript();
    new ProgressionAlterac_BattlegroundScript();
    RegisterCreatureAI(npc_ipp_alterac_caller);
    RegisterCreatureAI(npc_ipp_ivus);
}
