#include "global.h"
#include "test/battle.h"
#include "battle_frontier.h"
#include "frontier_gc_battle.h"
#include "malloc.h"
#include "constants/battle_frontier_mons.h"

// M4-B1c-1b-fix2 (gba-gc-extension docs/items.md section 19): Imposter copies
// its target's ability on entry. A copied Sheer Force skips Life Orb's loss
// after the moves it boosts (MOVEEND_SHEER_FORCE jumps past
// MOVEEND_LIFE_ORB_SHELL_BELL), a copied Magic Guard stops it (TryLifeOrb),
// and the copy follows the target and its switches. The GC runs none of it,
// so an Imposter holder of an after-move damage record (Life Orb, V20 and
// V21) turns every item off (strict items: refused), whatever the foe's
// ability. This is an exporter gate only: the request formats and the GC's
// battle are unchanged.

#define V17 BATTLE_APP_VERSION_ITEMS
#define V18 BATTLE_APP_VERSION_END_TURN_ITEMS
#define V19 BATTLE_APP_VERSION_CONSUMABLE_ITEMS
#define V20 BATTLE_APP_VERSION_MOVE_ITEMS
#define V21 BATTLE_APP_VERSION_AFTER_MOVE_HEAL

static void MakeMon(struct Pokemon *mon, u16 species, u8 abilityNum, u16 item)
{
    CreateMonWithIVs(mon, species, 50, 0x4D0000 + species, OTID_STRUCT_PLAYER_ID, 31);
    SetMonMoveSlot(mon, MOVE_TACKLE, 0);
    SetMonMoveSlot(mon, MOVE_NONE, 1);
    SetMonMoveSlot(mon, MOVE_NONE, 2);
    SetMonMoveSlot(mon, MOVE_NONE, 3);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    SetMonData(mon, MON_DATA_ABILITY_NUM, &abilityNum);
}

// `count` Pokemon per side: Nidoking (Sheer Force, no item) everywhere but at
// `index` (0 .. 2 * count - 1: the player's first, then the opponent's), which
// holds `item` as `species` / `abilityNum`.
static void ExportAt(struct FrontierGcExportResult *r, u8 roster, u8 format, u8 count, u32 index, u16 species,
                     u8 abilityNum, u16 item, bool8 strict)
{
    struct Pokemon *mons = AllocZeroed(2 * count * sizeof(struct Pokemon));
    for (u32 i = 0; i < 2u * count; i++)
    {
        if (i == index)
            MakeMon(&mons[i], species, abilityNum, item);
        else
            MakeMon(&mons[i], SPECIES_NIDOKING, 2, ITEM_NONE);
    }
    const struct FrontierGcExportTest t = {.roster = roster, .format = format, .count = count, .strictItems = strict,
                                           .mons = mons};
    FrontierGcBattle_TestExport(&t, r);
    Free(mons);
}

static const BattleEntry *EntryAt(const BattleRequest *q, u8 count, u32 index)
{
    return index < count ? &q->player[index] : &q->opponent[index - count];
}

// Built, every item off for Imposter (announced: RULE_IGNORE_ITEMS), the held
// item and its records kept; and refused when strict items are on.
static void ExpectImposterOff(u8 roster, u8 format, u8 count, u32 index)
{
    struct FrontierGcExportResult r;
    ExportAt(&r, roster, format, count, index, SPECIES_DITTO, 2, ITEM_LIFE_ORB, FALSE);
    EXPECT(r.built);
    EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ABILITY);
    EXPECT_EQ(r.itemReason, ABILITY_IMPOSTER);
    EXPECT(r.request != NULL);
    if (r.request != NULL)
    {
        const BattleEntry *e = EntryAt(r.request, count, index);
        EXPECT(r.request->rules & RULE_IGNORE_ITEMS);
        EXPECT(!(r.request->rules & RULE_STRICT_ITEMS));
        EXPECT_EQ(r.request->version, roster);
        EXPECT_EQ(e->record.ability, ABILITY_IMPOSTER);
        EXPECT_EQ(e->record.held_item, ITEM_LIFE_ORB);
        EXPECT_EQ(e->mon.item.cls, BICLASS_RECORDS);
        EXPECT_EQ(e->mon.item.source, ITEM_LIFE_ORB);
    }
    TRY_FREE_AND_SET_NULL(r.request);
    ExportAt(&r, roster, format, count, index, SPECIES_DITTO, 2, ITEM_LIFE_ORB, TRUE);
    EXPECT(!r.built);
    EXPECT(r.refusal != NULL);
    EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ABILITY);
    EXPECT_EQ(r.itemReason, ABILITY_IMPOSTER);
    TRY_FREE_AND_SET_NULL(r.request);
}

