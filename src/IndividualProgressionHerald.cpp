// Tofu: the end of vanilla in the open world. At stage 6 (after C'Thun) the Scourge attacks Stormwind and the Undercity; at stage 7 (after Kel'Thuzad) Highlord Kruul stands before one capital after another.
//
// They are spawns of the vanilla era (tofu_2026_12_27_03_stage_attacks) that only characters of their stage see, meet, and get hurt by. No NPC can attack them or be attacked, so guards never fight something other players cannot see. The core's own city attacks belong to its Scourge Invasion, which is one state for the whole server and stays off.
#include "IndividualProgressionStages.h"
#include "CreatureTextMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"

namespace
{
    constexpr float YELL_RANGE = 250.0f;

    // An AI for a creature that belongs to some stages only.
    struct StageAI : public ScriptedAI
    {
        StageAI(Creature* creature, uint8 from, uint8 until) : ScriptedAI(creature), _from(from), _until(until)
        {
            me->SetImmuneToNPC(true);
        }

        bool Meets(Player const* player) const { return Stages::Is(player, _from, _until); }

        // A respawn puts the template's flags back.
        void JustRespawned() override
        {
            ScriptedAI::JustRespawned();
            me->SetImmuneToNPC(true);
        }

        bool CanBeSeen(Player const* player) override { return Meets(player); }

        // The core lets a creature attack a player who cannot see it.
        bool CanAIAttack(Unit const* target) const override
        {
            Player const* player = target->GetCharmerOrOwnerPlayerOrPlayerItself();
            return player && Meets(player);
        }

        // A yell only the players of these stages hear. Talk() would reach everyone around.
        void YellToStage(uint8 group)
        {
            auto const texts = sCreatureTextMgr->GetTextMap().find(me->GetEntry());
            if (texts == sCreatureTextMgr->GetTextMap().end())
                return;
            auto const lines = texts->second.find(group);
            if (lines == texts->second.end() || lines->second.empty())
                return;
            uint8 const line = lines->second[urand(0, lines->second.size() - 1)].id;

            for (MapReference const& ref : me->GetMap()->GetPlayers())
            {
                Player* player = ref.GetSource();
                if (!player || !player->GetSession() || !player->IsWithinDist(me, YELL_RANGE) || !player->InSamePhase(me) || !Meets(player))
                    continue;
                std::string const text = sCreatureTextMgr->GetLocalizedChatString(me->GetEntry(), me->getGender(), group, line, player->GetSession()->GetSessionDbLocaleIndex());
                WorldPacket data;
                ChatHandler::BuildChatPacket(data, CHAT_MSG_MONSTER_YELL, LANG_UNIVERSAL, me, player, text);
                player->SendDirectMessage(&data);
            }
        }

    protected:
        // A helper of the same stages; its own template's AI would let everyone see it.
        template <class AI>
        Creature* SummonHelper(uint32 entry, Position const& at, TempSummonType type, uint32 duration)
        {
            Creature* helper = me->SummonCreature(entry, at, type, duration);
            if (helper)
                helper->AIM_Initialize(new AI(helper, _from, _until));
            return helper;
        }

        uint8 _from;
        uint8 _until;
    };

    // What a Pallid Horror leaves behind; it offers a quest and does nothing.
    struct StageCrystalAI : public StageAI
    {
        StageCrystalAI(Creature* creature, uint8 from, uint8 until) : StageAI(creature, from, until)
        {
            me->SetReactState(REACT_PASSIVE);
        }

        void AttackStart(Unit* /*who*/) override { }
        void UpdateAI(uint32 /*diff*/) override { }
    };

    struct StageHoundAI : public StageAI
    {
        StageHoundAI(Creature* creature, uint8 from, uint8 until) : StageAI(creature, from, until) { }
    };

    enum HeraldData : uint32
    {
        NPC_FLAMESHOCKER = 16383,
        NPC_CRACKED_CRYSTAL = 16431, // Stormwind
        NPC_FAINT_CRYSTAL = 16531,   // Undercity
        NPC_INFERNAL_HOUND = 19207,

        ZONE_UNDERCITY = 1497,

        // The core's own paths of the Pallid Horror (WorldState.cpp)
        PATH_STORMWIND = 163942, // Trade District
        PATH_UNDERCITY = 163943, // Trade Quarter

        // Pallid Horror and its Flameshockers, as in the core's scourge_invasion.cpp
        SPELL_AURA_OF_FEAR = 28313,
        SPELL_FLAMESHOCKERS_TOUCH = 28314,
        SPELL_FLAMESHOCKERS_REVENGE = 28323,

