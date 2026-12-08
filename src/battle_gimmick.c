#include "global.h"
#include "battle.h"
#include "battle_anim.h"
#include "battle_controllers.h"
#include "battle_interface.h"
#include "battle_gimmick.h"
#include "battle_gimmick_extra.h"
#include "battle_z_move.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "item.h"
#include "palette.h"
#include "party_menu.h"
#include "pokemon.h"
#include "recorded_battle.h"
#include "sprite.h"
#include "util.h"
#include "window.h"
#include "test_runner.h"

#include "data/gimmicks.h"

#define ACTIVE_GIMMICK_MASK (0x0F)
#define Z_MOVE_FOLLOW_UP_FLAG (0x40)
#define USED_ANY_GIMMICK_FLAG (0x80)

bool32 UseZMoveFollowUpRules(void)
{
    // Unmarked recordings replay with the rules used when they were made.
    return !(gBattleTypeFlags & BATTLE_TYPE_RECORDED) || (gBattleTypeFlags & RECORDED_BATTLE_Z_FOLLOW_UP);
}

static bool32 IsZMoveFollowUpGimmick(enum Gimmick gimmick)
{
    return gimmick == GIMMICK_Z_MOVE || gimmick == GIMMICK_TERA || gimmick == GIMMICK_DYNAMAX;
}

// Populates gBattleStruct->gimmick.usableGimmick for each battler.
void AssignUsableGimmicks(void)
{
    for (enum BattlerId battler = 0; battler < gBattlersCount; ++battler)
    {
        gBattleStruct->gimmick.usableGimmick[battler] = GIMMICK_NONE;
        for (enum Gimmick gimmick = 0; gimmick < GIMMICKS_COUNT; ++gimmick)
        {
            if (CanActivateGimmick(battler, gimmick))
            {
                gBattleStruct->gimmick.usableGimmick[battler] = gimmick;
                break;
            }
        }
    }
}

u8 GetUsableGimmickMask(enum BattlerId battler)
{
    u8 mask = 0;

    for (enum Gimmick gimmick = GIMMICK_NONE + 1; gimmick < GIMMICKS_COUNT; ++gimmick)
    {
        if (CanActivateGimmick(battler, gimmick))
            mask |= 1u << gimmick;
    }

    return mask;
}

// Returns whether a battler is able to use a gimmick. Checks consumption and gimmick specific functions.
bool32 CanActivateGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    if ((gBattleTypeFlags & BATTLE_TYPE_PYRAMID)
     && gimmick != GIMMICK_Z_MOVE && gimmick != GIMMICK_TERA)
        return FALSE;

    if ((gBattleTypeFlags & BATTLE_TYPE_ARENA)
     && gimmick != GIMMICK_DYNAMAX
     && gimmick != GIMMICK_Z_MOVE
     && gimmick != GIMMICK_ULTRA_BURST)
        return FALSE;

    if ((gBattleTypeFlags & BATTLE_TYPE_PALACE)
     && gimmick != GIMMICK_MEGA
     && gimmick != GIMMICK_TERA)
        return FALSE;

    return gGimmicksInfo[gimmick].CanActivate != NULL && gGimmicksInfo[gimmick].CanActivate(battler);
}

bool32 IsBattlerInMegaOrPrimalForm(enum BattlerId battler)
{
    const struct SpeciesInfo *speciesInfo = &gSpeciesInfo[gBattleMons[battler].species];

    // Primal Reversion changes species without setting an active gimmick.
    return speciesInfo->isMegaEvolution || speciesInfo->isPrimalReversion;
}

// Returns whether the player has a gimmick selected while in the move selection menu.
bool32 IsGimmickSelected(enum BattlerId battler, enum Gimmick gimmick)
{
    return gBattleStruct->gimmick.usableGimmick[battler] == gimmick
        && (gBattleStruct->gimmick.playerSelect[battler]
         || (gBattleStruct->gimmick.toActivate & (1u << battler)));
}