// Codex's eight: V20 / V21, the player's / the opponent's, strict items on / off.
TEST("GC Imposter Life Orb export: V20 and V21, either side: every item off, strict items refuse it")
{
    u8 roster = V20;
    u32 index = 0;
    PARAMETRIZE_LABEL("%s", "V20 player") { roster = V20; index = 0; }
    PARAMETRIZE_LABEL("%s", "V20 opponent") { roster = V20; index = 1; }
    PARAMETRIZE_LABEL("%s", "V21 player") { roster = V21; index = 0; }
    PARAMETRIZE_LABEL("%s", "V21 opponent") { roster = V21; index = 1; }
    ExpectImposterOff(roster, BATTLE_FORMAT_SINGLE, 1, index);
}

// Not only in front: a Double reserve, and every Triple and Rotation slot.
TEST("GC Imposter Life Orb export: a Double reserve and the Triple and Rotation slots are seen")
{
    u8 roster = V20, format = BATTLE_FORMAT_DOUBLE;
    u32 index = 2;
    PARAMETRIZE_LABEL("%s", "V20 Double player reserve") { roster = V20; format = BATTLE_FORMAT_DOUBLE; index = 2; }
    PARAMETRIZE_LABEL("%s", "V21 Double player reserve") { roster = V21; format = BATTLE_FORMAT_DOUBLE; index = 2; }
    PARAMETRIZE_LABEL("%s", "V21 Double opponent reserve") { roster = V21; format = BATTLE_FORMAT_DOUBLE; index = 5; }
    PARAMETRIZE_LABEL("%s", "V20 Triple player 2") { roster = V20; format = BATTLE_FORMAT_TRIPLE; index = 1; }
    PARAMETRIZE_LABEL("%s", "V21 Triple player 3") { roster = V21; format = BATTLE_FORMAT_TRIPLE; index = 2; }
    PARAMETRIZE_LABEL("%s", "V21 Triple opponent 2") { roster = V21; format = BATTLE_FORMAT_TRIPLE; index = 4; }
    PARAMETRIZE_LABEL("%s", "V20 Rotation opponent 3") { roster = V20; format = BATTLE_FORMAT_ROTATION; index = 5; }
    PARAMETRIZE_LABEL("%s", "V21 Rotation player 2") { roster = V21; format = BATTLE_FORMAT_ROTATION; index = 1; }
    PARAMETRIZE_LABEL("%s", "V21 Rotation player 3") { roster = V21; format = BATTLE_FORMAT_ROTATION; index = 2; }
    ExpectImposterOff(roster, format, 3, index);
}

