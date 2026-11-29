"""Generate independently reviewed Frontier Dynamax profiles from game data."""

import argparse
import csv
import json
import re
from bisect import bisect_right
from collections import Counter
from pathlib import Path

import generate_frontier_role_tags as roles

ROOT = roles.ROOT
OUTPUT = ROOT / "src/data/battle_frontier/battle_frontier_dynamax_suitability.h"
OVERRIDES = ROOT / "tools/data/frontier_dynamax_suitability_overrides.json"
BAD_MAX_ITEMS = {"HOLD_EFFECT_MEGA_STONE", "HOLD_EFFECT_Z_CRYSTAL"}
BAD_MAX_SPECIES = {"SPECIES_ZACIAN", "SPECIES_ZAMAZENTA", "SPECIES_ETERNATUS"}
AXES = ("attack", "bulk", "effects", "advantage")
REVIEW_FLAG = 1 << 12
MANUAL_FLAG = 1 << 13
ATTACK_THRESHOLDS = (19000, 23500, 28500, 33000, 37000, 42000)
PHYSICAL_BULK_THRESHOLDS = (25000, 30000, 36000, 42500, 52500, 67500)
SPECIAL_BULK_THRESHOLDS = (25500, 30000, 34500, 40000, 47000, 62000)

MOVES = {
    "atk": "DAMAGE_CATEGORY_PHYSICAL",
    "spatk": "DAMAGE_CATEGORY_SPECIAL",
}
STAT_ORDER = ("hp", "atk", "def", "speed", "spatk", "spdef")
NATURE_ORDER = ("atk", "def", "speed", "spatk", "spdef")
SELF_WEATHER = {
    "TYPE_FIRE": {"ABILITY_CHLOROPHYLL", "ABILITY_SOLAR_POWER", "ABILITY_FLOWER_GIFT"},
    "TYPE_WATER": {"ABILITY_SWIFT_SWIM", "ABILITY_RAIN_DISH", "ABILITY_HYDRATION", "ABILITY_DRY_SKIN"},
    "TYPE_ROCK": {"ABILITY_SAND_RUSH", "ABILITY_SAND_FORCE", "ABILITY_SAND_VEIL"},
    "TYPE_ICE": {"ABILITY_SLUSH_RUSH", "ABILITY_SNOW_CLOAK", "ABILITY_ICE_BODY"},
    "TYPE_ELECTRIC": {"ABILITY_SURGE_SURFER", "ABILITY_QUARK_DRIVE"},
    "TYPE_GRASS": {"ABILITY_GRASS_PELT"},
}
ALREADY_WEATHER = {"TYPE_FIRE": "ABILITY_DROUGHT", "TYPE_WATER": "ABILITY_DRIZZLE",
                   "TYPE_ROCK": "ABILITY_SAND_STREAM", "TYPE_ICE": "ABILITY_SNOW_WARNING"}
RECOVERY = {"EFFECT_RESTORE_HP", "EFFECT_ROOST", "EFFECT_MORNING_SUN", "EFFECT_SYNTHESIS",
            "EFFECT_MOONLIGHT", "EFFECT_SHORE_UP", "EFFECT_REST", "EFFECT_WISH", "EFFECT_STRENGTH_SAP"}
ORDINARY_ATTACK = {"EFFECT_BODY_PRESS", "EFFECT_FOUL_PLAY", "EFFECT_PSYSHOCK",
                   "EFFECT_HIT_ESCAPE", "EFFECT_RAPID_SPIN", "EFFECT_KNOCK_OFF",
                   "EFFECT_STONE_AXE", "EFFECT_CEASELESS_EDGE", "EFFECT_FIXED_HP_DAMAGE",
                   "EFFECT_LEVEL_DAMAGE", "EFFECT_FIXED_PERCENT_DAMAGE", "EFFECT_OHKO"}
CONDITIONAL_MAX_TYPE = {"EFFECT_WEATHER_BALL", "EFFECT_TERRAIN_PULSE", "EFFECT_HIDDEN_POWER",
                        "EFFECT_JUDGMENT", "EFFECT_MULTI_ATTACK", "EFFECT_REVELATION_DANCE",
                        "EFFECT_TERA_BLAST", "EFFECT_RAGING_BULL"}