// Sets a battler as having a gimmick active using their party index.
void SetActiveGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    u8 *state = &gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    *state = (*state & (USED_ANY_GIMMICK_FLAG | Z_MOVE_FOLLOW_UP_FLAG)) | gimmick;
}

// Returns a battler's active gimmick, if any.
enum Gimmick GetActiveGimmick(enum BattlerId battler)
{
    return gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]] & ACTIVE_GIMMICK_MASK;
}

// FORM_CHANGE_FAINT reverted the party mon, but its Mega/Tera state remains active.
void RestoreGimmickFormAfterRevival(enum BattlerId battler)
{
    u8 partyIndex = gSelectedMonPartyId;
    if (partyIndex >= PARTY_SIZE)
        return;

    enum BattleTrainer trainer = GetBattlerTrainer(battler);
    struct Pokemon *mon = &GetBattlerParty(battler)[partyIndex];
    enum Gimmick gimmick = gBattleStruct->gimmick.activeGimmick[trainer][partyIndex] & ACTIVE_GIMMICK_MASK;

    switch (gimmick)
    {
    case GIMMICK_MEGA:
        if (!TryFormChange(mon, FORM_CHANGE_BATTLE_MEGA_EVOLUTION_MOVE, trainer))
            TryFormChange(mon, FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM, trainer);
        break;
    case GIMMICK_TERA:
        TryFormChange(mon, FORM_CHANGE_BATTLE_TERASTALLIZATION, trainer);
        break;
    default:
        break;
    }
}

bool32 ShouldTrainerBattlerUseGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    // There are no trainer party settings in battles, but the AI needs to know which gimmick to use.
    #if TESTING
    return gimmick == TestRunner_Battle_GetChosenGimmick(GetBattlerTrainer(battler), gBattlerPartyIndexes[battler]);
    #else
    // Every linked human chooses on their own console. On the other consoles
    // that battler uses a link controller rather than the player controller.
    if ((gBattleTypeFlags & BATTLE_TYPE_LINK) && (BattlerIsPlayer(battler) || BattlerIsLink(battler)))
        return TRUE;
    if (HasAllBattleFlags(BATTLE_TYPE_RECORDED_LINK | RECORDED_BATTLE_Z_FOLLOW_UP))
        return TRUE;

    // The player can bypass these checks because they can choose through the controller.
    if (IsOnPlayerSide(battler)
     && (!HasAnyBattleFlags(BATTLE_TYPE_MULTI)
      || HasAnyBattleFlags(BATTLE_TYPE_LINK)
      || GetBattlerPosition(battler) != B_POSITION_PLAYER_RIGHT))
        return TRUE;

    // When reading trainer party data, we load invalid values in struct Pokemon to indicate the gimmick should not be used
    struct Pokemon *mon = GetBattlerMon(battler);
    if (gimmick == GIMMICK_TERA && GetMonData(mon, MON_DATA_TERA_TYPE) != TYPE_MYSTERY)
        return TRUE;
    if (gimmick == GIMMICK_DYNAMAX && GetMonData(mon, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX)
        return TRUE;
    #endif

    return FALSE;
}

// Returns whether a trainer has used a gimmick during a battle.
bool32 HasTrainerUsedGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    if (IsDoubleBattle()
     && (IsPartnerMonFromSameTrainer(battler) || gimmick == GIMMICK_DYNAMAX || (gBattleTypeFlags & BATTLE_TYPE_PYRAMID)
      || (IsZMoveFollowUpGimmick(gimmick) && UseZMoveFollowUpRules())))
    {
        enum BattlerId partner = GetPartnerBattler(battler);
        if (gBattleStruct->gimmick.activated[partner][gimmick]
         || ((gBattleStruct->gimmick.toActivate & (1u << partner)) && gBattleStruct->gimmick.usableGimmick[partner] == gimmick))
            return TRUE;
    }

    return gBattleStruct->gimmick.activated[battler][gimmick];
}

