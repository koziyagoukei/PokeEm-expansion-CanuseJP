#include "global.h"
#include "frontier_dynamax_suitability.h"
#include "frontier_guest.h"
#include "main.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_main.h"
#include "battle_frontier.h"
#include "battle_setup.h"
#include "battle_dome.h"
#include "battle_factory.h"
#include "battle_partner.h"
#include "battle_pyramid.h"
#include "battle_tent.h"
#include "battle_tower.h"
#include "battle_transition.h"
#include "event_data.h"
#include "frontier_util.h"
#include "overworld.h"
#include "script.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "trainer_util.h"
#include "constants/abilities.h"
#include "constants/battle_frontier.h"
#include "constants/battle_frontier_mons.h"
#include "constants/battle_pike.h"
#include "constants/flags.h"
#include "constants/frontier_role_tags.h"

#include "data/battle_frontier/battle_frontier_role_tags.h"

STATIC_ASSERT(ARRAY_COUNT(sFrontierRoleTags) == NUM_FRONTIER_MONS, FrontierRoleTagCount);
#include "constants/battle_tent_mons.h"

static void FillTrainerParty(u16 trainerId, enum BattleTrainer trainer, u8 monCount);
static u8 GetForcedFrontierMonPoolFilter(u8 partySlot, u8 monCount);
static bool32 TryGetOpponentPartySlot(const struct Pokemon *mon, enum BattleTrainer *trainer, u32 *slot);
static void ClearFacilityOpponentGimmickSources(void);
static void MarkFrontierOpponentPartyGimmicksForTrainer(enum BattleTrainer trainer);
static void SetFacilityMonGimmickAvailability(const struct TrainerMon *fmon, struct Pokemon *mon);
static void ApplyFrontierOpponentIVPenalty(void);
static void RestoreFactoryOpponentIVs(void);

// EWRAM vars.
EWRAM_DATA const struct BattleFrontierTrainer *gFacilityTrainers = NULL;
EWRAM_DATA const struct TrainerMon *gFacilityTrainerMons = NULL;

// IWRAM common
COMMON_DATA u16 gFrontierTempParty[MAX_FRONTIER_PARTY_SIZE] = {0};

EWRAM_DATA static const struct TrainerMon *sFacilityOpponentMonSources[MAX_BATTLE_TRAINERS][PARTY_SIZE] = {0};
static EWRAM_DATA u16 sFrontierOpponentRoleTags[PARTY_SIZE] = {0};
static EWRAM_DATA u32 sFactoryOpponentOriginalIVs[FRONTIER_PARTY_SIZE] = {0};
static EWRAM_DATA bool8 sRestoreFactoryOpponentIVs = FALSE;
static EWRAM_DATA u8 sFactoryOpponentOriginalEVs[FRONTIER_PARTY_SIZE][NUM_STATS] = {0};
static EWRAM_DATA bool8 sRestoreFactoryOpponentEVs = FALSE;

static u8 GetFrontierOpponentIVPenalty(u32 facility, u32 streak)
{
    u32 round;

    if (facility >= NUM_FRONTIER_FACILITIES)
        return 0;
    if (facility == FRONTIER_FACILITY_DOME)
        round = streak;
    else if (facility == FRONTIER_FACILITY_PIKE)
        round = streak / NUM_PIKE_ROOMS;
    else
        round = streak / FRONTIER_STAGES_PER_CHALLENGE;

    if (round < 2)
        return 30;
    if (round < 4)
        return 20;
    if (round < 6)
        return 10;
    return 0;
}

static const enum BattleTrainer sFrontierOpponents[] = {B_TRAINER_OPPONENT_A, B_TRAINER_OPPONENT_B};

// Opponent handicaps only apply to local Frontier trainer battles.
static bool32 CanHandicapFrontierOpponents(u32 facility, u32 mode)
{
    return (gBattleTypeFlags & BATTLE_TYPE_FRONTIER)
        && (gBattleTypeFlags & BATTLE_TYPE_TRAINER)
        && !(gBattleTypeFlags & (BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED | BATTLE_TYPE_RECORDED_LINK))
        && facility < NUM_FRONTIER_FACILITIES
        && mode < FRONTIER_MODE_LINK_MULTIS
        && (facility == FRONTIER_FACILITY_TOWER || mode <= FRONTIER_MODE_DOUBLES)
        && gSaveBlock2Ptr->frontier.lvlMode < FRONTIER_LVL_MODE_COUNT;
}