CONDITIONAL_CATEGORY = {"EFFECT_PHOTON_GEYSER", "EFFECT_SHELL_SIDE_ARM", "EFFECT_TERA_BLAST"}
TYPE_CHANGING_ABILITIES = {"ABILITY_AERILATE", "ABILITY_PIXILATE", "ABILITY_REFRIGERATE",
                           "ABILITY_GALVANIZE", "ABILITY_NORMALIZE", "ABILITY_LIQUID_VOICE"}
POWER_EXCEPTIONS = {"MOVE_TRIPLE_KICK": 80, "MOVE_GEAR_GRIND": 100, "MOVE_DUAL_WINGBEAT": 100, "MOVE_TRIPLE_AXEL": 140}
TIER_TWO = {"EFFECT_BIDE", "EFFECT_FIXED_PERCENT_DAMAGE", "EFFECT_LEVEL_DAMAGE", "EFFECT_PSYWAVE",
            "EFFECT_REFLECT_DAMAGE", "EFFECT_PRESENT", "EFFECT_BEAT_UP", "EFFECT_WEATHER_BALL",
            "EFFECT_FLING", "EFFECT_ELECTRO_BALL", "EFFECT_TERRAIN_PULSE", "EFFECT_PUNISHMENT",
            "EFFECT_TRUMP_CARD", "EFFECT_FIXED_HP_DAMAGE", "EFFECT_SPIT_UP", "EFFECT_NATURAL_GIFT", "EFFECT_FINAL_GAMBIT"}
TIER_FIVE = {"EFFECT_OHKO", "EFFECT_RETURN", "EFFECT_FRUSTRATION", "EFFECT_HEAT_CRASH",
             "EFFECT_STORED_POWER", "EFFECT_GYRO_BALL"}
CONDITIONAL_BULK = {"ABILITY_MULTISCALE", "ABILITY_SHADOW_SHIELD", "ABILITY_DISGUISE",
                    "ABILITY_STURDY", "ABILITY_INTIMIDATE", "ABILITY_WONDER_GUARD"}

def field(block, name, default=""):
    match = re.search(rf"\.{name}\s*=\s*(\w+)", block)
    return match[1] if match else default


def evs(block):
    match = re.search(r"\.ev\s*=\s*TRAINER_PARTY_EVS\(([^)]+)\)", block)
    if match is None and field(block, "ev") not in ("", "NULL"):
        raise ValueError("unsupported EV initializer")
    return list(map(int, match[1].split(","))) if match else [0] * 6


def indexed_blocks(path, namespace):
    source = roles.pool.read_text(path)
    for match in re.finditer(rf"^\s*\[({namespace}\w+)\]\s*=\s*\{{", source, re.M):
        start = match.end() - 1
        yield match[1], source[start:roles.pool.find_matching_brace(source, start) + 1]


def regular_max_power(move, block):
    if move.move in POWER_EXCEPTIONS:
        return POWER_EXCEPTIONS[move.move]
    strikes = int(field(block, "strikeCount", "0"))
    if 2 <= strikes <= 5:
        tier = next(tier for limit, tier in ((25, 1), (30, 2), (35, 3), (50, 4), (1000, 5)) if move.power <= limit)
    elif move.effect == "EFFECT_MULTI_HIT":
        tier = next(tier for limit, tier in ((15, 0), (18, 1), (20, 3), (1000, 4)) if move.power <= limit)
    elif move.effect in TIER_TWO:
        tier = 1
    elif move.effect in TIER_FIVE:
        tier = 4
    elif move.effect in {"EFFECT_MAGNITUDE", "EFFECT_POWER_BASED_ON_TARGET_HP"}:
        tier = 5
    elif move.effect in {"EFFECT_FLAIL", "EFFECT_LOW_KICK"}:
        tier = 6
    else:
        tier = 7
        for lower, upper, candidate in ((0, 40, 0), (45, 50, 1), (55, 60, 2),
                                        (65, 70, 3), (75, 100, 4), (110, 140, 5)):
            if lower <= move.power <= upper:
                tier = candidate
                break
    small = move.type in {"TYPE_FIGHTING", "TYPE_POISON"} or move.move == "MOVE_MULTI_ATTACK"
    powers = (70, 75, 80, 85, 90, 95, 100, 100) if small else (90, 100, 110, 120, 130, 140, 130, 150)
    return powers[tier]


