#include "global.h"
#include "test/battle.h"

// M4-B1c-1b-fix2 (gba-gc-extension docs/items.md section 19): what Expansion
// does with an Imposter Life Orb holder. Imposter copies the target's ability
// on entry; a copied Sheer Force skips Life Orb's loss after a move it boosts
// (MOVEEND_SHEER_FORCE jumps past MOVEEND_LIFE_ORB_SHELL_BELL) but not after
// one it does not; a copied Magic Guard stops the loss (TryLifeOrb). The GC
// runs neither, so the exporter turns every item off for such a holder. No
// MESSAGE checks (the text is Japanese); the values are printed as IL_* lines.

ASSUMPTIONS
{
    ASSUME(gItemsInfo[ITEM_LIFE_ORB].holdEffect == HOLD_EFFECT_LIFE_ORB);
    ASSUME(MoveIsAffectedBySheerForce(MOVE_FLAMETHROWER));
    ASSUME(!MoveIsAffectedBySheerForce(MOVE_TACKLE));
}

SINGLE_BATTLE_TEST("GC Imposter Life Orb reference: a copied Sheer Force skips the loss after the moves it boosts", s16 hp)
{
    u32 move = MOVE_FLAMETHROWER;
    PARAMETRIZE { move = MOVE_FLAMETHROWER; }
    PARAMETRIZE { move = MOVE_TACKLE; }
    GIVEN {
        PLAYER(SPECIES_DITTO) { Ability(ABILITY_IMPOSTER); MaxHP(400); HP(100); Item(ITEM_LIFE_ORB);
                                Moves(MOVE_FLAMETHROWER, MOVE_TACKLE, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_NIDOKING) { Ability(ABILITY_SHEER_FORCE); MaxHP(999); HP(999);
                                     Moves(MOVE_FLAMETHROWER, MOVE_TACKLE, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent);
        if (move == MOVE_FLAMETHROWER)
            NOT HP_BAR(player);
        else
            HP_BAR(player, damage: 40);
    } THEN {
        results[i].hp = player->hp;
        Test_MgbaPrintf("IL_SHEER move=%d ability=%d hp=%d", move, player->ability, player->hp);
        EXPECT_EQ(player->ability, ABILITY_SHEER_FORCE);
        EXPECT_EQ(player->hp, move == MOVE_FLAMETHROWER ? 100 : 60);
    }
}

SINGLE_BATTLE_TEST("GC Imposter Life Orb reference: a copied Magic Guard stops the loss")
{
    GIVEN {
        PLAYER(SPECIES_DITTO) { Ability(ABILITY_IMPOSTER); MaxHP(400); HP(100); Item(ITEM_LIFE_ORB); }
        OPPONENT(SPECIES_CLEFABLE) { Ability(ABILITY_MAGIC_GUARD); MaxHP(999); HP(999); Moves(MOVE_TACKLE, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent);
        NOT HP_BAR(player);
    } THEN {
        Test_MgbaPrintf("IL_GUARD ability=%d hp=%d", player->ability, player->hp);
        EXPECT_EQ(player->ability, ABILITY_MAGIC_GUARD);
        EXPECT_EQ(player->hp, 100);
    }
}

// Without Imposter (Limber), the same holder loses max HP / 10 after Flamethrower.
SINGLE_BATTLE_TEST("GC Imposter Life Orb reference: Ditto with Limber loses 40")
{
    GIVEN {
        PLAYER(SPECIES_DITTO) { Ability(ABILITY_LIMBER); MaxHP(400); HP(100); Item(ITEM_LIFE_ORB);
                                Moves(MOVE_FLAMETHROWER); }
        OPPONENT(SPECIES_NIDOKING) { Ability(ABILITY_SHEER_FORCE); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_FLAMETHROWER); }
    } SCENE {
        HP_BAR(opponent);
        HP_BAR(player, damage: 40);
    } THEN {
        EXPECT_EQ(player->hp, 60);
    }
}