static void ApplyFrontierOpponentIVPenalty(void)
{
    const enum BattleTrainer *trainers = sFrontierOpponents;
    u32 facility = VarGet(VAR_FRONTIER_FACILITY);
    u32 mode = VarGet(VAR_FRONTIER_BATTLE_MODE);
    u32 penalty, trainer, slot, stat;

    sRestoreFactoryOpponentIVs = FALSE;
    if (!CanHandicapFrontierOpponents(facility, mode))
        return;

    penalty = GetFrontierOpponentIVPenalty(facility, GetCurrentFacilityWinStreak());
    if (penalty == 0)
        return;

    // Apply once, after all set-specific IV overrides and party reconstruction.
    for (trainer = 0; trainer < ARRAY_COUNT(sFrontierOpponents); trainer++)
    {
        for (slot = 0; slot < PARTY_SIZE; slot++)
        {
            struct Pokemon *mon = &gParties[trainers[trainer]][slot];
            if (GetMonData(mon, MON_DATA_SPECIES_OR_EGG) == SPECIES_NONE
                || GetMonData(mon, MON_DATA_IS_EGG))
                continue;

            if (facility == FRONTIER_FACILITY_FACTORY && trainers[trainer] == B_TRAINER_OPPONENT_A && slot < FRONTIER_PARTY_SIZE)
                sFactoryOpponentOriginalIVs[slot] = GetMonData(mon, MON_DATA_IVS);
            for (stat = 0; stat < NUM_STATS; stat++)
            {
                u32 iv = GetMonData(mon, MON_DATA_HP_IV + stat);
                iv = iv > penalty ? iv - penalty : 0;
                SetMonData(mon, MON_DATA_HP_IV + stat, &iv);
            }
            CalculateMonStats(mon);
        }
    }
    sRestoreFactoryOpponentIVs = facility == FRONTIER_FACILITY_FACTORY;
}

static void RestoreFactoryOpponentIVs(void)
{
    u32 slot;
    if (!sRestoreFactoryOpponentIVs)
        return;
    sRestoreFactoryOpponentIVs = FALSE;
    // Rental records are populated after battle; never persist the opponent-only handicap.
    for (slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_OPPONENT_A][slot];
        if (GetMonData(mon, MON_DATA_SPECIES_OR_EGG) == SPECIES_NONE)
            continue;
        SetMonData(mon, MON_DATA_IVS, &sFactoryOpponentOriginalIVs[slot]);
        CalculateMonStats(mon);
    }
    memset(sFactoryOpponentOriginalIVs, 0, sizeof(sFactoryOpponentOriginalIVs));
}

// かんたん: Frontier opponents battle without EVs. The player's own Pokemon,
// including Factory rentals, keep theirs.
static void ApplyFrontierEasyOpponentEVs(void)
{
    u32 facility = VarGet(VAR_FRONTIER_FACILITY);
    u32 mode = VarGet(VAR_FRONTIER_BATTLE_MODE);
    u32 trainer, slot, stat;
    u8 zero = 0;

    sRestoreFactoryOpponentEVs = FALSE;
    if (VarGet(VAR_FRONTIER_AI_LEVEL) != FRONTIER_AI_LEVEL_EASY || !CanHandicapFrontierOpponents(facility, mode))
        return;

    for (trainer = 0; trainer < ARRAY_COUNT(sFrontierOpponents); trainer++)
    {
        for (slot = 0; slot < PARTY_SIZE; slot++)
        {
            struct Pokemon *mon = &gParties[sFrontierOpponents[trainer]][slot];
            if (GetMonData(mon, MON_DATA_SPECIES_OR_EGG) == SPECIES_NONE
                || GetMonData(mon, MON_DATA_IS_EGG))
                continue;

            for (stat = 0; stat < NUM_STATS; stat++)
            {
                if (facility == FRONTIER_FACILITY_FACTORY && sFrontierOpponents[trainer] == B_TRAINER_OPPONENT_A && slot < FRONTIER_PARTY_SIZE)
                    sFactoryOpponentOriginalEVs[slot][stat] = GetMonData(mon, MON_DATA_HP_EV + stat);
                SetMonData(mon, MON_DATA_HP_EV + stat, &zero);
            }
            CalculateMonStats(mon);
        }
    }
    sRestoreFactoryOpponentEVs = facility == FRONTIER_FACILITY_FACTORY;
}

// Factory opponents can be swapped into the player's rentals after the battle.
static void RestoreFactoryOpponentEVs(void)
{
    u32 slot, stat;
    if (!sRestoreFactoryOpponentEVs)
        return;
    sRestoreFactoryOpponentEVs = FALSE;
    for (slot = 0; slot < FRONTIER_PARTY_SIZE; slot++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_OPPONENT_A][slot];
        if (GetMonData(mon, MON_DATA_SPECIES_OR_EGG) == SPECIES_NONE)
            continue;
        for (stat = 0; stat < NUM_STATS; stat++)
            SetMonData(mon, MON_DATA_HP_EV + stat, &sFactoryOpponentOriginalEVs[slot][stat]);
        CalculateMonStats(mon);
    }
    memset(sFactoryOpponentOriginalEVs, 0, sizeof(sFactoryOpponentOriginalEVs));
}

static void ApplyFrontierOpponentHandicaps(void)
{
    ApplyFrontierOpponentIVPenalty();
    ApplyFrontierEasyOpponentEVs();
}

static void RestoreFactoryOpponentStats(void)
{
    RestoreFactoryOpponentIVs();
    RestoreFactoryOpponentEVs();
}

#if TESTING
u8 Test_GetFrontierOpponentIVPenalty(u32 facility, u32 streak)
{
    return GetFrontierOpponentIVPenalty(facility, streak);
}

void Test_ApplyFrontierOpponentIVPenalty(void)
{
    ApplyFrontierOpponentIVPenalty();
}

