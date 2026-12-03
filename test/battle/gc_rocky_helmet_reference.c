#include "global.h"
#include "test/battle.h"

// M4-B1c-2a (gba-gc-extension docs/rocky-helmet.md): what this build's
// Expansion does with Rocky Helmet, as references for the GC (request V22,
// not implemented). TryRockyHelmet runs at MOVEEND_ITEM_EFFECTS_TARGET (after
// MOVEEND_ABILITIES): the holder damaged this turn (a substitute's damage
// excluded), the attacker alive, contact (no Protective Pads, not Long
// Reach), no Magic Guard on the attacker; the attacker's non-Dynamax max HP
// / 6, at least 1; the holder may have fainted. Each case below states what
// the code predicts ("Code:"), and the test checks it. No MESSAGE checks
// (the text is Japanese); values are printed as RH_* lines.

#define HELMET(battler) ITEM_POPUP(battler, ITEM_ROCKY_HELMET)

ASSUMPTIONS
{
    ASSUME(GetItemHoldEffect(ITEM_ROCKY_HELMET) == HOLD_EFFECT_ROCKY_HELMET);
    ASSUME(GetItemHoldEffect(ITEM_PROTECTIVE_PADS) == HOLD_EFFECT_PROTECTIVE_PADS);
    ASSUME(MoveMakesContact(MOVE_SCRATCH));
    ASSUME(MoveMakesContact(MOVE_DOUBLE_HIT));
    ASSUME(GetMoveStrikeCount(MOVE_DOUBLE_HIT) == 2);
    ASSUME(MoveMakesContact(MOVE_BREAKING_SWIPE));
    ASSUME(GetMoveTarget(MOVE_BREAKING_SWIPE) == TARGET_BOTH);
    ASSUME(MoveMakesContact(MOVE_STRUGGLE));
    ASSUME(!MoveMakesContact(MOVE_EMBER));
    ASSUME(MoveMakesContact(MOVE_SHADOW_SNEAK));
}

// Code: max HP / 6 (integer division), at least 1 (SetPassiveDamageAmount).
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: a contact hit costs the attacker max HP / 6, at least 1", s16 damage)
{
    u32 maxHP = 600;
    PARAMETRIZE { maxHP = 600; }
    PARAMETRIZE { maxHP = 605; }
    PARAMETRIZE { maxHP = 606; }
    PARAMETRIZE { maxHP = 12; }
    PARAMETRIZE { maxHP = 11; }
    PARAMETRIZE { maxHP = 5; }
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(maxHP); HP(maxHP); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        HP_BAR(opponent);
        HELMET(opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
    } THEN {
        Test_MgbaPrintf("RH_AMOUNT maxhp=%d damage=%d hp=%d", maxHP, results[i].damage, player->hp);
        EXPECT_EQ(results[i].damage, maxHP / 6 ? maxHP / 6 : 1);
    }
}

// Code: no contact, no helmet.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: a non-contact move does not trigger it")
{
    GIVEN {
        PLAYER(SPECIES_CHARIZARD) { MaxHP(600); HP(600); Moves(MOVE_EMBER); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_EMBER); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_EMBER, player);
        HP_BAR(opponent);
        NONE_OF { HELMET(opponent); HP_BAR(player); }
    } THEN {
        EXPECT_EQ(player->hp, 600);
    }
}

// Code: the move end runs per strike (MoveEndMultihitMove resets it): one helmet per strike.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: each strike of a multi-hit move triggers it")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); Moves(MOVE_DOUBLE_HIT); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_DOUBLE_HIT); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DOUBLE_HIT, player);
        HP_BAR(opponent);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
        HP_BAR(opponent);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
    } THEN {
        Test_MgbaPrintf("RH_MULTI hp=%d", player->hp);
        EXPECT_EQ(player->hp, 400);
    }
}