        // Highlord Kruul
        SPELL_SHADOW_VOLLEY = 22665,
        SPELL_CLEAVE = 20677,
        SPELL_THUNDERCLAP = 23931,
        SPELL_TWISTED_REFLECTION = 21063,
        SPELL_VOID_BOLT = 21066,
        SPELL_RAGE = 21340,
        SPELL_CAPTURE_SOUL = 21054,

        EVENT_HOUNDS = 1,
    };

    struct StageFlameshockerAI : public StageAI
    {
        StageFlameshockerAI(Creature* creature, uint8 from, uint8 until) : StageAI(creature, from, until) { }

        void Reset() override { events.Reset(); }
        void JustEngagedWith(Unit* /*who*/) override { events.ScheduleEvent(SPELL_FLAMESHOCKERS_TOUCH, 2s); }
        void JustDied(Unit* /*killer*/) override { DoCastSelf(SPELL_FLAMESHOCKERS_REVENGE, true); }

        void UpdateAI(uint32 diff) override
        {
            if (!UpdateVictim())
                return;
            events.Update(diff);
            if (events.ExecuteEvent())
            {
                DoCastVictim(SPELL_FLAMESHOCKERS_TOUCH, true);
                events.ScheduleEvent(SPELL_FLAMESHOCKERS_TOUCH, 30s, 45s);
            }
            DoMeleeAttackIfReady();
        }
    };
}

struct npc_ipp_pallid_horror : public StageAI
{
    npc_ipp_pallid_horror(Creature* creature) : StageAI(creature, PROGRESSION_AQ, PROGRESSION_NAXX40), _summons(creature), _started(false), _yell(0) { }

    void JustRespawned() override
    {
        StageAI::JustRespawned();
        _started = false;
    }

    void JustSummoned(Creature* summon) override { _summons.Summon(summon); }
    void SummonedCreatureDespawn(Creature* summon) override { _summons.Despawn(summon); }

    void JustDied(Unit* /*killer*/) override
    {
        _summons.DespawnAll();
        SummonHelper<StageCrystalAI>(me->GetZoneId() == ZONE_UNDERCITY ? NPC_FAINT_CRYSTAL : NPC_CRACKED_CRYSTAL, me->GetPosition(), TEMPSUMMON_TIMED_DESPAWN, 30 * MINUTE * IN_MILLISECONDS);
    }

    void UpdateAI(uint32 diff) override
    {
        if (!_started)
            Start();
        if (!me->IsInCombat() && !me->HasAura(SPELL_AURA_OF_FEAR)) // coming home takes it off
            DoCastSelf(SPELL_AURA_OF_FEAR, true);

        if (_yell <= diff)
        {
            YellToStage(0);
            _yell = urand(65, 300) * IN_MILLISECONDS;
        }
        else
            _yell -= diff;

        if (UpdateVictim())
            DoMeleeAttackIfReady();
    }

private:
    void Start()
    {
        _started = true;
        _yell = 2 * IN_MILLISECONDS;
        _summons.DespawnAll();
        me->GetMotionMaster()->MoveWaypoint(me->GetZoneId() == ZONE_UNDERCITY ? PATH_UNDERCITY : PATH_STORMWIND, false);
        uint32 const count = urand(5, 9);
        for (uint32 i = 0; i < count; ++i)
            if (Creature* shocker = SummonHelper<StageFlameshockerAI>(NPC_FLAMESHOCKER, me->GetPosition(), TEMPSUMMON_CORPSE_TIMED_DESPAWN, MINUTE * IN_MILLISECONDS))
                shocker->GetMotionMaster()->MoveFollow(me, 2.5f, float(i) * 2.0f * float(M_PI) / float(count));
    }

    SummonList _summons;
    bool _started;
    uint32 _yell;
};

struct npc_ipp_highlord_kruul : public StageAI
{
    npc_ipp_highlord_kruul(Creature* creature) : StageAI(creature, PROGRESSION_NAXX40, PROGRESSION_PRE_TBC), _summons(creature), _yell(2 * IN_MILLISECONDS) { }

    void Reset() override
    {
        events.Reset();
        _summons.DespawnAll();
    }

    void JustRespawned() override
    {
        StageAI::JustRespawned();
        _yell = 2 * IN_MILLISECONDS;
    }

    void JustSummoned(Creature* summon) override { _summons.Summon(summon); }
    void SummonedCreatureDespawn(Creature* summon) override { _summons.Despawn(summon); }