def reference_stats(block, species, natures):
    # Level 50 is a common reference, not the actual streak-dependent IVs.
    effort = evs(block)
    match = re.search(r"\.iv\s*=\s*TRAINER_PARTY_IVS\(([^)]+)\)", block)
    iv = [int(value) for value in match[1].split(",")] if match else [31] * 6
    stats = {key: (2 * species.stats[key] + iv[i] + effort[i] // 4) // 2 + (60 if key == "hp" else 5)
             for i, key in enumerate(STAT_ORDER)}
    nature = natures[field(block, "nature", "NATURE_HARDY")]
    increase, decrease = (NATURE_ORDER[i] for i in divmod(nature, 5))
    if increase != decrease:
        stats[increase] = stats[increase] * 110 // 100
        stats[decrease] = stats[decrease] * 90 // 100
    return effort, iv, stats


def evidence(set_id, name, block, moves, move_blocks, species_data, items, natures):
    species = species_data[field(block, "species")]
    item = field(block, "heldItem", "ITEM_NONE")
    hold = items[item]
    ability = field(block, "ability", "ABILITY_NONE")
    possible_abilities = set(species.abilities) - {"ABILITY_NONE"}
    if ability == "ABILITY_NONE" and len(possible_abilities) == 1:
        ability = next(iter(possible_abilities))
    level = int(field(block, "dynamaxLevel", "0"))
    blockers = []
    if field(block, "shouldUseDynamax") != "TRUE" or not level:
        blockers.append("authored permission or zero level")
    if hold in BAD_MAX_ITEMS:
        blockers.append(hold)
    if any(species.species == banned or species.species.startswith(banned + "_") for banned in BAD_MAX_SPECIES):
        blockers.append("species restriction")
    effort, iv, stats = reference_stats(block, species, natures)
    types = {species.type1, species.type2}
    names = re.findall(r"\bMOVE_\w+", re.search(r"\.moves\s*=\s*\{([^}]+)\}", block)[1])
    strengths, attack_slots, synergy, dependence, ordinary, review = [], [], [], [], [], set()
    effects = set()
    gmax = field(block, "gigantamaxFactor") == "TRUE"
    if gmax:
        review.add("G-Max replacement and signature effects")
    if hold.startswith("HOLD_EFFECT_CHOICE"):
        review.add("Choice stat boost and move lock change while Max")
    if ability in TYPE_CHANGING_ABILITIES:
        review.add("ability-dependent move conversion")
    if ability == "ABILITY_NONE":
        review.add("ability resolution")
    if ability in CONDITIONAL_BULK or "ITEM_FOCUS_SASH" == item:
        review.add("conditional physical or special bulk")

    for key in names:
        if key == "MOVE_NONE":
            continue
        move = moves[key]
        source = move_blocks[key]
        effects.add(move.effect)
        category = next((stat for stat, category in MOVES.items() if move.category == category), None)
        if category is None:
            ordinary.append(f"{key}: Max Guard instead of {move.effect}")
            continue
        power = regular_max_power(move, source)
        strength = power * stats[category] * (3 if move.type in types else 2) // 2
        if ability in {"ABILITY_HUGE_POWER", "ABILITY_PURE_POWER"} and category == "atk":
            strength *= 2
        if hold == "HOLD_EFFECT_LIFE_ORB":
            strength = strength * 13 // 10
        if move.effect in CONDITIONAL_MAX_TYPE or move.effect in CONDITIONAL_CATEGORY or move.power < 2:
            review.add(f"{key}: dynamic type/category or power")
        if move.effect in {"EFFECT_BODY_PRESS", "EFFECT_FOUL_PLAY", "EFFECT_PSYSHOCK"}:
            review.add(f"{key}: ordinary and Max moves use different damage mechanics")
        if "(" in roles.pool.get_move_field(source, "power"):
            review.add(f"{key}: configured power")
        strengths.append(strength)
        attack_slots.append({"move": key, "type": move.type, "category": category, "regularMaxPowerProxy": power,
                             "neutralAttackIndex": strength, "ordinaryAccuracy": move.accuracy, "effect": move.effect,
                             "uncertain": move.effect in CONDITIONAL_MAX_TYPE or move.effect in CONDITIONAL_CATEGORY
                             or move.power < 2 or "(" in roles.pool.get_move_field(source, "power")})
        if move.type in SELF_WEATHER and ability in SELF_WEATHER[move.type]:
            synergy.append(f"{key}: Max field/weather matches {ability}")
        if move.type in {"TYPE_FIGHTING", "TYPE_POISON", "TYPE_FLYING"} and ability == "ABILITY_CONTRARY":
            review.add(f"{key}: Contrary reverses self-boost")
        elif move.type == "TYPE_FIGHTING" and any(moves[m].category == MOVES["atk"] for m in names if m != "MOVE_NONE"):
            synergy.append(f"{key}: Knuckle boosts physical follow-up")
        elif move.type == "TYPE_POISON" and any(moves[m].category == MOVES["spatk"] for m in names if m != "MOVE_NONE"):
            synergy.append(f"{key}: Ooze boosts special follow-up")
        elif move.type == "TYPE_FLYING":
            synergy.append(f"{key}: Airstream's speed boost has matchup-dependent value")
        if ALREADY_WEATHER.get(move.type) == ability:
            review.add(f"{key}: self weather may already be active")
        if move.effect in ORDINARY_ATTACK or move.priority > 0 or "MOVE_EFFECT_ABSORB" in source or "MOVE_EFFECT_STAT_PLUS" in source:
            ordinary.append(f"{key}: {move.effect}, priority {move.priority}, or beneficial ordinary effect")
        if 0 < move.accuracy < 90 or move.effect in {"EFFECT_RECOIL", "EFFECT_RECHARGE", "EFFECT_TWO_TURNS_ATTACK"} or "MOVE_EFFECT_STAT_MINUS" in source and ".self = TRUE" in source:
            dependence.append(f"{key}: accuracy, recoil, charge, or self-drop may improve in Max")
    if hold == "HOLD_EFFECT_POWER_HERB" and "EFFECT_TWO_TURNS_ATTACK" in effects:
        ordinary.append("Power Herb preserves a charge move's ordinary first-use benefit")
        review.add("item consumption changes the opportunity cost")
    if ability == "ABILITY_SNIPER" and "MOVE_FOCUS_ENERGY" in names:
        ordinary.append("Focus Energy and Sniper can reward setup before using the resource")
        review.add("critical-hit strategy changes with HP and setup state")
    if not attack_slots:
        review.add("no damaging slot")

    max_hp = 1 if species.species == "SPECIES_SHEDINJA" else (stats["hp"] * (30 + level) + 10) // 20
    defense, special_defense = stats["def"], stats["spdef"]
    if ability == "ABILITY_FUR_COAT":
        defense *= 2
    if ability == "ABILITY_ICE_SCALES":
        special_defense *= 2
    if hold == "HOLD_EFFECT_ASSAULT_VEST":
        special_defense = special_defense * 3 // 2
        review.add("Assault Vest blocks status slots")
    if hold == "HOLD_EFFECT_EVIOLITE":
        if species.evolutions:
            defense, special_defense = defense * 3 // 2, special_defense * 3 // 2
        review.add("Eviolite depends on actual evolution eligibility")
    return {"setId": set_id, "set": name, "species": species.species, "item": item, "holdEffect": hold,
            "ability": ability, "nature": field(block, "nature", "NATURE_HARDY"), "ev": dict(zip(STAT_ORDER, effort)),
            "ivReference": dict(zip(STAT_ORDER, iv)), "level50Stats": stats, "eligibilityBlocks": blockers,
            "dynamaxLevel": level, "slots": names, "attackProxies": attack_slots,
            "maxAttackIndex": max(strengths, default=0), "maxHpProxy": max_hp,
            "physicalBulkProxy": max_hp * defense, "specialBulkProxy": max_hp * special_defense,
            "synergyEvidence": synergy, "dependenceEvidence": dependence, "ordinaryValueEvidence": ordinary,
            "knownRecovery": sorted(effects & RECOVERY), "reviewReasons": sorted(review),
            "setFingerprint": roles.fingerprint(block)}


def classify(row):
    reliable_attack = [slot["neutralAttackIndex"] for slot in row["attackProxies"] if not slot["uncertain"]]
    # No attack is a measured low level. An attack we cannot model is unknown.
    attack = (1 + bisect_right(ATTACK_THRESHOLDS, max(reliable_attack)) if reliable_attack
              else (0 if row["attackProxies"] else 1))
    physical = 1 + bisect_right(PHYSICAL_BULK_THRESHOLDS, row["physicalBulkProxy"])
    special = 1 + bisect_right(SPECIAL_BULK_THRESHOLDS, row["specialBulkProxy"])
    bulk = min(physical, special) + abs(physical - special) // 3
    distinct_effects = {reason.split(": ", 1)[1] for reason in row["synergyEvidence"]}
    weather_combo = any("matches" in effect for effect in distinct_effects)
    effects = 1 + 2 * min(len(distinct_effects), 2) + int(weather_combo) if row["ability"] != "ABILITY_NONE" else 0
    if any("G-Max" in reason or "ability-dependent move conversion" in reason for reason in row["reviewReasons"]):
        effects = 0
    gains = min(3, len(row["dependenceEvidence"])) + int(weather_combo)
    ordinary = min(3, len(row["ordinaryValueEvidence"]))
    if row["knownRecovery"] or any("Power Herb" in reason or "critical-hit" in reason
                                  for reason in row["ordinaryValueEvidence"] + row["reviewReasons"]):
        ordinary += 1
    advantage = max(1, min(7, 4 + gains - ordinary)) if attack else 0
    levels = dict(zip(AXES, (attack, bulk, effects, advantage)))
    if row["reviewReasons"]:
        levels = {axis: min(5, level) for axis, level in levels.items()}
    row["combinedBulkLevels"] = [physical, special]
    row["advantageEvidenceCounts"] = [gains, ordinary]
    return levels


def apply_override(row, levels, override):
    if not isinstance(override, dict) or set(override) != {"fingerprint", "reason", "axes"}:
        raise ValueError(f'{row["set"]}: specify fingerprint, reason and axes')
    axes = override["axes"]
    if (override["fingerprint"] != row["setFingerprint"] or not isinstance(override["reason"], str)
            or not override["reason"].strip() or not isinstance(axes, dict) or not axes
            or axes.keys() - levels.keys() or any(type(level) is not int or not 0 <= level <= 7 for level in axes.values())):
        raise ValueError(f'{row["set"]}: stale or invalid manual override')
    return {**levels, **axes}


def review_history(path, rows):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        previous = {row["set"]: row for row in csv.DictReader(stream)}
    current = {row["set"]: row for row in rows}
    if not previous.keys() & current.keys():
        raise ValueError("the previous review contains no current Frontier sets")
    shared = previous.keys() & current.keys()
    changed = sum(any(str(current[name][key]) != previous[name][key] for key in
                      ("setId", "species", "item", "ability", "maxAttackIndex", "physicalBulkProxy", "specialBulkProxy"))
                  for name in shared)
    print(f"Phase 3.5 review: {len(shared)} matched, {changed} changed, "
          f"{len(current.keys() - previous.keys())} added, {len(previous.keys() - current.keys())} removed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--review", type=Path, help="write a review CSV with the relative proxies and reason fields")
    parser.add_argument("--previous-review", type=Path, help="compare against the Phase 3.5 review CSV")
    args = parser.parse_args()
    moves = roles.pool.parse_move_info()
    move_blocks = dict(indexed_blocks(roles.pool.MOVE_INFO, "MOVE_"))
    species = roles.pool.parse_species_info(*roles.pool.parse_species_constants())
    items = {name: field(block, "holdEffect", "HOLD_EFFECT_NONE") for name, block in indexed_blocks(ROOT / "src/data/items.h", "ITEM_")}
    natures = {name: int(number) for name, number in re.findall(r"#define (NATURE_\w+)\s+(\d+)\b", (ROOT / "include/constants/pokemon.h").read_text())}
    rows = [evidence(i, name, block, moves, move_blocks, species, items, natures)
            for i, (name, block) in enumerate(roles.read_sets())]
    if args.previous_review:
        review_history(args.previous_review, rows)
    overrides = json.loads(roles.pool.read_text(OVERRIDES), object_pairs_hook=roles.unique_object)
    if (not isinstance(overrides, dict) or overrides.keys() - {row["set"] for row in rows}
            or any(not isinstance(override, dict) for override in overrides.values())):
        raise ValueError("overrides must be keyed by current Frontier set constants")
    lines = ["// Generated by tools/generate_frontier_dynamax_suitability.py.",
             "static const u16 sFrontierDynamaxProfiles[] =", "{"]
    for row in rows:
        auto = classify(row)
        override = overrides.get(row["set"])
        levels = apply_override(row, auto, override) if override is not None else auto
        row.update({"auto": auto, "manualReason": override["reason"] if override is not None else ""})
        row.update(levels)
        word = sum(levels[axis] << (i * 3) for i, axis in enumerate(AXES))
        word |= REVIEW_FLAG if row["reviewReasons"] else 0
        word |= MANUAL_FLAG if override is not None else 0
        lines.append(f'    [{row["set"]}] = 0x{word:04X},')
    content = "\n".join([*lines, "};", ""])
    if args.check:
        if not OUTPUT.exists() or roles.pool.read_text(OUTPUT) != content:
            raise ValueError("Dynamax profiles are stale; run python3 tools/generate_frontier_dynamax_suitability.py")
    else:
        OUTPUT.write_text(content, encoding="utf-8", newline="\n")
    if args.review:
        keys = ("setId", "set", "species", "item", "ability", "nature", "ev", "ivReference", "slots",
                "attack", "bulk", "effects", "advantage", "auto", "manualReason", "setFingerprint",
                "eligibilityBlocks", "maxAttackIndex", "physicalBulkProxy", "specialBulkProxy",
                "attackProxies", "combinedBulkLevels", "advantageEvidenceCounts", "knownRecovery",
                "synergyEvidence", "dependenceEvidence", "ordinaryValueEvidence", "reviewReasons")
        with args.review.open("w", encoding="utf-8-sig", newline="") as output:
            writer = csv.DictWriter(output, keys)
            writer.writeheader()
            for row in rows:
                writer.writerow({key: json.dumps(row[key], ensure_ascii=False) if isinstance(row[key], (list, dict))
                                 else row[key] for key in keys})
    eligible = [row for row in rows if not row["eligibilityBlocks"]]
    print("All / initially eligible", len(rows), len(eligible))
    print("Blockers (overlap allowed)", dict(Counter(reason for row in rows for reason in row["eligibilityBlocks"])))
    for key in ("synergyEvidence", "dependenceEvidence", "ordinaryValueEvidence", "knownRecovery", "reviewReasons"):
        print(key, sum(bool(row[key]) for row in rows), sum(bool(row[key]) for row in eligible))
    print("No damaging slot (eligible)", sum(not row["attackProxies"] for row in eligible))
    print("Both ordinary/dependence evidence (eligible)", sum(bool(row["dependenceEvidence"] and row["ordinaryValueEvidence"]) for row in eligible))
    for axis in AXES:
        print(axis, dict(sorted(Counter(row[axis] for row in rows).items())))
    print("Manual overrides", len(overrides))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error)) from error
