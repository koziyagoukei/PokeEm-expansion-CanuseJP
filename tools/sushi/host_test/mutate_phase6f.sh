#!/bin/sh
# Phase 6F（店舗経営のデータの保存形式・異常なデータの扱い・保存ブロックとのつなぎ）の試験が、わざと入れた誤りを見つけるかを確かめる（試験自体の検査）。
# ロジックの写しを1か所ずつ書き換えて run.sh を流し、失敗しなかった書き換えを「見逃し」として出す。
# 書き換え前後の文字列の中の \n は改行として扱う。
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
M=${TMPDIR:-/tmp}/sushi_mutant6f
missed=0; total=0
mutate() {
    rm -rf "$M"; cp -r "$ROOT/src/sushi" "$M"
    python3 - "$M/$1" "$2" "$3" <<'P' || { echo "書き換え先が見つからない: $1: $2"; exit 2; }
import sys
f, a, b = sys.argv[1:]
a, b = a.replace('\\n', '\n'), b.replace('\\n', '\n')
t = open(f).read()
assert t.count(a) == 1
open(f, 'w').write(t.replace(a, b))
P
    total=$((total + 1))
    # 誤りで試験が終わらなくなる（食材のカーソルや調理のボットが進めない）ときは、10分で打ち切って「検出」とする
    if SUSHI_SRC="$M" timeout 600 sh "$ROOT/tools/sushi/host_test/run.sh" >/dev/null 2>&1; then
        missed=$((missed + 1)); echo "見逃し  $1: $2 -> $3"
    else
        echo "検出    $1: $2 -> $3"
    fi
}
# 保存形式（sushi_shop_save.c）
F=sushi_shop_save.c
mutate $F "            crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) & 0xFFFF" "            crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1023) & 0xFFFF"
mutate $F "    u32 crc = 0xFFFF, i, bit;" "    u32 crc = 0, i, bit;"
mutate $F "    copy[OFS_CRC] = 0;\n    copy[OFS_CRC + 1] = 0;\n    return SushiShopSave_Crc16(copy, SUSHI_SHOP_SAVE_SIZE);" "    copy[OFS_CRC] = 0;\n    copy[OFS_CRC + 1] = 0;\n    return SushiShopSave_Crc16(copy, SUSHI_SHOP_SAVE_SIZE - 4);"
mutate $F "&& block[OFS_MAGIC + 3] == SUSHI_SHOP_SAVE_MAGIC_3;" ";"
mutate $F "        return AllZero(block, 0, SUSHI_SHOP_SAVE_SIZE) ? SUSHI_SHOP_SAVE_EMPTY : SUSHI_SHOP_SAVE_FOREIGN;" "        return AllZero(block, 0, 8) ? SUSHI_SHOP_SAVE_EMPTY : SUSHI_SHOP_SAVE_FOREIGN;"
mutate $F "        return AllZero(block, 0, SUSHI_SHOP_SAVE_SIZE) ? SUSHI_SHOP_SAVE_EMPTY : SUSHI_SHOP_SAVE_FOREIGN;" "        return AllZero(block, 0, SUSHI_SHOP_SAVE_SIZE) ? SUSHI_SHOP_SAVE_EMPTY : SUSHI_SHOP_SAVE_CORRUPT;"
mutate $F "    if (block[OFS_VERSION] > SUSHI_SHOP_SAVE_VERSION)" "    if (block[OFS_VERSION] > SUSHI_SHOP_SAVE_VERSION + 1)"
mutate $F "    if (block[OFS_VERSION] != SUSHI_SHOP_SAVE_VERSION || block[OFS_LENGTH] != SUSHI_SHOP_SAVE_SIZE" "    if (block[OFS_VERSION] != SUSHI_SHOP_SAVE_VERSION"
mutate $F "     || Read16(&block[OFS_CRC]) != BlockCrc(block))" "     || 0)"
mutate $F "    if (Read32(&block[OFS_FUNDS]) > SUSHI_SHOP_FUNDS_MAX ||" "    if (Read32(&block[OFS_FUNDS]) > SUSHI_SHOP_FUNDS_MAX + 1 ||"
mutate $F "Read32(&block[OFS_TOTAL_SALES]) > SUSHI_SHOP_TOTAL_SALES_MAX)" "Read16(&block[OFS_TOTAL_SALES]) > SUSHI_SHOP_TOTAL_SALES_MAX)"
mutate $F "    if (days > SUSHI_SHOP_DAYS_MAX)" "    if (days > SUSHI_SHOP_DAYS_MAX + 1)"
mutate $F "    if ((mask & ~RECIPE_MASK_LIMIT) != 0 ||" "    if ((mask & ~RECIPE_MASK_LIMIT & 0xFF) != 0 ||"
mutate $F "(mask & SUSHI_KIND_MASK_FALLBACK) != SUSHI_KIND_MASK_FALLBACK)" "(mask & SUSHI_KIND_MASK_FALLBACK) == 0)"
mutate $F "        if (block[OFS_EQUIP + i] > (i < SUSHI_EQUIP_COUNT ? SUSHI_EQUIP_LEVEL_MAX : 0))" "        if (block[OFS_EQUIP + i] > SUSHI_EQUIP_LEVEL_MAX)"
mutate $F "        if (block[OFS_EQUIP + i] > (i < SUSHI_EQUIP_COUNT ? SUSHI_EQUIP_LEVEL_MAX : 0))" "        if (block[OFS_EQUIP + i] > (i < SUSHI_EQUIP_COUNT ? SUSHI_EQUIP_LEVEL_MAX + 1 : 0))"
mutate $F "    if (!SushiShop_ValidBalance(&balance) || !ValidOrder(mask, balance.unlockOrder))" "    if (!SushiShop_ValidBalance(&balance))"
mutate $F "    if (!SushiShop_ValidBalance(&balance) || !ValidOrder(mask, balance.unlockOrder))" "    if (!ValidOrder(mask, balance.unlockOrder))"
mutate $F "    if (unlockOrder != SUSHI_UNLOCK_ORDER_FIXED)\n        return TRUE;" ""
mutate $F "    for (i = 1; i < SUSHI_UNLOCK_ORDER_LENGTH; i++)" "    for (i = 2; i < SUSHI_UNLOCK_ORDER_LENGTH; i++)"
mutate $F "    if (!ValidLastDay(block, days) || !AllZero(block, OFS_RESERVED_END, SUSHI_SHOP_SAVE_SIZE))" "    if (!ValidLastDay(block, days))"
mutate $F "    if (!ValidLastDay(block, days) || !AllZero(block, OFS_RESERVED_END, SUSHI_SHOP_SAVE_SIZE))" "    if (!AllZero(block, OFS_RESERVED_END, SUSHI_SHOP_SAVE_SIZE))"
mutate $F "        return days == 0 && AllZero(block, OFS_LAST_BEGIN, OFS_LAST_END);" "        return days == 0;"
mutate $F "        return days == 0 && AllZero(block, OFS_LAST_BEGIN, OFS_LAST_END);" "        return AllZero(block, OFS_LAST_BEGIN, OFS_LAST_END);"
mutate $F "    if (days == 0 || (flags & ~(LAST_VALID | LAST_RANK_MASK)) != 0 || block[OFS_RESERVED_31] != 0)" "    if ((flags & ~(LAST_VALID | LAST_RANK_MASK)) != 0 || block[OFS_RESERVED_31] != 0)"
mutate $F "    if (days == 0 || (flags & ~(LAST_VALID | LAST_RANK_MASK)) != 0 || block[OFS_RESERVED_31] != 0)" "    if (days == 0 || block[OFS_RESERVED_31] != 0)"
mutate $F "    if ((flags & LAST_RANK_MASK) >= SUSHI_RANK_COUNT ||" "    if ((flags & LAST_RANK_MASK) > SUSHI_RANK_COUNT ||"
mutate $F "block[OFS_LAST_DIFFICULTY] >= SUSHI_DIFFICULTY_COUNT)" "block[OFS_LAST_DIFFICULTY] > SUSHI_DIFFICULTY_COUNT)"
mutate $F "    if (Read16(&block[OFS_LAST_DAY]) != days)" "    if (Read16(&block[OFS_LAST_DAY]) > days)"
mutate $F "    if (completed > visitors ||" "    if ("
mutate $F " || timeouts > visitors ||" " ||"
mutate $F " || served > ordered ||" " ||"
mutate $F " combo > maxCombo || maxCombo > served)" " combo > maxCombo)"
mutate $F "    if (block[OFS_LAST_ACHIEVEMENT] != (visitors != 0 ? completed * 100 / visitors : 0))" "    if (block[OFS_LAST_ACHIEVEMENT] > 100)"
mutate $F "    if (sales > SUSHI_SHOP_FUNDS_MAX || comboBonus > SUSHI_SHOP_FUNDS_MAX || speedBonus > SUSHI_SHOP_FUNDS_MAX)" "    if (sales > SUSHI_SHOP_FUNDS_MAX)"
mutate $F "    if (sales > SUSHI_SHOP_FUNDS_MAX || comboBonus > SUSHI_SHOP_FUNDS_MAX || speedBonus > SUSHI_SHOP_FUNDS_MAX)" "    if (sales > SUSHI_SHOP_FUNDS_MAX || comboBonus > SUSHI_SHOP_FUNDS_MAX)"
mutate $F "    if (total > SUSHI_SHOP_FUNDS_MAX || added > total" "    if (added > total"
mutate $F " || after > SUSHI_SHOP_FUNDS_MAX || added > after)" " || added > after)"
mutate $F " || after > SUSHI_SHOP_FUNDS_MAX || added > after)" " || after > SUSHI_SHOP_FUNDS_MAX)"
mutate $F "    Write32(&block[OFS_FUNDS], shop->funds);" "    Write32(&block[OFS_FUNDS], shop->funds & 0xFFFF);"
mutate $F "    Write32(&block[OFS_TOTAL_SALES], shop->totalSales);" "    Write32(&block[OFS_TOTAL_SALES], shop->funds);"
mutate $F "        block[OFS_EQUIP + i] = SushiShop_EquipmentLevel(shop, i);" "        block[OFS_EQUIP + i] = 0;"
mutate $F "    block[OFS_BALANCE + 3] = balance.arrival;\n\n    day" "    block[OFS_BALANCE + 3] = 0;\n\n    day"
mutate $F "        Write16(&block[OFS_LAST_COUNTS + 12], day->stats.discarded);" ""
mutate $F "        Write16(&block[OFS_LAST_COUNTS + 18], day->stats.leftover);" ""
mutate $F "        Write32(&block[OFS_LAST_FUNDS_ADDED], day->fundsAdded);" "        Write32(&block[OFS_LAST_FUNDS_ADDED], day->totalSales);"
mutate $F "        Write16(&block[OFS_LAST_COMBO], day->stats.combo);" ""
mutate $F "    if (SushiShopSave_Check(block) != SUSHI_SHOP_SAVE_OK)\n        return FALSE;\n    for" "    for"
mutate $F "        shop->recipeUnlocked[kind] = (mask & SUSHI_KIND_BIT(kind)) ? TRUE : FALSE;" "        shop->recipeUnlocked[kind] = (mask & SUSHI_KIND_BIT(kind)) ? 2 : FALSE;"
mutate $F "        day->stats.maxCombo = Read16(&block[OFS_LAST_COUNTS + 16]);" ""
mutate $F "        day->fundsAfter = Read32(&block[OFS_LAST_FUNDS_AFTER]);" ""
mutate $F "    shop->balance.unlockOrder = block[OFS_BALANCE + 2];" ""
# つなぎ（Open・Commit）
mutate $F "        if (!SushiShop_IsReady(shop) || !SameBlock(block, synced))" "        if (!SushiShop_IsReady(shop))"
mutate $F "        if (!SushiShop_IsReady(shop) || !SameBlock(block, synced))" "        if (!SameBlock(block, synced))"
mutate $F "    if (status != SUSHI_SHOP_SAVE_OK && status != SUSHI_SHOP_SAVE_EMPTY)\n        return FALSE;   // 自分" "    if (status == SUSHI_SHOP_SAVE_UNSUPPORTED)\n        return FALSE;   // 自分"
mutate $F "    for (i = 0; i < sizeof(*shop); i++)\n        ((u8 *)shop)[i] = 0;" ""
mutate $F "    CopyBlock(block, packed);\n    CopyBlock(synced, packed);" "    CopyBlock(block, packed);"
mutate $F "    return status == SUSHI_SHOP_SAVE_OK || status == SUSHI_SHOP_SAVE_EMPTY;" "    return status != SUSHI_SHOP_SAVE_UNSUPPORTED;"
echo "$total 件中 見逃し $missed 件"
rm -rf "$M"
[ $missed -eq 0 ]
