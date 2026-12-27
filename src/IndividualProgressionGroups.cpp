/*
 * Tofu Worldview: grouping by expansion. A character in Progression mode shares a group only with characters of its own expansion or an earlier one, so that nobody from a later expansion carries it.
 *
 * The expansion of a Progression character goes by its stage: Classic 0 to 7, The Burning Crusade 8 to 12, Wrath of the Lich King from 13 on. Everyone else, free characters and random and addclass bots alike, goes by level: up to 60, 61 to 70, and 71 and up, because they hold the last stage whatever their level (a bot in a group: its leader's). Every pair of members is checked, so two Progression characters are always in the same expansion.
 *
 * Invites and accepts are refused; joins that skip both (bot commands, scripts) are undone 100 ms later. The Dungeon Finder never proposes a group that breaks the rule. When a member passes level 60 or 70, or stage 8 or 13, or logs in to a group it no longer fits, it is warned and leaves the group after GRACE, but never inside a dungeon or raid. Battleground and Wintergrasp groups, and GMs with .gm on, are exempt.
 *
 * Key: IndividualProgression.Tofu.GroupByExpansion.Enable (dist 0). mod-challenge-modes reads it too, for Progression's rules text. IndividualProgression.EnforceGroupRules is the upstream module's own rule and stays off.
 */

#include "IndividualProgression.h"
#include "Chat.h"
#include "Config.h"
#include "GameTime.h"
#include "Group.h"
#include "LFG.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "ScriptMgr.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

#if __has_include("IndividualProgressionAnnounce.h")
#include "IndividualProgressionAnnounce.h"
#define TOFU_HAS_STAGE_NAMES 1
#endif

namespace
{
    constexpr uint8 CLASSIC = 0;
    constexpr uint8 BURNING_CRUSADE = 1;
    constexpr uint8 WRATH = 2;
    constexpr char const* EXPANSION_NAMES[] = { "Classic", "The Burning Crusade", "Wrath of the Lich King" };
    constexpr uint32 LEVEL_CAPS[] = { 60, 70, 80 };

    constexpr Minutes GRACE = 5min;         // from the warning until a member that no longer fits leaves the group
    constexpr Seconds LOOK_AGAIN = 10s;     // while it is inside a dungeon or raid after that

    std::atomic<bool> sEnabled = false;

    struct Standing
    {
        bool progression = false;
        bool exempt = false;                // a GM with .gm on
        uint8 expansion = WRATH;
    };

    // The highest hidden stage quest that is rewarded. IndividualProgression::GetPlayerProgressionFromQuests says 0 for a character between two maps, and members are looked at then too.
    uint8 StageOf(Player* player)
    {
        for (uint8 stage = PROGRESSION_WOTLK_TIER_5; stage > 0; --stage)
            if (player->GetQuestStatus(66000 + stage) == QUEST_STATUS_REWARDED)
                return stage;
        return 0;
    }

    Standing StandingOf(Player* player)
    {
        Standing standing;
        standing.exempt = player->IsGameMaster();
        standing.progression = sIndividualProgression->isProgressionCharacter(player);
        if (standing.progression)
        {
            uint8 const stage = StageOf(player);
            standing.expansion = stage < PROGRESSION_PRE_TBC ? CLASSIC : stage < PROGRESSION_TBC_TIER_5 ? BURNING_CRUSADE : WRATH;
        }
        else
            standing.expansion = player->GetLevel() <= LEVEL_CAPS[CLASSIC] ? CLASSIC : player->GetLevel() <= LEVEL_CAPS[BURNING_CRUSADE] ? BURNING_CRUSADE : WRATH;
        return standing;
    }

    bool Fit(Standing const& a, Standing const& b)
    {
        if (a.exempt || b.exempt)
            return true;
        return !(a.progression && b.expansion > a.expansion) && !(b.progression && a.expansion > b.expansion);
    }

    bool IsActive() { return sEnabled && sIndividualProgression->enabled; }

    bool IsRuled(Group const* group) { return group && !group->isBGGroup() && !group->isBFGroup(); }

    void Tell(Player* player, std::string const& text)
    {
        if (player && player->GetSession())
            ChatHandler(player->GetSession()).SendSysMessage(text);
    }

    // "Blackwing Lair cleared (stage 3)"
    std::string StageText(Player* player)
    {
        uint8 const stage = StageOf(player);
        std::string const number = "stage " + std::to_string(stage);
#ifdef TOFU_HAS_STAGE_NAMES
        char const* name = nullptr;
        for (IPAnnounceStateName const& state : IPAnnounceStates)
            if (state.level <= stage)
                name = state.name;
        if (name)
            return std::string(name) + " (" + number + ")";
#endif
        return number;
    }