bool32 IsGimmickLimitReached(enum BattlerId battler, enum Gimmick gimmick)
{
    if (HasTrainerUsedGimmick(battler, gimmick))
        return TRUE;

    // Only older Z-follow-up recordings shared one allowance across gimmicks.
    if (!IsZMoveFollowUpGimmick(gimmick) || !HasAllBattleFlags(BATTLE_TYPE_RECORDED | RECORDED_BATTLE_Z_FOLLOW_UP)
     || HasAnyBattleFlags(RECORDED_BATTLE_INDEPENDENT_GIMMICKS))
        return FALSE;
    if ((gimmick != GIMMICK_TERA && HasTrainerUsedGimmick(battler, GIMMICK_TERA))
     || (gimmick != GIMMICK_DYNAMAX && HasTrainerUsedGimmick(battler, GIMMICK_DYNAMAX)))
        return TRUE;

    // A queued Z-Move has not been spent. It cannot unlock another gimmick
    // for the partner in the same turn, even after it is prepared for execution.
    if (IsDoubleBattle())
    {
        enum BattlerId partner = GetPartnerBattler(battler);
        if (IsBattlerAlive(partner)
         && (GetActiveGimmick(partner) == GIMMICK_Z_MOVE
          || ((gBattleStruct->gimmick.toActivate & (1u << partner))
           && gBattleStruct->gimmick.usableGimmick[partner] == GIMMICK_Z_MOVE)))
            return TRUE;
    }
    return FALSE;
}

bool32 HasBattlerUsedZMoveForFollowUp(enum BattlerId battler)
{
    // The Z user may bypass the per-Pokémon lock and the held Z-Crystal
    // restriction once, if it has not Terastallized or Dynamaxed since.
    return (gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]] & Z_MOVE_FOLLOW_UP_FLAG) != 0;
}

bool32 HasBattlerUsedAnyGimmick(enum BattlerId battler)
{
    if (gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]] & USED_ANY_GIMMICK_FLAG)
        return TRUE;

    return FALSE;
}

bool32 CanUseSelectedGimmickWithMove(enum BattlerId battler, enum Move move)
{
    enum Gimmick gimmick = gBattleStruct->gimmick.usableGimmick[battler];

    if (gimmick == GIMMICK_NONE)
        return FALSE;
    if (!CanActivateGimmick(battler, gimmick))
        return FALSE;
    if (gimmick == GIMMICK_Z_MOVE && (GetUsableZMove(battler, move) == MOVE_NONE || !IsViableZMove(battler, move)))
        return FALSE;

    return TRUE;
}

// Sets a gimmick as used by a trainer with checks for Multi Battles.
void SetGimmickAsActivated(enum BattlerId battler, enum Gimmick gimmick)
{
    gBattleStruct->gimmick.activatedThisTurn |= 1u << battler;
    gBattleStruct->gimmick.activated[battler][gimmick] = TRUE;
    u8 *state = &gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    *state |= USED_ANY_GIMMICK_FLAG;
    if (gimmick == GIMMICK_Z_MOVE && UseZMoveFollowUpRules())
        *state |= Z_MOVE_FOLLOW_UP_FLAG;
    else if (gimmick == GIMMICK_TERA || gimmick == GIMMICK_DYNAMAX)
        *state &= ~Z_MOVE_FOLLOW_UP_FLAG;
    if (IsDoubleBattle() && (IsPartnerMonFromSameTrainer(battler) || (gimmick == GIMMICK_DYNAMAX) || (gBattleTypeFlags & BATTLE_TYPE_PYRAMID)))
        gBattleStruct->gimmick.activated[GetPartnerBattler(battler)][gimmick] = TRUE;
}