// Code: a strike that misses damages nobody; the helmet does not fire again
// (the reference's own case, without its English message: Lingering Aroma
// takes No Guard away at the first strike, the later strikes miss).
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: a later strike that misses does not trigger it again")
{
    GIVEN {
        ASSUME(MoveMakesContact(MOVE_POPULATION_BOMB));
        ASSUME(GetMoveEffect(MOVE_POPULATION_BOMB) == EFFECT_POPULATION_BOMB);
        PLAYER(SPECIES_MACHAMP) { Ability(ABILITY_NO_GUARD); MaxHP(600); HP(600); Moves(MOVE_POPULATION_BOMB); }
        OPPONENT(SPECIES_OINKOLOGNE) { Ability(ABILITY_LINGERING_AROMA); Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999);
                                       Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_POPULATION_BOMB, WITH_RNG(RNG_ACCURACY, FALSE)); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_POPULATION_BOMB, player);
        HP_BAR(opponent);
        ABILITY_POPUP(opponent, ABILITY_LINGERING_AROMA);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
        NONE_OF { HELMET(opponent); HP_BAR(player); }
    } THEN {
        Test_MgbaPrintf("RH_LATER_MISS hp=%d foe=%d", player->hp, opponent->hp);
        EXPECT_EQ(player->hp, 500);
    }
}

// Code: MOVEEND_ABILITIES (Rough Skin / Iron Barbs, max HP / 8) before MOVEEND_ITEM_EFFECTS_TARGET.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: Rough Skin and Iron Barbs come first, then the helmet")
{
    u32 ability = ABILITY_ROUGH_SKIN;
    PARAMETRIZE { ability = ABILITY_ROUGH_SKIN; }
    PARAMETRIZE { ability = ABILITY_IRON_BARBS; }
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_SNORLAX) { Ability(ability); Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); }
    } SCENE {
        HP_BAR(opponent);
        ABILITY_POPUP(opponent, ability);
        HP_BAR(player, damage: 75);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
    } THEN {
        EXPECT_EQ(player->hp, 425);
    }
}

// Code: TryRockyHelmet needs the attacker alive: Rough Skin's knock-out leaves no helmet.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: an attacker knocked out by Rough Skin takes no helmet damage")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(50); Moves(MOVE_SCRATCH); }
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_SNORLAX) { Ability(ABILITY_ROUGH_SKIN); Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999);
                                    Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); SEND_OUT(player, 1); }
    } SCENE {
        HP_BAR(opponent);
        ABILITY_POPUP(opponent, ABILITY_ROUGH_SKIN);
        HP_BAR(player);
        NONE_OF { HELMET(opponent); }
    } THEN {
        EXPECT_EQ(gBattleMons[B_POSITION_OPPONENT_LEFT].item, ITEM_ROCKY_HELMET);
    }
}

// Code: IsBattlerTurnDamaged(EXCLUDING_SUBSTITUTES): a hit on the substitute does not count.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: a hit on the holder's substitute does not trigger it")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { Level(5); MaxHP(600); HP(600); Moves(MOVE_SCRATCH, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_SUBSTITUTE, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SUBSTITUTE); MOVE(player, MOVE_CELEBRATE); }
        TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SUBSTITUTE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        SUB_HIT(opponent);
        NONE_OF { HELMET(opponent); HP_BAR(player); }
    } THEN {
        EXPECT_EQ(player->hp, 600);
    }
}

// Code: per strike: the first strike breaks the substitute (no helmet), the second hits the holder (helmet).
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: a strike after the substitute breaks triggers it once")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); Moves(MOVE_DOUBLE_HIT, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(40); HP(40); Moves(MOVE_SUBSTITUTE, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(opponent, MOVE_SUBSTITUTE); MOVE(player, MOVE_CELEBRATE); }
        TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, MOVE_DOUBLE_HIT); SEND_OUT(opponent, 1); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DOUBLE_HIT, player);
        SUB_HIT(opponent, subBreak: TRUE);
        HP_BAR(opponent);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
    } THEN {
        Test_MgbaPrintf("RH_SUB_BREAK hp=%d", player->hp);
        EXPECT_EQ(player->hp, 500);
    }
}