    // Why reader and other cannot share a group, for the reader. They do not Fit.
    std::string Reason(Player* reader, Player* other)
    {
        Standing const mine = StandingOf(reader);
        Standing const theirs = StandingOf(other);
        std::string const name = other->GetName();
        if (mine.progression && theirs.progression)
            return name + (theirs.expansion > mine.expansion ? " is too far ahead of you in Progression: " : " is too far behind you in Progression: ") + StageText(other) + ". You are on " + StageText(reader) + ". Progression Characters can only group with each other within the same expansion.";
        if (mine.progression)
            return name + " is not on Progression and counts as " + EXPANSION_NAMES[theirs.expansion] + " at level " + std::to_string(other->GetLevel()) + ". You are on " + StageText(reader) + ", in " + EXPANSION_NAMES[mine.expansion] + ". Characters outside Progression can only join you up to your expansion's level cap (" + std::to_string(LEVEL_CAPS[mine.expansion]) + ").";
        return name + " is on Progression: " + StageText(other) + ", in " + EXPANSION_NAMES[theirs.expansion] + ". You are not, and count as " + EXPANSION_NAMES[mine.expansion] + " at level " + std::to_string(reader->GetLevel()) + ". Characters outside Progression can only join " + name + " up to that expansion's level cap (" + std::to_string(LEVEL_CAPS[theirs.expansion]) + ").";
    }

    // The first online member the player cannot share the group with.
    Player* MisfitIn(Group* group, Player* player)
    {
        Standing const standing = StandingOf(player);
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            if (Player* member = ref->GetSource(); member && member != player && !Fit(standing, StandingOf(member)))
                return member;
        return nullptr;
    }

    void Remove(Player* player, Group* group, std::string const& reason)
    {
        ObjectGuid const guid = player->GetGUID();
        ObjectGuid const leaderGuid = group->GetLeaderGUID();
        std::string const name = player->GetName();
        Player* leader = leaderGuid != guid ? ObjectAccessor::FindConnectedPlayer(leaderGuid) : nullptr;
        Player* misfit = MisfitIn(group, player);
        std::string const forLeader = leader && misfit ? leader == misfit ? Reason(leader, player) : name + " and " + misfit->GetName() + " are in different expansions." : "";
        group->RemoveMember(guid, GROUP_REMOVEMETHOD_DEFAULT);
        Tell(player, reason);
        if (leader)
            Tell(leader, name + " was removed from your group. " + forLeader);
    }

    // ---- a member that no longer fits ----

    struct Watch : public DataMap::Base { bool pending = false; };
    std::string const WATCH_KEY = "TofuProgressionGroup";

    void LookLater(Player* player, Milliseconds delay, bool warned);

    void Look(Player* player, bool warned)
    {
        Watch* watch = player->CustomData.GetDefault<Watch>(WATCH_KEY);
        watch->pending = false;
        Group* group = player->GetGroup();
        if (!IsActive() || !IsRuled(group) || !player->IsInWorld())
            return;
        Player* misfit = MisfitIn(group, player);
        if (!misfit)
            return;
        std::string const reason = Reason(player, misfit);
        if (!warned)
        {
            Tell(player, reason + " You will leave the group in " + std::to_string(GRACE.count()) + " minutes, or once you are out of the dungeon or raid, unless that has changed.");
            LookLater(player, GRACE, true);
            return;
        }
        if (group->isLFGGroup() || player->GetMap()->Instanceable())
        {
            LookLater(player, LOOK_AGAIN, true);
            return;
        }
        Remove(player, group, "You left the group. " + reason);
    }

    void LookLater(Player* player, Milliseconds delay, bool warned)
    {
        Watch* watch = player->CustomData.GetDefault<Watch>(WATCH_KEY);
        if (watch->pending)
            return;
        watch->pending = true;
        player->m_Events.AddEventAtOffset([player, warned] { Look(player, warned); }, delay);
    }

    // ---- the Dungeon Finder ----

    // Who waits under each queue entry: a group's members under its GUID, a single character under its own. The proposal is made in a map thread, so it reads these and no Player.
    std::mutex sQueueLock;
    std::unordered_map<ObjectGuid, std::vector<Standing>> sQueue;

    void Forget(ObjectGuid guid)
    {
        std::lock_guard<std::mutex> guard(sQueueLock);
        sQueue.erase(guid);
    }

    class ProgressionGroups_Finder : public GlobalScript
    {
    public:
        ProgressionGroups_Finder() : GlobalScript("ProgressionGroups_Finder", { GLOBALHOOK_CAN_CREATE_LFG_PROPOSAL }) { }

        // No skips this combination; everyone in it stays in the queue.
        bool CanCreateLfgProposal(lfg::Lfg5Guids const& guids) override
        {
            if (!IsActive())
                return true;
            std::vector<Standing> all;
            {
                std::lock_guard<std::mutex> guard(sQueueLock);
                for (ObjectGuid const& guid : guids.guids)
                    if (auto itr = guid ? sQueue.find(guid) : sQueue.end(); itr != sQueue.end())
                        all.insert(all.end(), itr->second.begin(), itr->second.end());
            }
            for (std::size_t i = 0; i < all.size(); ++i)
                for (std::size_t j = i + 1; j < all.size(); ++j)
                    if (!Fit(all[i], all[j]))
                        return false;
            return true;
        }
    };