void Test_RestoreFactoryOpponentIVs(void)
{
    RestoreFactoryOpponentIVs();
}

void Test_ApplyFrontierOpponentHandicaps(void)
{
    ApplyFrontierOpponentHandicaps();
}

void Test_RestoreFactoryOpponentStats(void)
{
    RestoreFactoryOpponentStats();
}
#endif

static void HandleFacilityTrainerBattleEnd(void)
{
    u8 facility = gBattleScripting.specialTrainerBattleType;
    if (facility == FACILITY_BATTLE_FACTORY)
        RestoreFactoryOpponentStats();
    switch (facility)
    {
    case FACILITY_BATTLE_TOWER:
    case FACILITY_BATTLE_DOME:
    case FACILITY_BATTLE_PALACE:
    case FACILITY_BATTLE_ARENA:
    case FACILITY_BATTLE_FACTORY:
    case FACILITY_BATTLE_PIKE_SINGLE:
    case FACILITY_BATTLE_PIKE_DOUBLE:
    case FACILITY_BATTLE_PYRAMID:
        if (gSaveBlock2Ptr->frontier.battlesCount < 0xFFFFFF)
        {
            gSaveBlock2Ptr->frontier.battlesCount++;
            if (gSaveBlock2Ptr->frontier.battlesCount % 20 == 0)
                UpdateGymLeaderRematch();
        }
        else
        {
            gSaveBlock2Ptr->frontier.battlesCount = 0xFFFFFF;
        }
        break;
    case FACILITY_BATTLE_TRAINER_HILL:
    default:
        break;
    }

    SetMainCallback2(CB2_ReturnToFieldContinueScriptPlayMapMusic);
}

static void Task_StartBattleAfterTransition(u8 taskId)
{
    if (IsBattleTransitionDone() == TRUE)
    {
        gMain.savedCallback = HandleFacilityTrainerBattleEnd;
        SetMainCallback2(CB2_InitBattle);
        DestroyTask(taskId);
    }
}

static void DoFacilityTrainerBattleInternal(u8 facility)
{
    gBattleScripting.specialTrainerBattleType = facility;

    switch (facility)
    {
    case FACILITY_BATTLE_TOWER:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
        switch (VarGet(VAR_FRONTIER_BATTLE_MODE))
        {
        case FRONTIER_MODE_SINGLES:
            FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
            break;
        case FRONTIER_MODE_DOUBLES:
            FillFrontierTrainerParty(FRONTIER_DOUBLES_PARTY_SIZE);
            gBattleTypeFlags |= BATTLE_TYPE_DOUBLE;
            break;
        case FRONTIER_MODE_MULTIS:
            FillFrontierTrainersParties(FRONTIER_MULTI_PARTY_SIZE);
            gPartnerTrainerId = gSaveBlock2Ptr->frontier.trainerIds[17];
            FillPartnerParty(gPartnerTrainerId);
            gBattleTypeFlags |= BATTLE_TYPE_DOUBLE | BATTLE_TYPE_INGAME_PARTNER | BATTLE_TYPE_MULTI | BATTLE_TYPE_TWO_OPPONENTS;
            break;
        case FRONTIER_MODE_LINK_MULTIS:
            gBattleTypeFlags |= BATTLE_TYPE_DOUBLE | BATTLE_TYPE_LINK | BATTLE_TYPE_MULTI;
            FillFrontierTrainersParties(FRONTIER_MULTI_PARTY_SIZE);
            break;
        }
        CreateTask(Task_StartBattleAfterTransition, 1);
        PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_TOWER));
        break;
    case FACILITY_BATTLE_DOME:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOME;
        if (VarGet(VAR_FRONTIER_BATTLE_MODE) == FRONTIER_MODE_DOUBLES)
            gBattleTypeFlags |= BATTLE_TYPE_DOUBLE;
        FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
        CreateTask(Task_StartBattleAfterTransition, 1);
        CreateTask_PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_DOME));
        break;
    case FACILITY_BATTLE_PALACE:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_PALACE;
        if (VarGet(VAR_FRONTIER_BATTLE_MODE) == FRONTIER_MODE_DOUBLES)
            gBattleTypeFlags |= BATTLE_TYPE_DOUBLE;
        FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
        CreateTask(Task_StartBattleAfterTransition, 1);
        PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_PALACE));
        break;
    case FACILITY_BATTLE_ARENA:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_ARENA;
        FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
        CreateTask(Task_StartBattleAfterTransition, 1);
        PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_ARENA));
        break;
    case FACILITY_BATTLE_FACTORY:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_FACTORY;
        if (VarGet(VAR_FRONTIER_BATTLE_MODE) == FRONTIER_MODE_DOUBLES)
            gBattleTypeFlags |= BATTLE_TYPE_DOUBLE;
        ClearFacilityOpponentGimmickSources();
        FillFactoryTrainerParty();
        CreateTask(Task_StartBattleAfterTransition, 1);
        PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_FACTORY));
        break;
    case FACILITY_BATTLE_PIKE_SINGLE:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
        FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
        CreateTask(Task_StartBattleAfterTransition, 1);
        PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_PIKE));
        break;
    case FACILITY_BATTLE_PIKE_DOUBLE:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER | BATTLE_TYPE_DOUBLE | BATTLE_TYPE_TWO_OPPONENTS;
        FillFrontierTrainersParties(1);
        CreateTask(Task_StartBattleAfterTransition, 1);
        PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_PIKE));
        break;
    case FACILITY_BATTLE_PYRAMID:
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_PYRAMID;
        FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
        CreateTask(Task_StartBattleAfterTransition, 1);
        PlayMapChosenOrBattleBGM(0);
        BattleTransition_StartOnField(GetSpecialBattleTransition(B_TRANSITION_GROUP_B_PYRAMID));
        break;
    case FACILITY_BATTLE_TRAINER_HILL:
    default:
        break;
    }

    if (facility == FACILITY_BATTLE_PYRAMID)
        PreparePyramidTrainerBattle();
    else if (facility <= FACILITY_BATTLE_PYRAMID)
        ApplyFrontierOpponentHandicaps();
}