// The gate is the holder's: a foe with no Sheer Force or Magic Guard changes nothing.
TEST("GC Imposter Life Orb export: whatever the foe's ability")
{
    static const struct { u16 species; u8 slot; } foes[] = {
        {SPECIES_SNORLAX, 0},   // Immunity
        {SPECIES_CLEFABLE, 1},  // Magic Guard, which Imposter would copy
        {SPECIES_NIDOKING, 0},  // Poison Point
    };
    for (u32 i = 0; i < ARRAY_COUNT(foes); i++)
    {
        for (u8 roster = V20; roster <= V21; roster++)
        {
            struct FrontierGcExportResult r;
            struct Pokemon *mons = AllocZeroed(2 * sizeof(struct Pokemon));
            MakeMon(&mons[0], SPECIES_DITTO, 2, ITEM_LIFE_ORB);
            MakeMon(&mons[1], foes[i].species, foes[i].slot, ITEM_NONE);
            const struct FrontierGcExportTest t = {.roster = roster, .format = BATTLE_FORMAT_SINGLE, .count = 1,
                                                   .mons = mons};
            FrontierGcBattle_TestExport(&t, &r);
            EXPECT(r.built);
            EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ABILITY);
            EXPECT_EQ(r.itemReason, ABILITY_IMPOSTER);
            TRY_FREE_AND_SET_NULL(r.request);
            Free(mons);
        }
    }
}

// The controls: what the gate leaves as it was.
TEST("GC Imposter Life Orb export: Imposter with no item, Leftovers, Focus Sash or Sitrus Berry stays simulated")
{
    static const u16 items[] = {ITEM_NONE, ITEM_LEFTOVERS, ITEM_FOCUS_SASH, ITEM_SITRUS_BERRY, ITEM_CHOICE_SCARF};
    for (u32 i = 0; i < ARRAY_COUNT(items); i++)
    {
        for (u8 roster = V20; roster <= V21; roster++)
        {
            struct FrontierGcExportResult r;
            ExportAt(&r, roster, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_DITTO, 2, items[i], FALSE);
            EXPECT(r.built);
            if (items[i] == ITEM_CHOICE_SCARF)
                EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ITEM);  // unsupported item, as before
            else
                EXPECT_EQ(r.itemState, FGC_ITEMS_SIMULATED);
            TRY_FREE_AND_SET_NULL(r.request);
        }
    }
}

TEST("GC Imposter Life Orb export: Shell Bell with Imposter stays off; a plain Life Orb holder stays simulated")
{
    struct FrontierGcExportResult r;
    ExportAt(&r, V21, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_DITTO, 2, ITEM_SHELL_BELL, FALSE);
    EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ABILITY);
    EXPECT_EQ(r.itemReason, ABILITY_IMPOSTER);
    TRY_FREE_AND_SET_NULL(r.request);
    ExportAt(&r, V20, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_DITTO, 2, ITEM_SHELL_BELL, FALSE);
    EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ITEM);  // no Shell Bell before V21
    EXPECT_EQ(r.itemReason, ITEM_SHELL_BELL);
    TRY_FREE_AND_SET_NULL(r.request);
    for (u8 roster = V20; roster <= V21; roster++)
    {
        // Ditto with Limber (no Imposter) and Snorlax with Immunity: Life Orb simulated, strict too.
        ExportAt(&r, roster, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_DITTO, 0, ITEM_LIFE_ORB, TRUE);
        EXPECT(r.built);
        EXPECT_EQ(r.itemState, FGC_ITEMS_SIMULATED);
        EXPECT(r.request != NULL && !(r.request->rules & RULE_IGNORE_ITEMS));
        TRY_FREE_AND_SET_NULL(r.request);
        ExportAt(&r, roster, BATTLE_FORMAT_SINGLE, 1, 1, SPECIES_SNORLAX, 0, ITEM_LIFE_ORB, TRUE);
        EXPECT(r.built);
        EXPECT_EQ(r.itemState, FGC_ITEMS_SIMULATED);
        TRY_FREE_AND_SET_NULL(r.request);
    }
}