void ClearGimmickAsActivated(enum BattlerId battler, enum Gimmick gimmick)
{
    gBattleStruct->gimmick.activated[battler][gimmick] = FALSE;
    u8 *state = &gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
    *state &= ~USED_ANY_GIMMICK_FLAG;
    if (gimmick == GIMMICK_Z_MOVE)
        *state &= ~Z_MOVE_FOLLOW_UP_FLAG;
    if (IsDoubleBattle() && (IsPartnerMonFromSameTrainer(battler) || (gimmick == GIMMICK_DYNAMAX) || (gBattleTypeFlags & BATTLE_TYPE_PYRAMID)))
        gBattleStruct->gimmick.activated[GetPartnerBattler(battler)][gimmick] = FALSE;
}

#define SINGLES_GIMMICK_TRIGGER_POS_X_OPTIMAL (30)
#define SINGLES_GIMMICK_TRIGGER_POS_X_PRIORITY (31)
#define SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE (15)
#define SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF (-5)

#define DOUBLES_GIMMICK_TRIGGER_POS_X_OPTIMAL (30)
#define DOUBLES_GIMMICK_TRIGGER_POS_X_PRIORITY (31)
#define DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE (15)
#define DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF (-2)

#define tBattler    data[0]
#define tHide       data[1]

void ChangeGimmickTriggerSprite(u32 spriteId, u32 animId)
{
    StartSpriteAnim(&gSprites[spriteId], animId);
}

void CreateGimmickTriggerSprite(enum BattlerId battler)
{
    const struct GimmickInfo * gimmick = &gGimmicksInfo[gBattleStruct->gimmick.usableGimmick[battler]];

    // Exit if there shouldn't be a sprite produced.
    if (!IsOnPlayerSide(battler)
     || gBattleStruct->gimmick.usableGimmick[battler] == GIMMICK_NONE
     || gimmick->triggerSheet == NULL
     || HasTrainerUsedGimmick(battler, gBattleStruct->gimmick.usableGimmick[battler]))
    {
        return;
    }

    LoadSpritePalette(gimmick->triggerPal);
    if (GetSpriteTileStartByTag(TAG_GIMMICK_TRIGGER_TILE) == 0xFFFF)
        LoadSpriteSheet(gimmick->triggerSheet);

    if (gBattleStruct->gimmick.triggerSpriteId == 0xFF)
    {
        if (GetBattlerCoordsIndex(battler) == BATTLE_COORDS_DOUBLES)
            gBattleStruct->gimmick.triggerSpriteId = CreateSprite(gimmick->triggerTemplate,
                                                                  gSprites[gHealthboxSpriteIds[battler]].x - DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE,
                                                                  gSprites[gHealthboxSpriteIds[battler]].y - DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF, 0);
        else
            gBattleStruct->gimmick.triggerSpriteId = CreateSprite(gimmick->triggerTemplate,
                                                                  gSprites[gHealthboxSpriteIds[battler]].x - SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE,
                                                                  gSprites[gHealthboxSpriteIds[battler]].y - SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF, 0);
    }

    gSprites[gBattleStruct->gimmick.triggerSpriteId].tBattler = battler;
    gSprites[gBattleStruct->gimmick.triggerSpriteId].tHide = FALSE;

    ChangeGimmickTriggerSprite(gBattleStruct->gimmick.triggerSpriteId, 0);
}

bool32 IsGimmickTriggerSpriteActive(void)
{
    if (GetSpriteTileStartByTag(TAG_GIMMICK_TRIGGER_TILE) == 0xFFFF)
        return FALSE;

    if (IndexOfSpritePaletteTag(TAG_GIMMICK_TRIGGER_PAL) != 0xFF)
        return TRUE;

    return FALSE;
}

bool32 IsGimmickTriggerSpriteMatchingBattler(enum BattlerId battler)
{
    if (battler == gSprites[gBattleStruct->gimmick.triggerSpriteId].tBattler)
        return TRUE;

    return FALSE;
}

