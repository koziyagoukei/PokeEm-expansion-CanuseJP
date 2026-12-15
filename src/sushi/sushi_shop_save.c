#include "sushi/sushi_shop_save.h"
#include "sushi/sushi_result.h"

// 店舗経営のデータの永続保存（Phase 6F）。形式は sushi_shop_save.h。
// ここではフラッシュに触れない。ブロックは RAM の SaveBlock3 の中にあり、ゲームの通常のレポートが書く。

enum
{
    OFS_MAGIC = 0,
    OFS_VERSION = 4,
    OFS_LENGTH = 5,
    OFS_CRC = 6,
    OFS_FUNDS = 8,
    OFS_TOTAL_SALES = 12,
    OFS_DAYS = 16,
    OFS_RECIPES = 18,
    OFS_EQUIP = 20,
    OFS_BALANCE = 24,
    OFS_LAST_FLAGS = 28,
    OFS_LAST_DIFFICULTY = 29,
    OFS_LAST_ACHIEVEMENT = 30,
    OFS_RESERVED_31 = 31,
    OFS_LAST_DAY = 32,
    OFS_LAST_COUNTS = 34,        // u16 × LAST_COUNTS
    OFS_LAST_SALES = 54,
    OFS_LAST_COMBO_BONUS = 58,
    OFS_LAST_SPEED_BONUS = 62,
    OFS_LAST_FUNDS_ADDED = 66,
    OFS_LAST_FUNDS_AFTER = 70,
    OFS_LAST_COMBO = 74,
    OFS_RESERVED_END = 76,       // 76〜79 は予約（0）
    OFS_LAST_BEGIN = OFS_LAST_FLAGS,
    OFS_LAST_END = OFS_RESERVED_END,
};

#define LAST_COUNTS        10
#define LAST_VALID         0x80
#define LAST_RANK_MASK     0x0F
#define EQUIP_SLOTS        4
#define RECIPE_MASK_LIMIT  SUSHI_KIND_MASK_ALL

static u32 Read16(const u8 *p)
{
    return p[0] | ((u32)p[1] << 8);
}