void PreparePyramidTrainerBattle(void)
{
    if (!(gBattleTypeFlags & BATTLE_TYPE_PYRAMID))
        return;
    BalancePyramidOpponentParties();
    ApplyFrontierOpponentHandicaps();
}

void DoFacilityTrainerBattle(struct ScriptContext *ctx)
{
    u8 facility = ScriptReadByte(ctx);

    DoFacilityTrainerBattleInternal(facility);
}

void FacilityTrainerBattle(struct ScriptContext *ctx)
{
    u8 facility = ScriptReadByte(ctx);

    ConfigureFacilityTrainerBattle(facility, ctx->scriptPtr);
}

void FillFrontierTrainerParty(u8 monsCount)
{
    ZeroEnemyPartyMons();
    ClearFacilityOpponentGimmickSources();
    FillTrainerParty(TRAINER_BATTLE_PARAM.opponentA, B_TRAINER_OPPONENT_A, monsCount);
}

void FillFrontierTrainersParties(u8 monsCount)
{
    ZeroEnemyPartyMons();
    ClearFacilityOpponentGimmickSources();
    FillTrainerParty(TRAINER_BATTLE_PARAM.opponentA, B_TRAINER_OPPONENT_A, monsCount);
    FillTrainerParty(TRAINER_BATTLE_PARAM.opponentB, B_TRAINER_OPPONENT_B, monsCount);
}

static u8 GetForcedFrontierMonPoolFilter(u8 partySlot, u8 monCount)
{
    if (gBattleTypeFlags & BATTLE_TYPE_PYRAMID)
        return FRONTIER_MON_FILTER_NONE;

    bool8 forceSpecialStone = gSaveBlock2Ptr->frontier.curChallengeBattleNum >= 3;
    bool8 forceBannedSpecies = forceSpecialStone && FlagGet(FLAG_FRONTIER_ALLOW_BANNED_SPECIES);

    if (!forceSpecialStone)
        return FRONTIER_MON_FILTER_NONE;

    if (partySlot == 0)
    {
        if (forceBannedSpecies && monCount > 1)
            return FRONTIER_MON_FILTER_SPECIAL_STONE_NOT_BANNED;
        return FRONTIER_MON_FILTER_SPECIAL_STONE;
    }

    if (forceBannedSpecies && partySlot == 1)
        return FRONTIER_MON_FILTER_BANNED_SPECIES;

    return FRONTIER_MON_FILTER_NONE;
}

static bool8 PartyHasSpeciesSubjectToBannedLimit(enum BattleTrainer trainer)
{
    u32 i;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (IsFrontierSpeciesSubjectToBannedLimit(GetMonData(&gParties[trainer][i], MON_DATA_SPECIES)))
            return TRUE;
    }

    return FALSE;
}

void PickRandomFacilityMons(struct FacilityMonGenerator *generator, u16 trainerId, u16 *dest)
{
    u16 bfMonCount;
    const u16 *monSet = NULL;
    s32 i = 0;
    if (trainerId != 0xFFFF)
    {
        monSet = generator->frontierTrainerList[trainerId].monSet;
        for (bfMonCount = 0; monSet[bfMonCount] != 0xFFFF; bfMonCount++)
            ;
    }

    while (i != generator->partySize)
    {
        u16 monId;
        if (monSet == NULL)
        {
            if (generator->lvlMode != FRONTIER_LVL_TENT)
                monId = RandomUniform(RNG_NONE, 0, GetFrontierMonPoolSize() - 1);
            else
                monId = RandomUniform(RNG_NONE, 0, NUM_SLATEPORT_TENT_MONS - 1);
        }
        else
        {
            monId = RandomUniform(RNG_NONE, 0, bfMonCount - 1);
            monId = monSet[monId];
        }

        bool32 isMonValid = generator->lvlMode == FRONTIER_LVL_TENT || IsFrontierMonPoolEntryEnabled(monId);
        enum Species pairSpecies = SPECIES_NONE;
        for (u32 j = 0; j < i; j++)
        {
            if (generator->facilityMonList[dest[j]].species == generator->facilityMonList[monId].species)
            {
                if (trainerId != 0xFFFF || pairSpecies)
                {
                    isMonValid = FALSE;
                    break;
                }
                else
                {
                    pairSpecies = generator->facilityMonList[monId].species;
                }
            }
            if (!generator->facilityMonList[monId].heldItem)
                break;
            if (generator->facilityMonList[dest[j]].heldItem == generator->facilityMonList[monId].heldItem)
            {
                isMonValid = FALSE;
                break;
            }
        }
        if (generator->facility == FRONTIER_FACILITY_FACTORY)
        {
            if (generator->facilityMonList[monId].species == SPECIES_UNOWN)
                isMonValid = FALSE;

            for (u32 j = 0; trainerId != 0xFFFF && j < PARTY_SIZE; j++)
            {
                u16 rentalId = gSaveBlock2Ptr->frontier.rentalMons[j].monId;
                u16 poolSize = generator->lvlMode == FRONTIER_LVL_TENT ? NUM_SLATEPORT_TENT_MONS : GetFrontierMonPoolSize();
                if (rentalId < poolSize && generator->facilityMonList[monId].species == generator->facilityMonList[rentalId].species)
                {
                    isMonValid = FALSE;
                    break;
                }
            }
        }
        if (isMonValid)
        {
            dest[i] = monId;
            i++;
        }
        else if (pairSpecies == generator->facilityMonList[monId].species)
        {
            pairSpecies = SPECIES_NONE;
        }
    }
}

