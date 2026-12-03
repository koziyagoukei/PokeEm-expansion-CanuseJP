#include "global.h"
#include "test/battle.h"
#include "battle_frontier.h"
#include "frontier_gc_battle.h"
#include "malloc.h"
#include "constants/battle_frontier_mons.h"

// M4-B1c-2a (gba-gc-extension docs/rocky-helmet.md): Rocky Helmet as the
// exporter handles it today (no record: an unsupported item in V17-V21, so
// every item off or, with strict items, refused), and the Battle Frontier
// sets that the proposed V22 gates would touch. Nothing here changes the
// exporter.

#define V17 BATTLE_APP_VERSION_ITEMS
#define V21 BATTLE_APP_VERSION_AFTER_MOVE_HEAL

static void MakeMon(struct Pokemon *mon, u16 species, u8 abilityNum, u16 item, u16 move)
{
    CreateMonWithIVs(mon, species, 50, 0x4D0000 + species, OTID_STRUCT_PLAYER_ID, 31);
    SetMonMoveSlot(mon, move, 0);
    SetMonMoveSlot(mon, MOVE_NONE, 1);
    SetMonMoveSlot(mon, MOVE_NONE, 2);
    SetMonMoveSlot(mon, MOVE_NONE, 3);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    SetMonData(mon, MON_DATA_ABILITY_NUM, &abilityNum);
}

// Today: an unsupported item in every item version, either side, any format.
TEST("GC Rocky Helmet export: V17-V21 send it as unsupported: every item off, strict items refuse")
{
    for (u8 roster = V17; roster <= V21; roster++)
    {
        for (u32 side = 0; side < 2; side++)
        {
            struct FrontierGcExportResult r;
            struct Pokemon *mons = AllocZeroed(2 * sizeof(struct Pokemon));
            MakeMon(&mons[side], SPECIES_SNORLAX, 0, ITEM_ROCKY_HELMET, MOVE_TACKLE);
            MakeMon(&mons[1 - side], SPECIES_MACHAMP, 0, ITEM_NONE, MOVE_TACKLE);
            struct FrontierGcExportTest t = {.roster = roster, .format = BATTLE_FORMAT_SINGLE, .count = 1, .mons = mons};
            FrontierGcBattle_TestExport(&t, &r);
            EXPECT(r.built);
            EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ITEM);
            EXPECT_EQ(r.itemReason, ITEM_ROCKY_HELMET);
            if (r.request != NULL)
            {
                const BattleEntry *e = side ? &r.request->opponent[0] : &r.request->player[0];
                EXPECT(r.request->rules & RULE_IGNORE_ITEMS);
                EXPECT_EQ(e->record.held_item, ITEM_ROCKY_HELMET);
                EXPECT_EQ(e->mon.item.cls, BICLASS_UNSUPPORTED);
                EXPECT_EQ(e->mon.item.source, ITEM_ROCKY_HELMET);
            }
            TRY_FREE_AND_SET_NULL(r.request);
            t.strictItems = TRUE;
            FrontierGcBattle_TestExport(&t, &r);
            EXPECT(!r.built);
            TRY_FREE_AND_SET_NULL(r.request);
            Free(mons);
        }
    }
}

#define TALLY_CHUNK 120

enum {
    T_SETS, T_HOLDERS, T_HOLDER_CONTACT, T_HOLDER_GATED, T_HOLDER_KLUTZ, T_CONTACT,
    T_MAGIC_GUARD, T_MAGIC_GUARD_CONTACT, T_LONG_REACH, T_COPIER, T_COPIER_CONTACT, T_IMPOSTER,
    T_MUMMY, T_NEUTRALIZING_GAS, T_HOLDER_BUILT21, T_HOLDER_OFF21, T_COUNT
};

static bool32 IsCopier(u16 a)
{
    return a == ABILITY_TRACE || a == ABILITY_RECEIVER || a == ABILITY_POWER_OF_ALCHEMY
        || a == ABILITY_WANDERING_SPIRIT || a == ABILITY_IMPOSTER;
}