void HideGimmickTriggerSprite(void)
{
    if (gBattleStruct->gimmick.triggerSpriteId != 0xFF)
    {
        ChangeGimmickTriggerSprite(gBattleStruct->gimmick.triggerSpriteId, 0);
        gSprites[gBattleStruct->gimmick.triggerSpriteId].tHide = TRUE;
    }
}

void DestroyGimmickTriggerSprite(void)
{
    FreeSpritePaletteByTag(TAG_GIMMICK_TRIGGER_PAL);
    FreeSpriteTilesByTag(TAG_GIMMICK_TRIGGER_TILE);
    if (gBattleStruct->gimmick.triggerSpriteId != 0xFF)
        DestroySprite(&gSprites[gBattleStruct->gimmick.triggerSpriteId]);
    gBattleStruct->gimmick.triggerSpriteId = 0xFF;
}

static void SpriteCb_GimmickTrigger(struct Sprite *sprite)
{
    s32 xSlide, xPriority, xOptimal;
    s32 yDiff;
    s32 xHealthbox = gSprites[gHealthboxSpriteIds[sprite->tBattler]].x;

    if (GetBattlerCoordsIndex(sprite->tBattler) == BATTLE_COORDS_DOUBLES)
    {
        xSlide = DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE;
        xPriority = DOUBLES_GIMMICK_TRIGGER_POS_X_PRIORITY;
        xOptimal = DOUBLES_GIMMICK_TRIGGER_POS_X_OPTIMAL;
        yDiff = DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF;
    }
    else
    {
        xSlide = SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE;
        xPriority = SINGLES_GIMMICK_TRIGGER_POS_X_PRIORITY;
        xOptimal = SINGLES_GIMMICK_TRIGGER_POS_X_OPTIMAL;
        yDiff = SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF;
    }

    if (sprite->tHide)
    {
        if (sprite->x < xHealthbox - xSlide)
            sprite->x++;

        if (sprite->x >= xHealthbox - xPriority)
            sprite->oam.priority = 2;
        else
            sprite->oam.priority = 1;

        sprite->y = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff;
        sprite->y2 = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y2 - yDiff;
        if (sprite->x == xHealthbox - xSlide)
            DestroyGimmickTriggerSprite();
    }
    else
    {
        // Edge case: in doubles, if selecting move and next mon's action too fast, the second battler's gimmick icon uses the x from the first battler's gimmick icon
        if (sprite->y != gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff)
            sprite->x = xHealthbox - xSlide;

        if (sprite->x > xHealthbox - xOptimal)
            sprite->x--;

        if (sprite->x >= xHealthbox - xPriority)
            sprite->oam.priority = 2;
        else
            sprite->oam.priority = 1;

        sprite->y = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff;
        sprite->y2 = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y2 - yDiff;
    }
}

#undef tBattler
#undef tHide

// for sprite data fields
#define tBattler        data[0]
#define tPosX           data[2]
#define tLevelXDelta    data[3] // X position depends whether level has 3, 2 or 1 digit

// data fields for healthboxMain
// oam.affineParam holds healthboxRight spriteId
#define hMain_Battler               data[6]

void LoadIndicatorSpritesGfx(void)
{
    LoadSpritePalette(&sSpritePalette_MiscIndicator);
    LoadSpritePalette(&sSpritePalette_MegaIndicator);
    LoadSpritePalette(&sSpritePalette_TeraIndicator);
}

static void SpriteCb_GimmickIndicator(struct Sprite *sprite)
{
    enum BattlerId battler = sprite->tBattler;

    sprite->x = gSprites[gHealthboxSpriteIds[battler]].x + sprite->tPosX + sprite->tLevelXDelta;
    sprite->x2 = gSprites[gHealthboxSpriteIds[battler]].x2;
    sprite->y2 = gSprites[gHealthboxSpriteIds[battler]].y2;
}