static void ModifyPartyOrder(struct FacilityMonGenerator *generator, u16 trainerId)
{
    u16 tmp[MAX_FRONTIER_PARTY_SIZE];
    u32 monsCount = 0;
    if (generator->facility == FRONTIER_FACILITY_DOME)
    {
        u32 selectedMonBits = GetDomeTrainerSelectedMons(trainerId);
        for (u32 i = 0; i < FRONTIER_PARTY_SIZE; i++)
        {
            if (selectedMonBits & 1)
                tmp[monsCount++] = gFrontierTempParty[i];
            selectedMonBits >>= 1;
        }
        if (monsCount != DOME_BATTLE_PARTY_SIZE)
            return;
        if (RandomPercentage(RNG_NONE, 60))
        {
            gFrontierTempParty[0] = tmp[0];
            gFrontierTempParty[1] = tmp[1];
        }
        else
        {
            gFrontierTempParty[0] = tmp[1];
            gFrontierTempParty[1] = tmp[0];
        }
        generator->partySize = DOME_BATTLE_PARTY_SIZE;
    }
}

static void FillTrainerParty(u16 trainerId, enum BattleTrainer trainer, u8 monCount)
{
    s32 i, j;
    u16 chosenMonIndices[MAX_FRONTIER_PARTY_SIZE];
    u8 level = SetFacilityPtrsGetLevel();
    u8 fixedIV = 0;
    u32 otID;
    bool32 isTent = gSaveBlock2Ptr->frontier.lvlMode == FRONTIER_LVL_TENT;

    if (trainerId < FRONTIER_TRAINERS_COUNT || GetFrontierGuestTrainer(trainerId) != NULL)
    {
        // Normal battle frontier trainer.
        fixedIV = GetFrontierTrainerFixedIvs(trainerId);
    }
    else if (trainerId == TRAINER_EREADER)
    {
    #if FREE_BATTLE_TOWER_E_READER == FALSE
        for (i = 0; i < FRONTIER_PARTY_SIZE; i++)
            CreateBattleTowerMon(&gParties[trainer][i], &gSaveBlock2Ptr->frontier.ereaderTrainer.party[i]);
    #endif //FREE_BATTLE_TOWER_E_READER
        return;
    }
    else if (trainerId == TRAINER_FRONTIER_BRAIN)
    {
        CreateFrontierBrainPokemon(monCount);
        return;
    }
    else if (trainerId < TRAINER_RECORD_MIXING_APPRENTICE)
    {
        // Record mixed player.
        for (j = 0, i = 0; i < monCount; j++, i++)
        {
            if (gSaveBlock2Ptr->frontier.towerRecords[trainerId - TRAINER_RECORD_MIXING_FRIEND].party[j].species != SPECIES_NONE
                && gSaveBlock2Ptr->frontier.towerRecords[trainerId - TRAINER_RECORD_MIXING_FRIEND].party[j].level <= level)
            {
                CreateBattleTowerMon_HandleLevel(&gParties[trainer][i], &gSaveBlock2Ptr->frontier.towerRecords[trainerId - TRAINER_RECORD_MIXING_FRIEND].party[j], FALSE);
            }
        }
        return;
    }
    else
    {
        // Apprentice.
        for (i = 0; i < FRONTIER_PARTY_SIZE; i++)
            CreateApprenticeMon(&gParties[trainer][i], &gSaveBlock2Ptr->apprentices[trainerId - TRAINER_RECORD_MIXING_APPRENTICE], i);
        return;
    }

    if (HasAnyBattleFlags(BATTLE_TYPE_DOME) || isTent)
    {
        struct FacilityMonGenerator generator = GetFacilityMonGenerator(trainerId);
        generator.partySize = min(monCount, MAX_FRONTIER_PARTY_SIZE);
        if (HasAnyBattleFlags(BATTLE_TYPE_DOME))
        {
            PickDomeFacilityMons(trainerId);
            ModifyPartyOrder(&generator, trainerId);
        }
        else
        {
            PickRandomFacilityMons(&generator, trainerId, gFrontierTempParty);
        }

        for (i = 0; i < generator.partySize; i++)
            CreateGeneratedFacilityMon(&gParties[trainer][i], &generator, gFrontierTempParty[i]);
        return;
    }

    // Regular battle frontier trainer.
    // The two opponents of a multi battle (or of the Pike and Pyramid two-Trainer battles) are
    // one side: the second may not bring a banned species when the first already has one.
    bool8 sideHasBannedSpecies = trainer == B_TRAINER_OPPONENT_B && PartyHasSpeciesSubjectToBannedLimit(B_TRAINER_OPPONENT_A);

    // Attempt to fill the trainer's party with random Pokemon until 3 have been
    // successfully chosen. The trainer's party may not have duplicate Pokemon species
    // or duplicate held items.
    i = 0;
    otID = Random32();
    SetFrontierPoolSideHasBannedSpecies(sideHasBannedSpecies);
    while (i != min(monCount, MAX_FRONTIER_PARTY_SIZE))
    {
        u8 poolFilter = GetForcedFrontierMonPoolFilter(i, monCount);
        if (GetFrontierGuestTrainer(trainerId) != NULL)
            poolFilter = GetFrontierGuestMonFilter(trainerId, i);
        if (sideHasBannedSpecies && poolFilter == FRONTIER_MON_FILTER_BANNED_SPECIES)
            poolFilter = FRONTIER_MON_FILTER_NONE;
        u16 monId = GetRandomFrontierMonFromFullPoolWithFilter(chosenMonIndices, i, NULL, 0, NULL, 0, poolFilter);

        chosenMonIndices[i] = monId;

        // Place the chosen Pokemon into the trainer's party.
        CreateFacilityMon(&gFacilityTrainerMons[monId], level, fixedIV, otID, 0, &gParties[trainer][i]);

        // The Pokemon was successfully added to the trainer's party, so it's safe to move on to
        // the next party slot.
        i++;
    }
    SetFrontierPoolSideHasBannedSpecies(FALSE);
}

