#include "global.h"
#include "test/battle.h"
#include "frontier_gc_battle.h"
#include "malloc.h"
#include "string_util.h"

// M4-B1c-1c (gba-gc-extension docs/items.md section 20): the Lab fixtures
// L84-L98 as the GBA builds them for the GC (Init, the code a Dolphin run
// takes): Imposter beside Life Orb in V20 and V21 (strict items refused on
// the GBA, otherwise every item off), the Double reserve, Triple and Rotation
// slots, and the controls. Each built request's length and CRC-32 are
// printed (C1CLAB) for the comparison with the GC's PH9 REQ dump.

#define V19 BATTLE_APP_VERSION_CONSUMABLE_ITEMS
#define V20 BATTLE_APP_VERSION_MOVE_ITEMS
#define V21 BATTLE_APP_VERSION_AFTER_MOVE_HEAL
#define FIRST_C1C_LAB 84
#define LAST_C1C_LAB 98

enum { REFUSED, OFF_IMPOSTER, OFF_ABILITY, OFF_ITEM, SIMULATED };

static const struct { u8 version; u8 verdict; u16 reason; } sExpect[LAST_C1C_LAB + 1] = {
    [84] = {V20, OFF_IMPOSTER},
    [85] = {V21, OFF_IMPOSTER},
    [86] = {V20, REFUSED},
    [87] = {V21, REFUSED},
    [88] = {V21, OFF_IMPOSTER},
    [89] = {V20, REFUSED},
    [90] = {V21, OFF_IMPOSTER},
    [91] = {V21, REFUSED},
    [92] = {V21, OFF_IMPOSTER},
    [93] = {V20, REFUSED},
    [94] = {V21, SIMULATED},
    [95] = {V21, OFF_IMPOSTER},
    [96] = {V21, SIMULATED},
    [97] = {V21, OFF_ABILITY, ABILITY_SHEER_FORCE},
    [98] = {V19, OFF_ITEM, ITEM_LIFE_ORB},
};