    class ProgressionGroups_World : public WorldScript
    {
    public:
        ProgressionGroups_World() : WorldScript("ProgressionGroups_World", { WORLDHOOK_ON_AFTER_CONFIG_LOAD }) { }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            sEnabled = sConfigMgr->GetOption<bool>("IndividualProgression.Tofu.GroupByExpansion.Enable", false);
            LOG_INFO("module", "mod-individual-progression: grouping by expansion {}.", sEnabled ? "on" : "off");
        }
    };

    class ProgressionGroups_Player : public PlayerScript
    {
    public:
        ProgressionGroups_Player() : PlayerScript("ProgressionGroups_Player", { PLAYERHOOK_CAN_GROUP_INVITE, PLAYERHOOK_CAN_GROUP_ACCEPT, PLAYERHOOK_CAN_JOIN_LFG, PLAYERHOOK_ON_LEVEL_CHANGED, PLAYERHOOK_ON_PLAYER_COMPLETE_QUEST, PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_LOGOUT }) { }

        // The invited character must fit everyone already in the inviter's group, so that the inviter learns of it now.
        bool OnPlayerCanGroupInvite(Player* player, std::string& name) override
        {
            Player* invited = IsActive() ? ObjectAccessor::FindPlayerByName(name, false) : nullptr;
            if (!invited)
                return true;    // the core reports a missing player itself
            Group* group = player->GetGroup();
            if (group && !IsRuled(group))
                group = player->GetOriginalGroup();
            if (!Fit(StandingOf(player), StandingOf(invited)))
            {
                Tell(player, Reason(player, invited));
                return false;
            }
            Player* misfit = group ? MisfitIn(group, invited) : nullptr;
            if (!misfit)
                return true;
            Tell(player, invited->GetName() + " does not fit " + misfit->GetName() + " in your group: they are in different expansions, and one of them is on Progression.");
            return false;
        }

        bool OnPlayerCanGroupAccept(Player* player, Group* group) override
        {
            if (!IsActive() || !IsRuled(group))
                return true;
            Player* misfit = MisfitIn(group, player);
            if (!misfit)
            {
                // A group that nobody has joined yet has no members, only its leader.
                Player* leader = ObjectAccessor::FindConnectedPlayer(group->GetLeaderGUID());
                if (leader && leader != player && !Fit(StandingOf(player), StandingOf(leader)))
                    misfit = leader;
            }
            if (!misfit)
                return true;
            Tell(player, Reason(player, misfit));
            return false;
        }

        bool OnPlayerCanJoinLfg(Player* player, uint8 /*roles*/, std::set<uint32>& /*dungeons*/, std::string const& /*comment*/) override
        {
            if (!IsActive())
                return true;
            Group* group = player->GetGroup();
            std::vector<Standing> members;
            if (!group)
                members.push_back(StandingOf(player));
            else
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                    if (Player* member = ref->GetSource())
                        members.push_back(StandingOf(member));
            std::lock_guard<std::mutex> guard(sQueueLock);
            sQueue[group ? group->GetGUID() : player->GetGUID()] = std::move(members);
            return true;
        }

        void OnPlayerLevelChanged(Player* player, uint8 /*oldLevel*/) override { Recheck(player); }

        // The hidden stage quests. A free character is given all of them again and again and never moves.
        void OnPlayerCompleteQuest(Player* player, Quest const* quest) override
        {
            if (quest && quest->GetQuestId() > 66000 && quest->GetQuestId() <= 66000u + PROGRESSION_WOTLK_TIER_5 && sIndividualProgression->isProgressionCharacter(player))
                Recheck(player);
        }

        void OnPlayerLogin(Player* player) override { Recheck(player, 5s); }
        void OnPlayerLogout(Player* player) override { Forget(player->GetGUID()); }

    private:
        static void Recheck(Player* player, Milliseconds delay = 1s)
        {
            if (IsActive() && player->GetGroup())
                LookLater(player, delay, false);
        }
    };

    class ProgressionGroups_Group : public GroupScript
    {
    public:
        ProgressionGroups_Group() : GroupScript("ProgressionGroups_Group", { GROUPHOOK_ON_ADD_MEMBER, GROUPHOOK_ON_DISBAND }) { }

        // Joins that skip the invite. The Dungeon Finder's groups were checked before they were proposed.
        void OnAddMember(Group* group, ObjectGuid guid) override
        {
            Player* added = IsActive() && IsRuled(group) && !group->isLFGGroup() ? ObjectAccessor::FindConnectedPlayer(guid) : nullptr;
            if (!added || !MisfitIn(group, added))
                return;
            // Not from inside AddMember.
            added->m_Events.AddEventAtOffset([added]
            {
                Group* current = added->GetGroup();
                if (!IsRuled(current))
                    return;
                if (Player* misfit = MisfitIn(current, added))
                    Remove(added, current, Reason(added, misfit));
            }, 100ms);
        }

        void OnDisband(Group* group) override
        {
            if (group)
                Forget(group->GetGUID());
        }
    };
}

void AddSC_mod_individual_progression_groups()
{
    new ProgressionGroups_Finder();
    new ProgressionGroups_World();
    new ProgressionGroups_Player();
    new ProgressionGroups_Group();
}