// Code: ItemBattleEffects lets Rocky Helmet through for a fainted holder.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: a holder knocked out by the hit still triggers it")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(1); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); SEND_OUT(opponent, 1); }
    } SCENE {
        HP_BAR(opponent);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
    } THEN {
        Test_MgbaPrintf("RH_HOLDER_FAINT hp=%d", player->hp);
        EXPECT_EQ(player->hp, 500);
    }
}

// Code: the helmet knocks the attacker out after the first strike; the next
// strike needs the attacker's HP (MoveEndMultihitMove), so it does not come.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: an attacker knocked out by the helmet ends a multi-hit move")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(50); Moves(MOVE_DOUBLE_HIT); }
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_DOUBLE_HIT); SEND_OUT(player, 1); }
    } SCENE {
        HP_BAR(opponent);
        HELMET(opponent);
        HP_BAR(player, damage: 50);
        NONE_OF { HP_BAR(opponent); HELMET(opponent); }
    } THEN {
        Test_MgbaPrintf("RH_ATTACKER_FAINT foe=%d", gBattleMons[B_POSITION_OPPONENT_LEFT].hp);
    }
}

// Code: CanBattlerAvoidContactEffects (Protective Pads, Long Reach) and the attacker's Magic Guard stop it.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: Protective Pads, Long Reach and Magic Guard stop it")
{
    u32 ability = ABILITY_NONE, item = ITEM_NONE, species = SPECIES_MACHAMP;
    PARAMETRIZE { species = SPECIES_MACHAMP; ability = ABILITY_GUTS; item = ITEM_PROTECTIVE_PADS; }
    PARAMETRIZE { species = SPECIES_DECIDUEYE; ability = ABILITY_LONG_REACH; item = ITEM_NONE; }
    PARAMETRIZE { species = SPECIES_CLEFABLE; ability = ABILITY_MAGIC_GUARD; item = ITEM_NONE; }
    GIVEN {
        PLAYER(species) { Ability(ability); Item(item); MaxHP(600); HP(600); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        HP_BAR(opponent);
        NONE_OF { HELMET(opponent); HP_BAR(player); }
    } THEN {
        EXPECT_EQ(player->hp, 600);
    }
}

// Code: Disguise takes the hit but the holder counts as damaged (the reference's own case;
// a Ghost contact move, since Mimikyu is a Ghost).
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: Disguise takes the hit and the helmet still fires")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); Moves(MOVE_SHADOW_SNEAK); }
        OPPONENT(SPECIES_MIMIKYU) { Ability(ABILITY_DISGUISE); Item(ITEM_ROCKY_HELMET); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SHADOW_SNEAK); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SHADOW_SNEAK, player);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
    } THEN {
        Test_MgbaPrintf("RH_DISGUISE hp=%d", player->hp);
    }
}

// Code: Struggle makes contact: the helmet fires; Struggle's own recoil comes in its move end.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: Struggle (contact) triggers it")
{
    static s16 helmet, recoil;
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_STRUGGLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_STRUGGLE, player);
        HP_BAR(opponent);
        HP_BAR(player, captureDamage: &recoil);
        HELMET(opponent);
        HP_BAR(player, captureDamage: &helmet);
    } THEN {
        Test_MgbaPrintf("RH_STRUGGLE recoil=%d helmet=%d hp=%d", recoil, helmet, player->hp);
        EXPECT_EQ(helmet, 100);
    }
}

// Code: an ally's contact hit on the holder in a Double triggers it on the ally.
DOUBLE_BATTLE_TEST("GC Rocky Helmet reference: an ally's contact hit triggers it")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); Moves(MOVE_SCRATCH, MOVE_CELEBRATE); }
        PLAYER(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_SCRATCH, target: playerRight); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, playerLeft);
        HP_BAR(playerRight);
        HELMET(playerRight);
        HP_BAR(playerLeft, damage: 100);
    }
}