static bool32 TryGetOpponentPartySlot(const struct Pokemon *mon, enum BattleTrainer *trainer, u32 *slot)
{
    u32 i;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (mon == &gParties[B_TRAINER_OPPONENT_A][i])
        {
            *trainer = B_TRAINER_OPPONENT_A;
            *slot = i;
            return TRUE;
        }
        if (mon == &gParties[B_TRAINER_OPPONENT_B][i])
        {
            *trainer = B_TRAINER_OPPONENT_B;
            *slot = i;
            return TRUE;
        }
    }

    return FALSE;
}

static void ClearFacilityOpponentGimmickSources(void)
{
    memset(sFacilityOpponentMonSources, 0, sizeof(sFacilityOpponentMonSources));
}

static void MarkFrontierOpponentPartyGimmicksForTrainer(enum BattleTrainer trainer)
{
    u32 i;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        const struct TrainerMon *fmon = sFacilityOpponentMonSources[trainer][i];

        if (fmon == NULL || GetMonData(&gParties[trainer][i], MON_DATA_SPECIES_OR_EGG) == SPECIES_NONE)
            continue;

        SetFacilityMonGimmickAvailability(fmon, &gParties[trainer][i]);
    }
}

static bool32 IsFrontierRoleTagBattle(void)
{
    const u32 required = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
    const u32 excluded = BATTLE_TYPE_DOUBLE | BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED | BATTLE_TYPE_RECORDED_LINK;
    // Pike trainer rooms also use BATTLE_TYPE_BATTLE_TOWER.
    return (gBattleTypeFlags & required) == required && !(gBattleTypeFlags & excluded)
        && gBattleScripting.specialTrainerBattleType == FACILITY_BATTLE_TOWER;
}

static u16 GetFrontierRoleTagsForSet(u32 setId)
{
    return setId < ARRAY_COUNT(sFrontierRoleTags) ? sFrontierRoleTags[setId] : FRONTIER_ROLE_NONE;
}

u16 GetFrontierAIRoleTags(enum BattlerId battler, u32 partySlot)
{
    if (gBattleStruct == NULL || battler >= gBattlersCount || partySlot >= PARTY_SIZE || !IsFrontierRoleTagBattle()
     || gBattlerBattleController[battler] != BATTLE_CONTROLLER_OPPONENT
     || GetBattlerTrainer(battler) != B_TRAINER_OPPONENT_A)
        return FRONTIER_ROLE_NONE;
    return sFrontierOpponentRoleTags[partySlot];
}