static u32 Crc32(const u8 *data, u32 length)
{
    u32 crc = 0xFFFFFFFF;
    for (u32 i = 0; i < length; i++)
    {
        crc ^= data[i];
        for (u32 b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
    }
    return ~crc;
}

// The refusal text ends with the ability's name (gAbilitiesInfo), as the GBA shows it.
static bool32 EndsWithAbility(const u8 *text, u16 ability)
{
    const u8 *name = gAbilitiesInfo[ability].name;
    const u32 n = StringLength(text), k = StringLength(name);
    if (text == NULL || n < k)
        return FALSE;
    for (u32 i = 0; i < k; i++)
        if (text[n - k + i] != name[i])
            return FALSE;
    return TRUE;
}

TEST("GC V21 Lab export: fixtures L84-L98 (Imposter beside Life Orb, Shell Bell, controls)")
{
    enum { CAPACITY = BATTLE_REQUEST_MAX_BYTES(PARTY_SIZE, NUMBER_OF_MON_TYPES) };
    struct FrontierGcExportResult r;
    u32 lab;
    EXPECT_EQ(FrontierGcBattle_TestLabCount(), LAST_C1C_LAB);
    for (lab = FIRST_C1C_LAB; lab <= LAST_C1C_LAB; lab++)
        PARAMETRIZE_LABEL("L%d", lab) {}
    lab = FIRST_C1C_LAB + gFunctionTestRunnerState->runParameter;
    FrontierGcBattle_TestExportFixture(lab, 0, 0, FALSE, TRAINER_CALVIN_1, &r);
    if (sExpect[lab].verdict == REFUSED)
    {
        // Strict items: refused on the GBA before any request is sent.
        EXPECT(!r.built);
        EXPECT(r.request == NULL);
        EXPECT(EndsWithAbility(r.refusal, ABILITY_IMPOSTER));
        Test_MgbaPrintf("C1CLAB L%d refused", lab);
        return;
    }
    EXPECT(r.built);
    EXPECT(r.request != NULL);
    if (r.request == NULL)
        return;
    {
        u8 *bytes = AllocZeroed(CAPACITY);
        const u32 length = battle_request_encode(r.request, bytes, CAPACITY);
        u32 imposter = 0, orbs = 0, bells = 0;
        EXPECT_EQ(r.request->version, sExpect[lab].version);
        EXPECT(r.request->rules & RULE_FIXED_SEED);
        EXPECT_EQ(r.request->battle_id, 0x4C414200u | lab);
        Test_MgbaPrintf("C1CLAB L%d v=%d bytes=%d crc=%d items=%d reason=%d rules=%d", lab, r.request->version, length,
                        Crc32(bytes, length), r.itemState, r.itemReason, r.request->rules);
        // The bytes, for the comparison with the GC's PH9 REQ dump (the save's
        // trainer, the map's environment and each record's OT id differ in a Dolphin run).
        for (u32 at = 0; at < length; at += 16)
        {
            u32 w[4] = {0};
            for (u32 k = 0; k < 16 && at + k < length; k++)
                w[k / 4] |= (u32)bytes[at + k] << (8 * (3 - k % 4));
            Test_MgbaPrintf("C1CLABHEX L%d %d %d %d %d %d", lab, at, w[0], w[1], w[2], w[3]);
        }
        for (u32 side = 0; side < 2; side++)
        {
            const BattleEntry *e = side ? r.request->opponent : r.request->player;
            const u32 count = side ? r.request->opponent_count : r.request->player_count;
            for (u32 i = 0; i < count; i++)
            {
                const u16 held = e[i].record.held_item;
                imposter += e[i].record.ability == ABILITY_IMPOSTER;
                orbs += held == ITEM_LIFE_ORB;
                bells += held == ITEM_SHELL_BELL;
                EXPECT_EQ(e[i].mon.item.source, held);  // the id is kept with its block
                for (u32 m = 0; m < MAX_MON_MOVES; m++)
                    if (e[i].record.moves[m] != MOVE_NONE)
                        EXPECT_EQ(e[i].mon.moves[m].unsupported, 0);
                // Life Orb keeps its two records from V20 (a V19 Life Orb is unsupported), Shell Bell its one.
                if (held == ITEM_LIFE_ORB)
                    EXPECT_EQ(e[i].mon.item.cls, sExpect[lab].version >= V20 ? BICLASS_RECORDS : BICLASS_UNSUPPORTED);
                if (held == ITEM_LIFE_ORB && sExpect[lab].version >= V20)
                    EXPECT_EQ(e[i].mon.item.count, 2);
                if (held == ITEM_SHELL_BELL)
                    EXPECT(e[i].mon.item.cls == BICLASS_RECORDS && e[i].mon.item.count == 1
                           && e[i].mon.item.records[0].hp.op == BIHP_HEAL_DEALT);
            }
        }
        EXPECT_GT(orbs + bells, 0);
        switch (sExpect[lab].verdict)
        {
        case OFF_IMPOSTER:
            EXPECT_GT(imposter, 0);
            EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ABILITY);
            EXPECT_EQ(r.itemReason, ABILITY_IMPOSTER);
            EXPECT(r.request->rules & RULE_IGNORE_ITEMS);
            EXPECT(!(r.request->rules & RULE_STRICT_ITEMS));
            break;
        case OFF_ABILITY:
            EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ABILITY);
            EXPECT_EQ(r.itemReason, sExpect[lab].reason);
            EXPECT(r.request->rules & RULE_IGNORE_ITEMS);
            break;
        case OFF_ITEM:
            EXPECT_EQ(r.itemState, FGC_ITEMS_OFF_ITEM);
            EXPECT_EQ(r.itemReason, sExpect[lab].reason);
            EXPECT(r.request->rules & RULE_IGNORE_ITEMS);
            break;
        case SIMULATED:
            EXPECT_EQ(r.itemState, FGC_ITEMS_SIMULATED);
            EXPECT(r.request->rules & RULE_STRICT_ITEMS);
            EXPECT(!(r.request->rules & RULE_IGNORE_ITEMS));
            break;
        }
        Free(bytes);
    }
    TRY_FREE_AND_SET_NULL(r.request);
}