static inline u32 GetIndicatorSpriteId(u32 healthboxId)
{
    return gBattleStruct->gimmick.indicatorSpriteId[gSprites[healthboxId].hMain_Battler];
}

const u32 *GetIndicatorSpriteSrc(enum BattlerId battler)
{
    enum Gimmick gimmick = GetActiveGimmick(battler);

    if (IsBattlerPrimalReverted(battler))
    {
        if (gBattleMons[battler].species == SPECIES_GROUDON_PRIMAL)
            return (u32 *)&sOmegaIndicatorGfx;
        else
            return (u32 *)&sAlphaIndicatorGfx;
    }

    if (gimmick == GIMMICK_TERA) // special case
        return (u32 *)sTeraIndicatorDataPtrs[GetBattlerTeraType(battler)];

    if (gGimmicksInfo[gimmick].indicatorData != NULL)
        return (u32 *)gGimmicksInfo[gimmick].indicatorData;

    return NULL;
}

const u32 *GetTeraIndicatorSpriteSrc(enum Type type)
{
    if (type >= ARRAY_COUNT(sTeraIndicatorDataPtrs))
        type = TYPE_NORMAL;
    return (const u32 *)sTeraIndicatorDataPtrs[type];
}

u32 GetIndicatorPalTag(enum BattlerId battler)
{
    enum Gimmick gimmick = GetActiveGimmick(battler);
    if (IsBattlerPrimalReverted(battler))
        return TAG_MISC_INDICATOR_PAL;
    else if (gGimmicksInfo[gimmick].indicatorPalTag != 0)
        return gGimmicksInfo[gimmick].indicatorPalTag;
    else
        return TAG_NONE;
}

#define INDICATOR_SIZE (8 * 16 / 2)

static u16 GetTeraIndicatorTileTag(enum Type type)
{
    if (type > TYPE_NONE && type <= TYPE_STELLAR)
        return TAG_NORMAL_INDICATOR_TILE + type - TYPE_NORMAL;
    return TAG_NORMAL_INDICATOR_TILE;
}

u8 CreateGimmickIndicatorSpriteAt(enum Gimmick gimmick, enum Type teraType, s16 x, s16 y, u8 subpriority)
{
    const u8 *src = NULL;
    u16 tileTag = TAG_NONE;
    u16 paletteTag = TAG_NONE;
    struct SpriteSheet sheet;
    struct SpriteTemplate template;

    switch (gimmick)
    {
    case GIMMICK_MEGA:
        src = sMegaIndicatorGfx;
        tileTag = TAG_MEGA_INDICATOR_TILE;
        paletteTag = TAG_MEGA_INDICATOR_PAL;
        LoadSpritePalette(&sSpritePalette_MegaIndicator);
        break;
    case GIMMICK_DYNAMAX:
        src = sDynamaxIndicatorGfx;
        tileTag = TAG_DYNAMAX_INDICATOR_TILE;
        paletteTag = TAG_MISC_INDICATOR_PAL;
        LoadSpritePalette(&sSpritePalette_MiscIndicator);
        break;
    case GIMMICK_TERA:
        if (teraType <= TYPE_NONE || teraType > TYPE_STELLAR)
            teraType = TYPE_NORMAL;
        src = sTeraIndicatorDataPtrs[teraType];
        tileTag = GetTeraIndicatorTileTag(teraType);
        paletteTag = TAG_TERA_INDICATOR_PAL;
        LoadSpritePalette(&sSpritePalette_TeraIndicator);
        break;
    default:
        return SPRITE_NONE;
    }

    sheet = (struct SpriteSheet){src, INDICATOR_SIZE, tileTag};
    if (GetSpriteTileStartByTag(tileTag) == 0xFFFF)
        LoadSpriteSheet(&sheet);

    template = (struct SpriteTemplate)
    {
        .tileTag = tileTag,
        .paletteTag = paletteTag,
        .oam = &sOamData_GimmickIndicator,
        .anims = gDummySpriteAnimTable,
        .affineAnims = gDummySpriteAffineAnimTable,
        .callback = SpriteCallbackDummy,
    };

    return CreateSprite(&template, x, y, subpriority);
}