// Code: a spread contact move (Breaking Swipe): the move end runs per target, one helmet each.
DOUBLE_BATTLE_TEST("GC Rocky Helmet reference: a spread contact move triggers each holder's helmet")
{
    GIVEN {
        PLAYER(SPECIES_GARCHOMP) { MaxHP(600); HP(600); Moves(MOVE_BREAKING_SWIPE); }
        PLAYER(SPECIES_WOBBUFFET) { Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_BREAKING_SWIPE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_BREAKING_SWIPE, playerLeft);
        HELMET(opponentLeft);
        HP_BAR(playerLeft, damage: 100);
        HELMET(opponentRight);
        HP_BAR(playerLeft, damage: 100);
    } THEN {
        Test_MgbaPrintf("RH_SPREAD hp=%d", playerLeft->hp);
        EXPECT_EQ(playerLeft->hp, 400);
    }
}

// Copies and changes of abilities (the gates' concern). Code:
//  - an Imposter attacker that copied Magic Guard takes nothing;
//  - a Trace attacker that copied Magic Guard takes nothing;
//  - Mummy on the holder replaces the attacker's Magic Guard at MOVEEND_ABILITIES, before the helmet: it fires;
//  - an Imposter holder that copied Klutz has no usable item: it does not fire.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: Imposter or Trace copying Magic Guard stops it")
{
    u32 species = SPECIES_DITTO, ability = ABILITY_IMPOSTER;
    PARAMETRIZE { species = SPECIES_DITTO; ability = ABILITY_IMPOSTER; }
    PARAMETRIZE { species = SPECIES_PORYGON2; ability = ABILITY_TRACE; }
    GIVEN {
        PLAYER(species) { Ability(ability); MaxHP(600); HP(600); Moves(MOVE_SCRATCH, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_CLEFABLE) { Ability(ABILITY_MAGIC_GUARD); Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999);
                                     Moves(MOVE_SCRATCH, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        HP_BAR(opponent);
        NONE_OF { HELMET(opponent); HP_BAR(player); }
    } THEN {
        Test_MgbaPrintf("RH_COPY_GUARD species=%d ability=%d hp=%d", species, player->ability, player->hp);
        EXPECT_EQ(player->ability, ABILITY_MAGIC_GUARD);
        EXPECT_EQ(player->hp, 600);
    }
}

SINGLE_BATTLE_TEST("GC Rocky Helmet reference: Mummy replaces the attacker's Magic Guard before the helmet")
{
    GIVEN {
        PLAYER(SPECIES_CLEFABLE) { Ability(ABILITY_MAGIC_GUARD); MaxHP(600); HP(600); Moves(MOVE_SHADOW_SNEAK); }
        OPPONENT(SPECIES_COFAGRIGUS) { Ability(ABILITY_MUMMY); Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999);
                                       Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SHADOW_SNEAK); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SHADOW_SNEAK, player);
        HP_BAR(opponent);
        ABILITY_POPUP(opponent, ABILITY_MUMMY);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
    } THEN {
        Test_MgbaPrintf("RH_MUMMY ability=%d hp=%d", player->ability, player->hp);
        EXPECT_EQ(player->ability, ABILITY_MUMMY);
    }
}

SINGLE_BATTLE_TEST("GC Rocky Helmet reference: an Imposter holder that copied Klutz does not use it")
{
    GIVEN {
        PLAYER(SPECIES_LOPUNNY) { Ability(ABILITY_KLUTZ); MaxHP(600); HP(600); Moves(MOVE_SCRATCH, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_DITTO) { Ability(ABILITY_IMPOSTER); Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999);
                                  Moves(MOVE_SCRATCH, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        HP_BAR(opponent);
        NONE_OF { HELMET(opponent); HP_BAR(player); }
    } THEN {
        Test_MgbaPrintf("RH_IMPOSTER_KLUTZ ability=%d hp=%d", opponent->ability, player->hp);
        EXPECT_EQ(opponent->ability, ABILITY_KLUTZ);
        EXPECT_EQ(player->hp, 600);
    }
}

// The faints around the helmet (ABL-G04's Japanese faint texts, as in
// gc_contact_faint_reference.c). Code: the helmet runs at
// MOVEEND_ITEM_EFFECTS_TARGET, the attacker faints in the helmet's script
// (tryfaintmon), the target only at MOVEEND_FAINT_BLOCK, later.
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: faints: the holder at 0 HP, the helmet, then the holder faints")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { MaxHP(96); HP(96); Speed(100); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_CARVANHA) { Ability(ABILITY_SPEED_BOOST); Item(ITEM_ROCKY_HELMET); MaxHP(100); HP(1); Speed(50); }
        OPPONENT(SPECIES_WYNAUT) { Speed(10); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); SEND_OUT(opponent, 1); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        HP_BAR(opponent, hp: 0);
        HELMET(opponent);
        HP_BAR(player, damage: 16);
        MESSAGE("{JPN}{JPN}相手の {JPN}キバニアは 倒れた！");
    } THEN {
        EXPECT_EQ(player->hp, 80);
    }
}