u16 GetFrontierAIDynamaxSetId(enum BattlerId battler, u32 partySlot)
{
    if (gBattleStruct == NULL || battler >= gBattlersCount || partySlot >= FRONTIER_PARTY_SIZE
     || !IsFrontierRoleTagBattle() || gBattlerBattleController[battler] != BATTLE_CONTROLLER_OPPONENT
     || GetBattlerTrainer(battler) != B_TRAINER_OPPONENT_A)
        return FRONTIER_DYNAMAX_SET_UNKNOWN;

    const struct TrainerMon *source = sFacilityOpponentMonSources[B_TRAINER_OPPONENT_A][partySlot];
    u32 offset = (u32)source - (u32)gBattleFrontierMons;
    if (source == NULL || offset >= NUM_FRONTIER_MONS * sizeof(*source) || offset % sizeof(*source) != 0
     || source->species != GetMonData(&gParties[B_TRAINER_OPPONENT_A][partySlot], MON_DATA_SPECIES_OR_EGG))
        return FRONTIER_DYNAMAX_SET_UNKNOWN;
    return offset / sizeof(*source);
}

void MarkFrontierOpponentPartyGimmicks(void)
{
    memset(sFrontierOpponentRoleTags, 0, sizeof(sFrontierOpponentRoleTags));
    if (gBattleStruct == NULL || !(gBattleTypeFlags & BATTLE_TYPE_FRONTIER) || (gBattleTypeFlags & (BATTLE_TYPE_LINK | BATTLE_TYPE_PYRAMID)))
        return;

    MarkFrontierOpponentPartyGimmicksForTrainer(B_TRAINER_OPPONENT_A);
    MarkFrontierOpponentPartyGimmicksForTrainer(B_TRAINER_OPPONENT_B);

    if (!IsFrontierRoleTagBattle())
        return;
    for (u32 slot = 0; slot < PARTY_SIZE; slot++)
    {
        const struct TrainerMon *source = sFacilityOpponentMonSources[B_TRAINER_OPPONENT_A][slot];
        if (source == NULL || GetMonData(&gParties[B_TRAINER_OPPONENT_A][slot], MON_DATA_SPECIES_OR_EGG) == SPECIES_NONE)
            continue;

        // Use addresses to reject entries from other facilities' tables before deriving an index.
        u32 offset = (u32)source - (u32)gBattleFrontierMons;
        if (offset < NUM_FRONTIER_MONS * sizeof(*source) && offset % sizeof(*source) == 0)
            sFrontierOpponentRoleTags[slot] = GetFrontierRoleTagsForSet(offset / sizeof(*source));
    }
}

#if TESTING
u16 Test_GetFrontierRoleTagsForSet(u32 setId)
{
    return GetFrontierRoleTagsForSet(setId);
}
#endif

static void AllowTrainerPartyGimmicks(enum BattleTrainer trainer, bool32 dynamax)
{
    u32 teraType = TYPE_NONE, dynamaxLevel = MAX_DYNAMAX_LEVEL;

    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &gParties[trainer][i];

        if (GetMonData(mon, MON_DATA_SPECIES_OR_EGG) == SPECIES_NONE)
            continue;
        // TYPE_NONE is the Pokémon's own Tera type, chosen by its personality.
        if (GetMonData(mon, MON_DATA_TERA_TYPE) == TYPE_MYSTERY)
            SetMonData(mon, MON_DATA_TERA_TYPE, &teraType);
        if (dynamax && GetMonData(mon, MON_DATA_DYNAMAX_LEVEL) == BLOCK_AI_DYNAMAX)
            SetMonData(mon, MON_DATA_DYNAMAX_LEVEL, &dynamaxLevel);
    }
}

// Outside the facilities (release battles, Pokevirus and the other story battles) every trainer
// may Terastallize and Dynamax, like the player. Party data without a Tera type or Dynamax level
// blocks the AI from them, so those Pokémon get their own Tera type and a full Dynamax level.
// Mega Evolution and Z-Moves already follow the held item. The in-game partner keeps its own
// Dynamax setting: its side has only one Dynamax, which stays the player's.
void AllowTrainerBattleGimmicks(void)
{
#if !TESTING
    // Dynamax is always on in this hack; a whiteout clears the flag.
    if (B_FLAG_DYNAMAX_BATTLE != 0)
        FlagSet(B_FLAG_DYNAMAX_BATTLE);

    if (!(gBattleTypeFlags & BATTLE_TYPE_TRAINER)
     || (gBattleTypeFlags & (BATTLE_TYPE_FRONTIER | BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED | BATTLE_TYPE_RECORDED_LINK)))
        return;

    AllowTrainerPartyGimmicks(B_TRAINER_OPPONENT_A, TRUE);
    if (gBattleTypeFlags & BATTLE_TYPE_TWO_OPPONENTS)
        AllowTrainerPartyGimmicks(B_TRAINER_OPPONENT_B, TRUE);
    if (gBattleTypeFlags & BATTLE_TYPE_INGAME_PARTNER)
        AllowTrainerPartyGimmicks(B_TRAINER_PARTNER, FALSE);
#endif
}

static void SetFacilityMonGimmickAvailability(const struct TrainerMon *fmon, struct Pokemon *mon)
{
    u32 dynamaxLevel = (fmon->dynamaxLevel > 0 && fmon->shouldUseDynamax) ? fmon->dynamaxLevel : BLOCK_AI_DYNAMAX;
    u32 teraType = fmon->teraType > 0 ? fmon->teraType : TYPE_MYSTERY;

    SetMonData(mon, MON_DATA_DYNAMAX_LEVEL, &dynamaxLevel);
    SetMonData(mon, MON_DATA_TERA_TYPE, &teraType);
}