static u32 Read32(const u8 *p)
{
    return p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static void Write16(u8 *p, u32 value)
{
    p[0] = value;
    p[1] = value >> 8;
}

static void Write32(u8 *p, u32 value)
{
    p[0] = value;
    p[1] = value >> 8;
    p[2] = value >> 16;
    p[3] = value >> 24;
}

u32 SushiShopSave_Crc16(const u8 *data, u32 size)
{
    u32 crc = 0xFFFF, i, bit;

    for (i = 0; i < size; i++)
    {
        crc ^= (u32)data[i] << 8;
        for (bit = 0; bit < 8; bit++)
            crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
    }
    return crc;
}

// CRC は、CRC の2バイトを0とみなして 80バイト全体で計算する
static u32 BlockCrc(const u8 *block)
{
    u8 copy[SUSHI_SHOP_SAVE_SIZE];
    u32 i;

    for (i = 0; i < SUSHI_SHOP_SAVE_SIZE; i++)
        copy[i] = block[i];
    copy[OFS_CRC] = 0;
    copy[OFS_CRC + 1] = 0;
    return SushiShopSave_Crc16(copy, SUSHI_SHOP_SAVE_SIZE);
}

static bool32 HasMagic(const u8 *block)
{
    return block[OFS_MAGIC] == SUSHI_SHOP_SAVE_MAGIC_0 && block[OFS_MAGIC + 1] == SUSHI_SHOP_SAVE_MAGIC_1
        && block[OFS_MAGIC + 2] == SUSHI_SHOP_SAVE_MAGIC_2 && block[OFS_MAGIC + 3] == SUSHI_SHOP_SAVE_MAGIC_3;
}

static bool32 AllZero(const u8 *block, u32 begin, u32 end)
{
    u32 i;

    for (i = begin; i < end; i++)
    {
        if (block[i] != 0)
            return FALSE;
    }
    return TRUE;
}

// 決まった順の店で、後ろの材料があるのに前の材料が無い集合は、ゲームの操作では作れない
static bool32 ValidOrder(u32 mask, u32 unlockOrder)
{
    u32 i;

    if (unlockOrder != SUSHI_UNLOCK_ORDER_FIXED)
        return TRUE;
    for (i = 1; i < SUSHI_UNLOCK_ORDER_LENGTH; i++)
    {
        if ((mask & SUSHI_KIND_BIT(gSushiUnlockOrder[i])) && !(mask & SUSHI_KIND_BIT(gSushiUnlockOrder[i - 1])))
            return FALSE;
    }
    return TRUE;
}

// 前回の成績（28〜75 バイト目）。営業の結果の反映（SushiShop_ApplyReport）が作れる値だけを通す
static bool32 ValidLastDay(const u8 *block, u32 days)
{
    u32 flags = block[OFS_LAST_FLAGS];
    u32 visitors, completed, ordered, served, mistakes, timeouts, unfinished, maxCombo, combo;
    u32 sales, comboBonus, speedBonus, total, added, after;

    if (!(flags & LAST_VALID))
        return days == 0 && AllZero(block, OFS_LAST_BEGIN, OFS_LAST_END);   // 1日も終えていない店だけが「記録なし」
    if (days == 0 || (flags & ~(LAST_VALID | LAST_RANK_MASK)) != 0 || block[OFS_RESERVED_31] != 0)
        return FALSE;
    if ((flags & LAST_RANK_MASK) >= SUSHI_RANK_COUNT || block[OFS_LAST_DIFFICULTY] >= SUSHI_DIFFICULTY_COUNT)
        return FALSE;
    if (Read16(&block[OFS_LAST_DAY]) != days)   // 前回の日は、完了した日数と同じ（反映のたびに両方が進む）
        return FALSE;
    visitors   = Read16(&block[OFS_LAST_COUNTS + 0]);
    completed  = Read16(&block[OFS_LAST_COUNTS + 2]);
    ordered    = Read16(&block[OFS_LAST_COUNTS + 4]);
    served     = Read16(&block[OFS_LAST_COUNTS + 6]);
    mistakes   = Read16(&block[OFS_LAST_COUNTS + 8]);
    timeouts   = Read16(&block[OFS_LAST_COUNTS + 10]);
    unfinished = Read16(&block[OFS_LAST_COUNTS + 14]);
    maxCombo   = Read16(&block[OFS_LAST_COUNTS + 16]);
    combo      = Read16(&block[OFS_LAST_COMBO]);
    (void)mistakes;
    if (completed > visitors || timeouts > visitors || unfinished > visitors
     || served > ordered || combo > maxCombo || maxCombo > served)
        return FALSE;
    if (block[OFS_LAST_ACHIEVEMENT] != (visitors != 0 ? completed * 100 / visitors : 0))
        return FALSE;
    sales      = Read32(&block[OFS_LAST_SALES]);
    comboBonus = Read32(&block[OFS_LAST_COMBO_BONUS]);
    speedBonus = Read32(&block[OFS_LAST_SPEED_BONUS]);
    added      = Read32(&block[OFS_LAST_FUNDS_ADDED]);
    after      = Read32(&block[OFS_LAST_FUNDS_AFTER]);
    // 最終売上は内訳の和で、1日で資金の上限を超えない（ApplyReport と同じ条件）
    if (sales > SUSHI_SHOP_FUNDS_MAX || comboBonus > SUSHI_SHOP_FUNDS_MAX || speedBonus > SUSHI_SHOP_FUNDS_MAX)
        return FALSE;
    total = sales + comboBonus + speedBonus;
    if (total > SUSHI_SHOP_FUNDS_MAX || added > total || after > SUSHI_SHOP_FUNDS_MAX || added > after)
        return FALSE;
    return TRUE;
}

enum SushiShopSaveStatus SushiShopSave_Check(const u8 *block)
{
    struct SushiShopBalance balance;
    u32 mask, days, i;

    if (block == NULL)
        return SUSHI_SHOP_SAVE_CORRUPT;
    if (!HasMagic(block))
        return AllZero(block, 0, SUSHI_SHOP_SAVE_SIZE) ? SUSHI_SHOP_SAVE_EMPTY : SUSHI_SHOP_SAVE_FOREIGN;
    if (block[OFS_VERSION] > SUSHI_SHOP_SAVE_VERSION)
        return SUSHI_SHOP_SAVE_UNSUPPORTED;   // 新しい版の中身は、この版では確かめない
    if (block[OFS_VERSION] != SUSHI_SHOP_SAVE_VERSION || block[OFS_LENGTH] != SUSHI_SHOP_SAVE_SIZE
     || Read16(&block[OFS_CRC]) != BlockCrc(block))
        return SUSHI_SHOP_SAVE_CORRUPT;

    if (Read32(&block[OFS_FUNDS]) > SUSHI_SHOP_FUNDS_MAX || Read32(&block[OFS_TOTAL_SALES]) > SUSHI_SHOP_TOTAL_SALES_MAX)
        return SUSHI_SHOP_SAVE_CORRUPT;
    days = Read16(&block[OFS_DAYS]);
    if (days > SUSHI_SHOP_DAYS_MAX)
        return SUSHI_SHOP_SAVE_CORRUPT;
    mask = Read16(&block[OFS_RECIPES]);
    if ((mask & ~RECIPE_MASK_LIMIT) != 0 || (mask & SUSHI_KIND_MASK_FALLBACK) != SUSHI_KIND_MASK_FALLBACK)
        return SUSHI_SHOP_SAVE_CORRUPT;   // 定義の外のビット、初期のまぐろ・たまごが無い
    for (i = 0; i < EQUIP_SLOTS; i++)
    {
        if (block[OFS_EQUIP + i] > (i < SUSHI_EQUIP_COUNT ? SUSHI_EQUIP_LEVEL_MAX : 0))
            return SUSHI_SHOP_SAVE_CORRUPT;
    }
    balance.salePrices = block[OFS_BALANCE];
    balance.unlockPrices = block[OFS_BALANCE + 1];
    balance.unlockOrder = block[OFS_BALANCE + 2];
    balance.arrival = block[OFS_BALANCE + 3];
    if (!SushiShop_ValidBalance(&balance) || !ValidOrder(mask, balance.unlockOrder))
        return SUSHI_SHOP_SAVE_CORRUPT;
    if (!ValidLastDay(block, days) || !AllZero(block, OFS_RESERVED_END, SUSHI_SHOP_SAVE_SIZE))
        return SUSHI_SHOP_SAVE_CORRUPT;
    return SUSHI_SHOP_SAVE_OK;
}

bool32 SushiShopSave_Pack(const struct SushiShop *shop, u8 *out)
{
    u8 block[SUSHI_SHOP_SAVE_SIZE];
    struct SushiShopBalance balance;
    const struct SushiShopDayResult *day;
    u32 i;

    if (!SushiShop_IsReady(shop) || out == NULL)
        return FALSE;
    for (i = 0; i < SUSHI_SHOP_SAVE_SIZE; i++)
        block[i] = 0;
    block[OFS_MAGIC] = SUSHI_SHOP_SAVE_MAGIC_0;
    block[OFS_MAGIC + 1] = SUSHI_SHOP_SAVE_MAGIC_1;
    block[OFS_MAGIC + 2] = SUSHI_SHOP_SAVE_MAGIC_2;
    block[OFS_MAGIC + 3] = SUSHI_SHOP_SAVE_MAGIC_3;
    block[OFS_VERSION] = SUSHI_SHOP_SAVE_VERSION;
    block[OFS_LENGTH] = SUSHI_SHOP_SAVE_SIZE;
    Write32(&block[OFS_FUNDS], shop->funds);
    Write32(&block[OFS_TOTAL_SALES], shop->totalSales);
    Write16(&block[OFS_DAYS], shop->daysCompleted);
    Write16(&block[OFS_RECIPES], SushiShop_RecipeMask(shop));   // 壊れた解放の値は、ゲームと同じく未解放として詰める
    for (i = 0; i < SUSHI_EQUIP_COUNT; i++)
        block[OFS_EQUIP + i] = SushiShop_EquipmentLevel(shop, i);
    SushiShop_GetBalance(shop, &balance);
    block[OFS_BALANCE] = balance.salePrices;
    block[OFS_BALANCE + 1] = balance.unlockPrices;
    block[OFS_BALANCE + 2] = balance.unlockOrder;
    block[OFS_BALANCE + 3] = balance.arrival;

    day = &shop->lastDay;
    if (day->valid)
    {
        if (day->rank > LAST_RANK_MASK || day->totalSales != day->stats.sales + day->stats.comboBonus + day->stats.speedBonus)
            return FALSE;
        block[OFS_LAST_FLAGS] = LAST_VALID | day->rank;
        block[OFS_LAST_DIFFICULTY] = day->difficulty;
        block[OFS_LAST_ACHIEVEMENT] = day->achievement;
        Write16(&block[OFS_LAST_DAY], day->day);
        Write16(&block[OFS_LAST_COUNTS + 0], day->stats.visitors);
        Write16(&block[OFS_LAST_COUNTS + 2], day->stats.completed);
        Write16(&block[OFS_LAST_COUNTS + 4], day->stats.sushiOrdered);
        Write16(&block[OFS_LAST_COUNTS + 6], day->stats.sushiServed);
        Write16(&block[OFS_LAST_COUNTS + 8], day->stats.mistakes);
        Write16(&block[OFS_LAST_COUNTS + 10], day->stats.timeouts);
        Write16(&block[OFS_LAST_COUNTS + 12], day->stats.discarded);
        Write16(&block[OFS_LAST_COUNTS + 14], day->stats.unfinished);
        Write16(&block[OFS_LAST_COUNTS + 16], day->stats.maxCombo);
        Write16(&block[OFS_LAST_COUNTS + 18], day->stats.leftover);
        Write32(&block[OFS_LAST_SALES], day->stats.sales);
        Write32(&block[OFS_LAST_COMBO_BONUS], day->stats.comboBonus);
        Write32(&block[OFS_LAST_SPEED_BONUS], day->stats.speedBonus);
        Write32(&block[OFS_LAST_FUNDS_ADDED], day->fundsAdded);
        Write32(&block[OFS_LAST_FUNDS_AFTER], day->fundsAfter);
        Write16(&block[OFS_LAST_COMBO], day->stats.combo);
    }
    Write16(&block[OFS_CRC], BlockCrc(block));
    // 範囲外の値（壊れた RAM）は、正しく読めないブロックになる。そのようなブロックは書かない
    if (SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_OK)
        return FALSE;
    for (i = 0; i < SUSHI_SHOP_SAVE_SIZE; i++)
        out[i] = block[i];
    return TRUE;
}

enum SushiShopSaveStatus SushiShopSave_Unpack(const u8 *block, struct SushiShop *shop)
{
    enum SushiShopSaveStatus status = SushiShopSave_Check(block);
    struct SushiShopDayResult *day;
    u32 mask, kind, i;

    if (status != SUSHI_SHOP_SAVE_OK || shop == NULL)
        return status;
    SushiShop_Init(shop);   // 詰め物も含めて0にし、版と「始めた」を入れる。営業の番号は0
    shop->funds = Read32(&block[OFS_FUNDS]);
    shop->totalSales = Read32(&block[OFS_TOTAL_SALES]);
    shop->daysCompleted = Read16(&block[OFS_DAYS]);
    mask = Read16(&block[OFS_RECIPES]);
    for (kind = SUSHI_KIND_NONE + 1; kind < SUSHI_KIND_COUNT; kind++)
        shop->recipeUnlocked[kind] = (mask & SUSHI_KIND_BIT(kind)) ? TRUE : FALSE;
    for (i = 0; i < SUSHI_EQUIP_COUNT; i++)
        shop->equipLevel[i] = block[OFS_EQUIP + i];
    shop->balance.salePrices = block[OFS_BALANCE];
    shop->balance.unlockPrices = block[OFS_BALANCE + 1];
    shop->balance.unlockOrder = block[OFS_BALANCE + 2];
    shop->balance.arrival = block[OFS_BALANCE + 3];

    day = &shop->lastDay;
    if (block[OFS_LAST_FLAGS] & LAST_VALID)
    {
        day->valid = TRUE;
        day->rank = block[OFS_LAST_FLAGS] & LAST_RANK_MASK;
        day->difficulty = block[OFS_LAST_DIFFICULTY];
        day->achievement = block[OFS_LAST_ACHIEVEMENT];
        day->day = Read16(&block[OFS_LAST_DAY]);
        day->stats.visitors = Read16(&block[OFS_LAST_COUNTS + 0]);
        day->stats.completed = Read16(&block[OFS_LAST_COUNTS + 2]);
        day->stats.sushiOrdered = Read16(&block[OFS_LAST_COUNTS + 4]);
        day->stats.sushiServed = Read16(&block[OFS_LAST_COUNTS + 6]);
        day->stats.mistakes = Read16(&block[OFS_LAST_COUNTS + 8]);
        day->stats.timeouts = Read16(&block[OFS_LAST_COUNTS + 10]);
        day->stats.discarded = Read16(&block[OFS_LAST_COUNTS + 12]);
        day->stats.unfinished = Read16(&block[OFS_LAST_COUNTS + 14]);
        day->stats.maxCombo = Read16(&block[OFS_LAST_COUNTS + 16]);
        day->stats.leftover = Read16(&block[OFS_LAST_COUNTS + 18]);
        day->stats.combo = Read16(&block[OFS_LAST_COMBO]);
        day->stats.sales = Read32(&block[OFS_LAST_SALES]);
        day->stats.comboBonus = Read32(&block[OFS_LAST_COMBO_BONUS]);
        day->stats.speedBonus = Read32(&block[OFS_LAST_SPEED_BONUS]);
        day->totalSales = day->stats.sales + day->stats.comboBonus + day->stats.speedBonus;
        day->fundsAdded = Read32(&block[OFS_LAST_FUNDS_ADDED]);
        day->fundsAfter = Read32(&block[OFS_LAST_FUNDS_AFTER]);
    }
    return SUSHI_SHOP_SAVE_OK;
}

static void CopyBlock(u8 *dst, const u8 *src)
{
    u32 i;

    for (i = 0; i < SUSHI_SHOP_SAVE_SIZE; i++)
        dst[i] = src[i];
}

static bool32 SameBlock(const u8 *a, const u8 *b)
{
    u32 i;

    for (i = 0; i < SUSHI_SHOP_SAVE_SIZE; i++)
    {
        if (a[i] != b[i])
            return FALSE;
    }
    return TRUE;
}

bool32 SushiShopSave_IsUsable(const u8 *block)
{
    enum SushiShopSaveStatus status = SushiShopSave_Check(block);

    return status == SUSHI_SHOP_SAVE_OK || status == SUSHI_SHOP_SAVE_EMPTY;
}

enum SushiShopSaveStatus SushiShopSave_Open(struct SushiShop *shop, u8 *block, u8 *synced)
{
    enum SushiShopSaveStatus status;
    u32 i;

    if (shop == NULL || block == NULL || synced == NULL)
        return SUSHI_SHOP_SAVE_CORRUPT;
    status = SushiShopSave_Check(block);
    if (status == SUSHI_SHOP_SAVE_EMPTY)
    {
        // 店のデータを持たないセーブ（旧版、新しい冒険）: 新しい店を始めて、ブロックに書く（RAM の SaveBlock3 だけ）
        SushiShop_Init(shop);
        if (!SushiShopSave_Commit(shop, block, synced))
            return SUSHI_SHOP_SAVE_CORRUPT;
        return SUSHI_SHOP_SAVE_EMPTY;
    }
    if (status == SUSHI_SHOP_SAVE_OK)
    {
        // 最後に読み書きしたブロックと同じなら、RAM の店がそのまま正しい。違えば（レポートを読み込んだ）読み直す
        if (!SushiShop_IsReady(shop) || !SameBlock(block, synced))
        {
            SushiShopSave_Unpack(block, shop);
            CopyBlock(synced, block);
        }
        return SUSHI_SHOP_SAVE_OK;
    }
    // 知らない版、壊れたデータ、ほかのデータ: 店は使わない。ブロックは1バイトも変えない（レポートでもそのまま残る）
    for (i = 0; i < sizeof(*shop); i++)
        ((u8 *)shop)[i] = 0;
    for (i = 0; i < SUSHI_SHOP_SAVE_SIZE; i++)
        synced[i] = 0;
    return status;
}

bool32 SushiShopSave_Commit(const struct SushiShop *shop, u8 *block, u8 *synced)
{
    u8 packed[SUSHI_SHOP_SAVE_SIZE];
    enum SushiShopSaveStatus status;

    if (block == NULL || synced == NULL)
        return FALSE;
    status = SushiShopSave_Check(block);
    if (status != SUSHI_SHOP_SAVE_OK && status != SUSHI_SHOP_SAVE_EMPTY)
        return FALSE;   // 自分のデータでないブロックは上書きしない
    if (!SushiShopSave_Pack(shop, packed))
        return FALSE;
    CopyBlock(block, packed);
    CopyBlock(synced, packed);
    return TRUE;
}
