#ifndef MOD_INDIVIDUAL_PROGRESSION_HASTE_H
#define MOD_INDIVIDUAL_PROGRESSION_HASTE_H

// Tofu: where a hunter's ranged haste comes from. mod-forever-journal includes this file too, so keep it free of this module's other headers.
//   Before patch 3.1 (stage 14, Kel'Thuzad of Wrath defeated): from the quiver or ammo pouch, while the ranged weapon is one it is for. The 15% every 3.3.5a hunter has (spell 34082) is taken away by RANGED_HASTE_SPELL.
//   From stage 14 on: those 15%, with any ranged weapon. A quiver or pouch gives none.
class Player;

namespace RangedHaste
{
    // Puts both on or takes them off, as the stage and the weapon that is worn say. The result never depends on what was worn before or in what order it was put on.
    void Refresh(Player* player);
}

#endif
