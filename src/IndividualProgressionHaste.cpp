#include "IndividualProgressionHaste.h"
#include "Bag.h"
#include "GlobalScript.h"
#include "IndividualProgression.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace
{
    // The passive spells of a quiver or ammo pouch: ranged haste that needs a certain ranged weapon.
    bool IsAmmoBagHaste(SpellInfo const* spell)
    {
        return spell->EquippedItemClass == ITEM_CLASS_WEAPON && spell->HasAura(SPELL_AURA_MOD_RANGED_AMMO_HASTE);
    }
}

void RangedHaste::Refresh(Player* player)
{
    if (!player || !player->IsInWorld() || !sIndividualProgression->enabled)
        return;

    bool const fromBags = !sIndividualProgression->hasPassedProgression(player, PROGRESSION_WOTLK_TIER_1);

    if (player->getClass() == CLASS_HUNTER && player->HasAura(RANGED_HASTE_SPELL) != fromBags)
    {
        if (fromBags)
            player->CastSpell(player, RANGED_HASTE_SPELL, true);
        else
            player->RemoveAurasDueToSpell(RANGED_HASTE_SPELL);
    }

    Item const* weapon = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
    for (uint8 slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
    {
        Item* bag = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!bag)
            continue;
        for (auto const& effect : bag->GetTemplate()->Spells)
        {
            if (effect.SpellId <= 0 || effect.SpellTrigger != ITEM_SPELLTRIGGER_ON_EQUIP)
                continue;
            SpellInfo const* spell = sSpellMgr->GetSpellInfo(effect.SpellId);
            if (!spell || !IsAmmoBagHaste(spell))
                continue;
            bool const wanted = fromBags && weapon && !weapon->IsBroken() && weapon->IsFitToSpellRequirements(spell);
            if (player->HasAura(spell->Id, ObjectGuid::Empty, bag->GetGUID()) == wanted)
                continue;
            if (wanted)
                player->CastSpell(player, spell, true, bag);
            else
                player->RemoveAurasDueToItemSpell(spell->Id, bag->GetGUID());
        }
    }
}

namespace
{
    class ProgressionHaste_GlobalScript : public GlobalScript
    {
    public:
        ProgressionHaste_GlobalScript() : GlobalScript("ProgressionHaste_GlobalScript", { GLOBALHOOK_ON_LOAD_SPELL_CUSTOM_ATTR }) { }

        // Its row asks for a bow or crossbow. With that, guns kept the 15%, and the core took it off or left it on by the order in which weapons were worn.
        void OnLoadSpellCustomAttr(SpellInfo* spell) override
        {
            if (spell->Id != RANGED_HASTE_SPELL)
                return;
            spell->EquippedItemClass = -1;
            spell->EquippedItemSubClassMask = 0;
        }
    };
}

void AddSC_mod_individual_progression_haste()
{
    new ProgressionHaste_GlobalScript();
}