TEST("GC Imposter Life Orb export: Magic Guard, Sheer Force, Trace and Color Change keep their verdicts")
{
    struct FrontierGcExportResult r;
    // Magic Guard keeps Shell Bell (V21) and turns Life Orb's loss off (V20 rule).
    ExportAt(&r, V21, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_CLEFABLE, 1, ITEM_SHELL_BELL, TRUE);
    EXPECT(r.built);
    EXPECT_EQ(r.itemState, FGC_ITEMS_SIMULATED);
    TRY_FREE_AND_SET_NULL(r.request);
    for (u8 roster = V20; roster <= V21; roster++)
    {
        static const struct { u16 species; u8 slot; u16 ability; } holders[] = {
            {SPECIES_CLEFABLE, 1, ABILITY_MAGIC_GUARD},
            {SPECIES_NIDOKING, 2, ABILITY_SHEER_FORCE},
            {SPECIES_PORYGON, 0, ABILITY_TRACE},
        };
        for (u32 i = 0; i < ARRAY_COUNT(holders); i++)
        {
            ExportAt(&r, roster, BATTLE_FORMAT_SINGLE, 1, 0, holders[i].species, holders[i].slot, ITEM_LIFE_ORB, FALSE);
            EXPECT(r.built);
            EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ABILITY);
            EXPECT_EQ(r.itemReason, holders[i].ability);
            TRY_FREE_AND_SET_NULL(r.request);
        }
        // The other type changers keep Life Orb simulated (their V20 rule: only typed records).
        ExportAt(&r, roster, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_KECLEON, 0, ITEM_LIFE_ORB, TRUE);
        EXPECT(r.built);
        EXPECT(r.request != NULL && r.request->player[0].record.ability == ABILITY_COLOR_CHANGE);
        EXPECT_EQ(r.itemState, FGC_ITEMS_SIMULATED);
        TRY_FREE_AND_SET_NULL(r.request);
    }
}

// V17 .. V19 have no Life Orb (unsupported item): Imposter or not, the same verdict.
TEST("GC Imposter Life Orb export: V17 to V19 unchanged")
{
    for (u8 roster = V17; roster <= V19; roster++)
    {
        struct FrontierGcExportResult imp, plain;
        ExportAt(&imp, roster, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_DITTO, 2, ITEM_LIFE_ORB, FALSE);
        ExportAt(&plain, roster, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_SNORLAX, 0, ITEM_LIFE_ORB, FALSE);
        EXPECT(imp.built && plain.built);
        EXPECT_EQ(imp.itemState, FGC_ITEMS_OFF_ITEM);
        EXPECT_EQ(imp.itemReason, ITEM_LIFE_ORB);
        EXPECT_EQ(plain.itemState, imp.itemState);
        EXPECT_EQ(plain.itemReason, imp.itemReason);
        TRY_FREE_AND_SET_NULL(imp.request);
        TRY_FREE_AND_SET_NULL(plain.request);
        // Imposter with a V18 / V19 record (Leftovers) still simulated.
        ExportAt(&imp, roster, BATTLE_FORMAT_SINGLE, 1, 0, SPECIES_DITTO, 2, ITEM_LEFTOVERS, FALSE);
        EXPECT_EQ(imp.itemState, roster >= V18 ? FGC_ITEMS_SIMULATED : FGC_ITEMS_OFF_ITEM);
        TRY_FREE_AND_SET_NULL(imp.request);
    }
}

#define TALLY_CHUNK 120

static bool32 StrictStarts(const BattleRequest *q)
{
    const BattleEntry *lead = &q->player[0];
    for (u32 m = 0; m < MAX_MON_MOVES; m++)
        if (lead->record.moves[m] != MOVE_NONE && lead->mon.moves[m].unsupported != 0)
            return FALSE;
    return lead->mon.ability.cls != BACLASS_UNSUPPORTED && q->opponent[0].mon.ability.cls != BACLASS_UNSUPPORTED;
}