    void JustEngagedWith(Unit* /*who*/) override
    {
        YellToStage(0);
        events.ScheduleEvent(EVENT_HOUNDS, 8s);
        events.ScheduleEvent(SPELL_SHADOW_VOLLEY, 10s);
        events.ScheduleEvent(SPELL_CLEAVE, 14s);
        events.ScheduleEvent(SPELL_THUNDERCLAP, 20s);
        events.ScheduleEvent(SPELL_TWISTED_REFLECTION, 25s);
        events.ScheduleEvent(SPELL_VOID_BOLT, 30s);
        events.ScheduleEvent(SPELL_RAGE, 60s);
    }

    void KilledUnit(Unit* /*victim*/) override { DoCastSelf(SPELL_CAPTURE_SOUL, true); }

    void JustDied(Unit* /*killer*/) override
    {
        _summons.DespawnAll();
        Player* recipient = me->GetLootRecipient();
        Group* group = me->GetLootRecipientGroup();
        if (!group)
        {
            if (Meets(recipient))
                Stages::Give(recipient, Stages::KRUUL_KILLED);
            return;
        }
        for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
            if (Player* member = itr->GetSource(); member && member->IsAtGroupRewardDistance(me) && Meets(member))
                Stages::Give(member, Stages::KRUUL_KILLED);
    }

    void UpdateAI(uint32 diff) override
    {
        if (!UpdateVictim())
        {
            if (_yell <= diff)
            {
                YellToStage(0);
                _yell = urand(120, 300) * IN_MILLISECONDS;
            }
            else
                _yell -= diff;
            return;
        }

        events.Update(diff);
        if (me->HasUnitState(UNIT_STATE_CASTING))
            return;

        switch (uint32 const event = events.ExecuteEvent())
        {
            case EVENT_HOUNDS:
                for (uint32 i = 0; i < 3; ++i)
                    if (Creature* hound = SummonHelper<StageHoundAI>(NPC_INFERNAL_HOUND, me->GetNearPosition(5.0f, float(i) * 2.0f), TEMPSUMMON_TIMED_OR_CORPSE_DESPAWN, 5 * MINUTE * IN_MILLISECONDS))
                        if (Unit* target = SelectTarget(SelectTargetMethod::Random, 0))
                            hound->AI()->AttackStart(target);
                events.ScheduleEvent(event, 45s);
                break;
            case SPELL_SHADOW_VOLLEY:
                DoCastAOE(event);
                events.ScheduleEvent(event, 5s);
                break;
            case SPELL_CLEAVE:
                DoCastVictim(event);
                events.ScheduleEvent(event, 7500ms);
                break;
            case SPELL_THUNDERCLAP:
                DoCastAOE(event);
                events.ScheduleEvent(event, 12s);
                break;
            case SPELL_TWISTED_REFLECTION:
                DoCastVictim(event);
                events.ScheduleEvent(event, 30s);
                break;
            case SPELL_VOID_BOLT:
                DoCastVictim(event);
                events.ScheduleEvent(event, 18s);
                break;
            case SPELL_RAGE:
                DoCastSelf(event);
                events.ScheduleEvent(event, 70s);
                break;
            default:
                break;
        }
        DoMeleeAttackIfReady();
    }

private:
    SummonList _summons;
    uint32 _yell;
};

// 22665 Shadow Bolt Volley, 23931 Thunderclap, 28315 Aura of Fear, 28323 Flameshocker's Revenge: leave alone whoever the caster's AI may not attack, so that nobody is hit by something they cannot see. Every other caster hits whom it always did.
class spell_ipp_stage_area : public SpellScript
{
    PrepareSpellScript(spell_ipp_stage_area);

    void Filter(std::list<WorldObject*>& targets)
    {
        Creature* caster = GetCaster() ? GetCaster()->ToCreature() : nullptr;
        if (!caster || !caster->AI())
            return;
        targets.remove_if([caster](WorldObject* target)
        {
            Unit* unit = target->ToUnit();
            return unit && !caster->AI()->CanAIAttack(unit);
        });
    }

    void Register() override
    {
        OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_ipp_stage_area::Filter, EFFECT_ALL, TARGET_UNIT_SRC_AREA_ENEMY);
    }
};

void AddSC_mod_individual_progression_herald()
{
    RegisterCreatureAI(npc_ipp_pallid_horror);
    RegisterCreatureAI(npc_ipp_highlord_kruul);
    RegisterSpellScript(spell_ipp_stage_area);
}