// For the gate analysis (docs/rocky-helmet.md): each of the 2,040 sets as
// built for a facility battle (level 50, IVs 31), its ability and moves.
TEST("GC Rocky Helmet export tally: Battle Frontier sets and the gate abilities")
{
    u32 chunk, n[T_COUNT] = {0};
    struct Pokemon *mons = AllocZeroed(2 * sizeof(struct Pokemon));
    for (chunk = 0; chunk < (NUM_FRONTIER_MONS + TALLY_CHUNK - 1) / TALLY_CHUNK; chunk++)
        PARAMETRIZE_LABEL("%d", chunk) {}
    chunk = gFunctionTestRunnerState->runParameter;
    for (u32 set = chunk * TALLY_CHUNK; set < (chunk + 1) * TALLY_CHUNK && set < NUM_FRONTIER_MONS; set++)
    {
        bool32 contact = FALSE;
        CreateFacilityMon(&gBattleFrontierMons[set], 50, 31, 0x12345678, 0, &mons[0]);
        const u16 ability = GetMonAbility(&mons[0]);
        const bool32 holder = gBattleFrontierMons[set].heldItem == ITEM_ROCKY_HELMET;
        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            const u16 move = GetMonData(&mons[0], MON_DATA_MOVE1 + m);
            if (move != MOVE_NONE && MoveMakesContact(move))
                contact = TRUE;
        }
        n[T_SETS]++;
        n[T_CONTACT] += contact;
        n[T_MAGIC_GUARD] += ability == ABILITY_MAGIC_GUARD;
        n[T_MAGIC_GUARD_CONTACT] += ability == ABILITY_MAGIC_GUARD && contact;
        n[T_LONG_REACH] += ability == ABILITY_LONG_REACH;
        n[T_COPIER] += IsCopier(ability);
        n[T_COPIER_CONTACT] += IsCopier(ability) && contact;
        n[T_IMPOSTER] += ability == ABILITY_IMPOSTER;
        n[T_MUMMY] += ability == ABILITY_MUMMY || ability == ABILITY_LINGERING_AROMA;
        n[T_NEUTRALIZING_GAS] += ability == ABILITY_NEUTRALIZING_GAS;
        if (holder)
        {
            struct FrontierGcExportResult r;
            n[T_HOLDERS]++;
            n[T_HOLDER_CONTACT] += contact;
            n[T_HOLDER_GATED] += ability == ABILITY_MAGIC_GUARD || ability == ABILITY_LONG_REACH || IsCopier(ability);
            n[T_HOLDER_KLUTZ] += ability == ABILITY_KLUTZ;
            MakeMon(&mons[1], SPECIES_SNORLAX, 0, ITEM_NONE, MOVE_TACKLE);
            const struct FrontierGcExportTest t = {.roster = V21, .format = BATTLE_FORMAT_SINGLE, .count = 1, .mons = mons};
            FrontierGcBattle_TestExport(&t, &r);
            n[T_HOLDER_BUILT21] += r.built;
            n[T_HOLDER_OFF21] += r.built && r.itemState == FGC_ITEMS_OFF_ITEM && r.itemReason == ITEM_ROCKY_HELMET;
            TRY_FREE_AND_SET_NULL(r.request);
        }
    }
    Free(mons);
    EXPECT_EQ(n[T_HOLDER_OFF21], n[T_HOLDER_BUILT21]);  // today every built holder turns items off for the helmet
    Test_MgbaPrintf("RHTALLY chunk=%d sets=%d holders=%d holderContact=%d holderGated=%d holderKlutz=%d contact=%d "
                    "magicGuard=%d magicGuardContact=%d longReach=%d copier=%d copierContact=%d imposter=%d "
                    "mummy=%d neutralizingGas=%d holderBuilt21=%d holderOff21=%d",
                    chunk, n[T_SETS], n[T_HOLDERS], n[T_HOLDER_CONTACT], n[T_HOLDER_GATED], n[T_HOLDER_KLUTZ],
                    n[T_CONTACT], n[T_MAGIC_GUARD], n[T_MAGIC_GUARD_CONTACT], n[T_LONG_REACH], n[T_COPIER],
                    n[T_COPIER_CONTACT], n[T_IMPOSTER], n[T_MUMMY], n[T_NEUTRALIZING_GAS], n[T_HOLDER_BUILT21],
                    n[T_HOLDER_OFF21]);
}

// The moves that copy, swap, replace or suppress abilities could change who
// has Magic Guard, Long Reach or Klutz during a battle; the GC runs none of
// them (each is an unsupported move in every format), so the gates of
// docs/rocky-helmet.md 6 only need the abilities the Pokemon start with.
TEST("GC Rocky Helmet export: ability-changing moves are not run by the GC")
{
    static const u16 moves[] = {MOVE_TRANSFORM, MOVE_SKILL_SWAP, MOVE_ROLE_PLAY, MOVE_ENTRAINMENT, MOVE_DOODLE,
                                MOVE_GASTRO_ACID, MOVE_SIMPLE_BEAM, MOVE_WORRY_SEED, MOVE_CORE_ENFORCER};
    for (u32 i = 0; i < ARRAY_COUNT(moves); i++)
        for (u8 format = BATTLE_FORMAT_SINGLE; format <= BATTLE_FORMAT_ROTATION; format++)
            EXPECT_NE(FrontierGcBattle_TestMoveSupport(V21, format, moves[i]), 0);
}