SINGLE_BATTLE_TEST("GC Rocky Helmet reference: faints: Rough Skin, the helmet, then the holder faints")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { MaxHP(96); HP(96); Speed(100); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_CARVANHA) { Ability(ABILITY_ROUGH_SKIN); Item(ITEM_ROCKY_HELMET); MaxHP(100); HP(1); Speed(50); }
        OPPONENT(SPECIES_WYNAUT) { Speed(10); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); SEND_OUT(opponent, 1); }
    } SCENE {
        HP_BAR(opponent, hp: 0);
        ABILITY_POPUP(opponent, ABILITY_ROUGH_SKIN);
        HP_BAR(player, damage: 12);
        HELMET(opponent);
        HP_BAR(player, damage: 16);
        MESSAGE("{JPN}{JPN}相手の {JPN}キバニアは 倒れた！");
    } THEN {
        EXPECT_EQ(player->hp, 68);
    }
}

SINGLE_BATTLE_TEST("GC Rocky Helmet reference: faints: both at 0 HP, the attacker faints first, then the holder")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { MaxHP(96); HP(10); Speed(100); Moves(MOVE_SCRATCH); }
        PLAYER(SPECIES_WYNAUT) { Speed(10); }
        OPPONENT(SPECIES_CARVANHA) { Ability(ABILITY_SPEED_BOOST); Item(ITEM_ROCKY_HELMET); MaxHP(100); HP(1); Speed(50); }
        OPPONENT(SPECIES_WYNAUT) { Speed(10); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); SEND_OUT(player, 1); SEND_OUT(opponent, 1); }
    } SCENE {
        HP_BAR(opponent, hp: 0);
        HELMET(opponent);
        HP_BAR(player, hp: 0);
        MESSAGE("{JPN}{JPN}ソーナンスは 倒れた！");
        MESSAGE("{JPN}{JPN}相手の {JPN}キバニアは 倒れた！");
    } THEN {
        EXPECT_EQ(player->species, SPECIES_WYNAUT);
        EXPECT_EQ(opponent->species, SPECIES_WYNAUT);
    }
}

// Struggle against Rough Skin and the helmet: where Struggle's recoil (max HP
// / 4) sits against both. Measured, not predicted: the GC runs Struggle's
// contact abilities before its recoil (battle_core.c execute_struggle).
SINGLE_BATTLE_TEST("GC Rocky Helmet reference: Struggle: its recoil, then Rough Skin, then the helmet")
{
    GIVEN {
        PLAYER(SPECIES_MACHAMP) { MaxHP(600); HP(600); }
        OPPONENT(SPECIES_SNORLAX) { Ability(ABILITY_ROUGH_SKIN); Item(ITEM_ROCKY_HELMET); MaxHP(999); HP(999);
                                    Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_STRUGGLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_STRUGGLE, player);
        HP_BAR(opponent);
        HP_BAR(player, damage: 150);
        ABILITY_POPUP(opponent, ABILITY_ROUGH_SKIN);
        HP_BAR(player, damage: 75);
        HELMET(opponent);
        HP_BAR(player, damage: 100);
    } THEN {
        EXPECT_EQ(player->hp, 275);
    }
}