void UpdateIndicatorVisibilityAndType(u32 healthboxId, bool32 invisible)
{
    enum BattlerId battler = gSprites[healthboxId].hMain_Battler;
    u32 palTag = GetIndicatorPalTag(battler);
    struct Sprite *sprite = &gSprites[GetIndicatorSpriteId(healthboxId)];

    if (GetIndicatorSpriteId(healthboxId) == 0) // safari zone means the player doesn't have an indicator sprite id
        return;

    if (palTag != TAG_NONE)
    {
        sprite->oam.paletteNum = IndexOfSpritePaletteTag(palTag);
        sprite->invisible = invisible;

        u32 *dst = (u32 *)(OBJ_VRAM0 + TILE_SIZE_4BPP * GetSpriteTileStartByTag(BATTLER_INDICATOR_TAG + battler));

        const u32 *src = GetIndicatorSpriteSrc(battler);

        for (u32 i = 0; i < INDICATOR_SIZE / 4; i++)
            dst[i] = src[i];
    }
    else // in case of error
    {
        sprite->invisible = TRUE;
    }
}

#undef INDICATOR_SIZE

void UpdateIndicatorOamPriority(u32 healthboxId, u32 oamPriority)
{
    gSprites[GetIndicatorSpriteId(healthboxId)].oam.priority = oamPriority;
}

void UpdateIndicatorLevelData(u32 healthboxId, u32 level)
{
    s32 xDelta = 0;

    if (level >= 100)
        xDelta -= 4;
    else if (level < 10)
        xDelta += 5;

    gSprites[GetIndicatorSpriteId(healthboxId)].tLevelXDelta = xDelta;
}

static const s8 sIndicatorPositions[][2] =
{
    [B_POSITION_PLAYER_LEFT] = {49, -9},
    [B_POSITION_OPPONENT_LEFT] = {40, -9},
    [B_POSITION_PLAYER_RIGHT] = {48, -9},
    [B_POSITION_OPPONENT_RIGHT] = {40, -9},
};

void CreateIndicatorSprite(enum BattlerId battler)
{
    enum BattlerPosition position;
    u32 spriteId;
    s16 xHealthbox = 0, x = 0, y = 0;

    position = GetBattlerPosition(battler);
    GetBattlerHealthboxCoords(battler, &xHealthbox, &y);

    x = sIndicatorPositions[position][0];
    y += sIndicatorPositions[position][1];

    LoadSpriteSheet(&sBattler_GimmickSpritesheets[battler]);
    spriteId = CreateSprite(&(sSpriteTemplate_BattlerIndicators[battler]), 0, y, 0);
    gBattleStruct->gimmick.indicatorSpriteId[battler] = spriteId;
    gSprites[spriteId].tBattler = battler;
    gSprites[spriteId].tPosX = x;
    gSprites[spriteId].invisible = FALSE;
}

bool32 HasPlayerUnlockedGimmick(enum Gimmick gimmick)
{
    switch (gimmick)
    {
    default:
        return FALSE;
    case GIMMICK_MEGA:
        return CheckBagHasItem(ITEM_MEGA_RING, 1);
    case GIMMICK_ULTRA_BURST:
    case GIMMICK_Z_MOVE:
        return CheckBagHasItem(ITEM_Z_POWER_RING, 1);
    case GIMMICK_DYNAMAX:
        return CheckBagHasItem(ITEM_DYNAMAX_BAND, 1);
    case GIMMICK_TERA:
        return CheckBagHasItem(ITEM_TERA_ORB, 1);
    }
}

#undef tBattler
#undef tPosX
#undef tLevelXDelta

#undef hMain_Battler