void MarkFacilityMonGimmicksForOpponent(const struct TrainerMon *fmon, struct Pokemon *dst)
{
    enum BattleTrainer trainer;
    u32 slot;

    if (!TryGetOpponentPartySlot(dst, &trainer, &slot))
        return;

    sFacilityOpponentMonSources[trainer][slot] = fmon;
    SetFacilityMonGimmickAvailability(fmon, dst);
}

void CreateGeneratedFacilityMon(struct Pokemon *dst, struct FacilityMonGenerator *generator, u16 monIndex)
{
    bool32 isFactory = generator->facility == FRONTIER_FACILITY_FACTORY && generator->lvlMode != FRONTIER_LVL_TENT;
    CreateFacilityMon(&generator->facilityMonList[monIndex], generator->partyLevel, generator->fixedIV,
                      generator->otId, isFactory ? FLAG_FRONTIER_MON_FACTORY : 0, dst);
}

void CreateFacilityMon(const struct TrainerMon *fmon, u16 level, u8 fixedIV, u32 otId, u32 flags, struct Pokemon *dst)
{
    enum PokeBall ball = (fmon->ball == 0xFF) ? Random() % POKEBALL_COUNT : fmon->ball;
    enum Move move;
    u32 friendship, j, data;

    u32 personality = (Random32() & 0xFFFFDF00) + 0x1000;
    u32 genderValue = Random32();
    if (fmon->gender == TRAINER_MON_MALE)
        genderValue = GeneratePersonalityForGender(MON_MALE, fmon->species, genderValue);
    else if (fmon->gender == TRAINER_MON_FEMALE)
        genderValue = GeneratePersonalityForGender(MON_FEMALE, fmon->species, genderValue);
    else
        genderValue = genderValue & 0x000000FF;
    personality |= genderValue;

    ModifyPersonalityForNature(&personality, fmon->nature);
    CreateMonWithIVs(dst, fmon->species, level, personality, OTID_STRUCT_PRESET(otId), fixedIV);

    friendship = MAX_FRIENDSHIP;
    // Give the chosen Pokemon its specified moves.
    for (j = 0; j < MAX_MON_MOVES; j++)
    {
        move = fmon->moves[j];
        if ((flags & FLAG_FRONTIER_MON_FACTORY) && move == MOVE_RETURN)
            move = MOVE_FRUSTRATION;

        SetMonMoveSlot(dst, move, j);
        if (GetMoveEffect(move) == EFFECT_FRUSTRATION)
            friendship = 0;  // Frustration is more powerful the lower the Pokemon's friendship is.
    }

    SetMonData(dst, MON_DATA_FRIENDSHIP, &friendship);
    SetMonData(dst, MON_DATA_HELD_ITEM, &fmon->heldItem);

    // try to set ability. Otherwise, random of non-hidden as per vanilla
    if (fmon->ability)
    {
        SetCorrectAbilityNum(dst, fmon->species, fmon->ability);
    }

    if (fmon->ev != NULL)
    {
        SetMonData(dst, MON_DATA_HP_EV, &(fmon->ev[0]));
        SetMonData(dst, MON_DATA_ATK_EV, &(fmon->ev[1]));
        SetMonData(dst, MON_DATA_DEF_EV, &(fmon->ev[2]));
        SetMonData(dst, MON_DATA_SPATK_EV, &(fmon->ev[3]));
        SetMonData(dst, MON_DATA_SPDEF_EV, &(fmon->ev[4]));
        SetMonData(dst, MON_DATA_SPEED_EV, &(fmon->ev[5]));
    }

    // Custom Frontier spreads determine Hidden Power; the IV handicap is applied later.
    if (fmon->iv)
        SetMonData(dst, MON_DATA_IVS, &fmon->iv);

    if (fmon->nickname != NULL)
        SetMonData(dst, MON_DATA_NICKNAME, fmon->nickname);

    if (fmon->isShiny)
    {
        data = TRUE;
        SetMonData(dst, MON_DATA_IS_SHINY, &data);
    }
    if (fmon->shouldUseDynamax)
    {
        data = fmon->dynamaxLevel;
    }
    else
    {
        data = BLOCK_AI_DYNAMAX;
    }
    SetMonData(dst, MON_DATA_DYNAMAX_LEVEL, &data);
    if (fmon->gigantamaxFactor)
    {
        data = fmon->gigantamaxFactor;
        SetMonData(dst, MON_DATA_GIGANTAMAX_FACTOR, &data);
    }
    if (fmon->teraType)
    {
        data = fmon->teraType;
        SetMonData(dst, MON_DATA_TERA_TYPE, &data);
    }
    else
    {
        data = TYPE_MYSTERY;
        SetMonData(dst, MON_DATA_TERA_TYPE, &data);
    }

    MarkFacilityMonGimmicksForOpponent(fmon, dst);

    SetMonData(dst, MON_DATA_POKEBALL, &ball);
    CalculateMonStats(dst);
}