// The 2,040 Battle Frontier sets against a plain Snorlax, V20 and V21: built,
// items simulated with no normalisation, built with strict items, built with
// every strict rule (items, abilities, moves), Life Orb and Shell Bell
// holders simulated, and the Imposter holders of each item.
TEST("GC Imposter Life Orb export tally: Battle Frontier sets")
{
    u32 chunk, n[2][7] = {0}, impOrb = 0, impAny = 0;
    struct Pokemon *mons = AllocZeroed(2 * sizeof(struct Pokemon));
    for (chunk = 0; chunk < (NUM_FRONTIER_MONS + TALLY_CHUNK - 1) / TALLY_CHUNK; chunk++)
        PARAMETRIZE_LABEL("%d", chunk) {}
    chunk = gFunctionTestRunnerState->runParameter;
    for (u32 set = chunk * TALLY_CHUNK; set < (chunk + 1) * TALLY_CHUNK && set < NUM_FRONTIER_MONS; set++)
    {
        const u16 item = gBattleFrontierMons[set].heldItem;
        CreateFacilityMon(&gBattleFrontierMons[set], 50, 31, 0x12345678, 0, &mons[0]);
        MakeMon(&mons[1], SPECIES_SNORLAX, 0, ITEM_NONE);
        impAny += GetMonAbility(&mons[0]) == ABILITY_IMPOSTER;
        impOrb += GetMonAbility(&mons[0]) == ABILITY_IMPOSTER && item == ITEM_LIFE_ORB;
        for (u32 v = 0; v < 2; v++)
        {
            struct FrontierGcExportResult r;
            const u8 roster = v ? V21 : V20;
            const struct FrontierGcExportTest t = {.roster = roster, .format = BATTLE_FORMAT_SINGLE, .count = 1,
                                                   .mons = mons};
            const struct FrontierGcExportTest s = {.roster = roster, .format = BATTLE_FORMAT_SINGLE, .count = 1,
                                                   .strictItems = TRUE, .mons = mons};
            const struct FrontierGcExportTest a = {.roster = roster, .format = BATTLE_FORMAT_SINGLE, .count = 1,
                                                   .strictItems = TRUE, .strictAll = TRUE, .mons = mons};
            FrontierGcBattle_TestExport(&t, &r);
            n[v][0] += r.built;
            n[v][1] += r.built && r.itemState == FGC_ITEMS_SIMULATED;
            n[v][4] += r.built && r.itemState == FGC_ITEMS_SIMULATED && item == ITEM_LIFE_ORB;
            n[v][5] += r.built && r.itemState == FGC_ITEMS_SIMULATED && item == ITEM_SHELL_BELL;
            n[v][6] += r.built && r.itemState == FGC_ITEMS_OFF_ABILITY && r.itemReason == ABILITY_IMPOSTER;
            TRY_FREE_AND_SET_NULL(r.request);
            FrontierGcBattle_TestExport(&s, &r);
            n[v][2] += r.built;
            TRY_FREE_AND_SET_NULL(r.request);
            // The GC refuses an unsupported ability or move under the strict rules
            // (as gc_v20_coverage.c counts "strict": the battle starts).
            FrontierGcBattle_TestExport(&a, &r);
            n[v][3] += r.built && r.request != NULL && StrictStarts(r.request);
            TRY_FREE_AND_SET_NULL(r.request);
        }
    }
    Free(mons);
    EXPECT_EQ(impOrb, 0);  // no Frontier set holds Life Orb with Imposter
    Test_MgbaPrintf("TALLYF2 chunk=%d impAny=%d impOrb=%d "
                    "v20 built=%d sim=%d strictItems=%d strictAll=%d orbSim=%d bellSim=%d offImposter=%d "
                    "v21 built=%d sim=%d strictItems=%d strictAll=%d orbSim=%d bellSim=%d offImposter=%d",
                    chunk, impAny, impOrb, n[0][0], n[0][1], n[0][2], n[0][3], n[0][4], n[0][5], n[0][6],
                    n[1][0], n[1][1], n[1][2], n[1][3], n[1][4], n[1][5], n[1][6]);
}
