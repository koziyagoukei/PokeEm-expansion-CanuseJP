#!/usr/bin/env python3
"""Generate the Frontier AI's role masks from the checked-in game data."""

import argparse
import hashlib
import json
import re

import generate_frontier_pool as pool

ROOT = pool.ROOT
DEFINITIONS = ROOT / "include/constants/frontier_role_tags.h"
OVERRIDES = ROOT / "tools/data/frontier_role_tag_overrides.json"
OUTPUT = ROOT / "src/data/battle_frontier/battle_frontier_role_tags.h"

HAZARDS = {
    "EFFECT_SPIKES", "EFFECT_STEALTH_ROCK", "EFFECT_STICKY_WEB",
    "EFFECT_TOXIC_SPIKES", "EFFECT_STONE_AXE", "EFFECT_CEASELESS_EDGE",
}
HAZARD_REMOVAL = {"EFFECT_DEFOG", "EFFECT_RAPID_SPIN", "EFFECT_TIDY_UP", "EFFECT_COURT_CHANGE"}
PIVOTS = {
    "EFFECT_BATON_PASS", "EFFECT_HIT_ESCAPE", "EFFECT_PARTING_SHOT",
    "EFFECT_SHED_TAIL", "EFFECT_TELEPORT", "EFFECT_WEATHER_AND_SWITCH",
}
SUPPORT = {
    "EFFECT_AURORA_VEIL", "EFFECT_HEAL_BELL", "EFFECT_HELPING_HAND", "EFFECT_LIGHT_SCREEN",
    "EFFECT_NON_VOLATILE_STATUS", "EFFECT_REFLECT", "EFFECT_TAILWIND",
    "EFFECT_TRICK_ROOM", "EFFECT_WISH", "EFFECT_YAWN",
}
WEATHER_ABILITIES = {
    "ABILITY_DELTA_STREAM", "ABILITY_DESOLATE_LAND", "ABILITY_DRIZZLE", "ABILITY_DROUGHT",
    "ABILITY_ORICHALCUM_PULSE", "ABILITY_PRIMORDIAL_SEA", "ABILITY_SAND_STREAM",
    "ABILITY_SNOW_WARNING",
}
PHYSICAL_SETUP = {*pool.PHYSICAL_SETUP_MOVES, "MOVE_TIDY_UP", "MOVE_VICTORY_DANCE"}
SPECIAL_SETUP = {*pool.SPECIAL_SETUP_MOVES, "MOVE_GEOMANCY", "MOVE_TAIL_GLOW"}
MIXED_SETUP = {"MOVE_CLANGOROUS_SOUL", "MOVE_FILLET_AWAY", "MOVE_GROWTH", "MOVE_NO_RETREAT", "MOVE_SHELL_SMASH", "MOVE_WORK_UP"}
MANUAL_ONLY = {"DYNAMAX_ACE", "DYNAMAX_AVOID", "TERA_ACE"}


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key {key}")
        result[key] = value
    return result


def read_definitions():
    roles = {}
    for name, bit in re.findall(r"^\s*FRONTIER_ROLE_(\w+) = 1u << (\d+),$", pool.read_text(DEFINITIONS), re.M):
        bit = int(bit)
        if name in roles or bit in roles.values() or bit >= 16:
            raise ValueError(f"duplicate or out-of-range role {name} at bit {bit}")
        roles[name] = bit
    return roles


def read_sets():
    constants = pool.read_text(pool.FRONTIER_CONSTANTS)
    count = int(re.search(r"^#define NUM_FRONTIER_MONS (\d+)$", constants, re.M)[1])
    ids = {}
    for name, value in re.findall(r"^#define (FRONTIER_MON_\w+_(?:\d+|DOUBLES))\s+(\d+)$", constants, re.M):
        if name in ids:
            raise ValueError(f"duplicate set ID name {name}")
        ids[name] = int(value)
    if sorted(ids.values()) != list(range(count)):
        raise ValueError("Frontier set IDs must cover NUM_FRONTIER_MONS exactly once")

    source = pool.read_text(pool.BATTLE_FRONTIER_MONS)
    rows = {}
    for match in re.finditer(r"^\s*\[(FRONTIER_MON_\w+)\]\s*=\s*\{", source, re.M):
        name = match[1]
        if name in rows:
            raise ValueError(f"duplicate set initializer {name}")
        start = match.end() - 1
        rows[name] = source[start:pool.find_matching_brace(source, start) + 1]
    if rows.keys() != ids.keys():
        raise ValueError(f"set IDs and initializers differ: {sorted(rows.keys() ^ ids.keys())}")
    return sorted(rows.items(), key=lambda row: ids[row[0]])


def fingerprint(block):
    fields = "".join(pool.strip_line_comment(line) for line in block.splitlines())
    return hashlib.sha256(re.sub(r"\s+", "", fields).encode("utf-8")).hexdigest()


def classify(block, move_info, species_info):
    def field(name, default=None):
        match = re.search(rf"\.{name}\s*=\s*(\w+)", block)
        return match[1] if match else default

    names = re.findall(r"\bMOVE_\w+", re.search(r"\.moves\s*=\s*\{([^}]+)\}", block)[1])
    moves = [move_info[name] for name in names if name != "MOVE_NONE"]
    species = species_info[field("species")]
    item = field("heldItem", "ITEM_NONE")
    ability = field("ability", "ABILITY_NONE")
    if ability == "ABILITY_NONE" and len(set(species.abilities) - {"ABILITY_NONE"}) == 1:
        ability = next(iter(set(species.abilities) - {"ABILITY_NONE"}))
    ev = re.search(r"\.ev\s*=\s*TRAINER_PARTY_EVS\(([^)]+)\)", block)
    if ev is None and field("ev") not in (None, "NULL"):
        raise ValueError("unsupported EV initializer")
    hp, atk, defense, speed, spatk, spdef = [int(value) for value in ev[1].split(",")] if ev else (0,) * 6
    damage = [move for move in moves if move.category != "DAMAGE_CATEGORY_STATUS"]
    physical = [move for move in damage if move.category == "DAMAGE_CATEGORY_PHYSICAL"]
    special = [move for move in damage if move.category == "DAMAGE_CATEGORY_SPECIAL"]
    evidence = {}
    for role, effects in (
        ("HAZARD_SETTER", HAZARDS), ("HAZARD_REMOVER", HAZARD_REMOVAL),
        ("PIVOT", PIVOTS), ("STATUS_SUPPORT", SUPPORT),
        ("WEATHER_SETTER", {"EFFECT_WEATHER", "EFFECT_WEATHER_AND_SWITCH"}),
    ):
        matches = [move.move for move in moves if move.effect in effects]
        if role == "HAZARD_REMOVER" and "MOVE_MORTAL_SPIN" in names:
            matches = sorted(set(matches) | {"MOVE_MORTAL_SPIN"})
        if role == "WEATHER_SETTER" and ability in WEATHER_ABILITIES:
            matches.append(ability)
        if matches:
            evidence[role] = matches

    setup = set()
    if physical:
        setup.update(PHYSICAL_SETUP)
    if special:
        setup.update(SPECIAL_SETUP)
    if damage:
        setup.update(MIXED_SETUP)
    if "MOVE_BODY_PRESS" in names:
        setup.update(("MOVE_ACID_ARMOR", "MOVE_COTTON_GUARD", "MOVE_IRON_DEFENSE"))
    if setup.intersection(names) and not item.startswith("ITEM_CHOICE_"):
        evidence["SETUP_SWEEPER"] = sorted(setup.intersection(names))

    strong_physical = species.stats["atk"] >= 95 and (atk >= 160 or item == "ITEM_CHOICE_BAND")
    strong_special = species.stats["spatk"] >= 95 and (spatk >= 160 or item == "ITEM_CHOICE_SPECS")
    strong_moves = [move.move for move in physical if strong_physical and move.power >= 90]
    strong_moves += [move.move for move in special if strong_special and move.power >= 90]
    if strong_moves:
        evidence["WALLBREAKER"] = [*strong_moves, item, f"Atk/SpA EV {atk}/{spatk}"]

    priority = [move.move for move in damage if move.priority > 0 and move.power >= 35]
    fast = species.stats["speed"] >= 100 and speed >= 160
    if (damage and (priority or fast or item == "ITEM_CHOICE_SCARF")) or ability == "ABILITY_IMPOSTER":
        evidence["REVENGE_KILLER"] = [*priority, item, ability, f"Speed EV {speed}"]

    for role, base, ev_def, items, abilities in (
        ("PHYSICAL_WALL", species.stats["def"], defense, {"ITEM_EVIOLITE"}, {"ABILITY_FUR_COAT", "ABILITY_INTIMIDATE"}),
        ("SPECIAL_WALL", species.stats["spdef"], spdef, {"ITEM_EVIOLITE", "ITEM_ASSAULT_VEST"}, {"ABILITY_ICE_SCALES"}),
    ):
        invested = hp + ev_def >= 248 and (ev_def >= 120 or base >= 115)
        bulk_bonus = hp >= 160 and (item in items or ability in abilities)
        if (species.stats["hp"] >= 65 and base >= 80 and invested) or (base >= 75 and bulk_bonus):
            evidence[role] = [f"Base HP/defence {species.stats['hp']}/{base}", f"HP/defence EV {hp}/{ev_def}", item, ability]
    return evidence


def resolve(name, block, evidence, override, definitions):
    tags = set(evidence)
    if override is not None:
        if not isinstance(override, dict) or override.keys() != {"add", "remove", "reason", "fingerprint"}:
            raise ValueError(f"{name}: an override needs add, remove, reason and fingerprint")
        if override["fingerprint"] != fingerprint(block):
            raise ValueError(f"{name}: set changed; review this override and refresh its fingerprint")
        if not isinstance(override["reason"], str) or not override["reason"].strip():
            raise ValueError(f"{name}: missing override reason")
        for field in ("add", "remove"):
            values = override[field]
            if not isinstance(values, list) or any(not isinstance(tag, str) or tag not in definitions for tag in values) or len(values) != len(set(values)):
                raise ValueError(f"{name}: invalid tags in {field}")
        add, remove = set(override["add"]), set(override["remove"])
        if add & remove:
            raise ValueError(f"{name}: the same tag is added and removed")
        tags = (tags | add) - remove
    if {"DYNAMAX_ACE", "DYNAMAX_AVOID"} <= tags:
        raise ValueError(f"{name}: DYNAMAX_ACE and DYNAMAX_AVOID conflict")
    return sorted(tags, key=definitions.__getitem__)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="validate the checked-in table")
    mode.add_argument("--describe", metavar="SET_ID", help="show suggestions, overrides and the current set fingerprint")
    args = parser.parse_args()
    definitions = read_definitions()
    rows = read_sets()
    overrides = json.loads(pool.read_text(OVERRIDES), object_pairs_hook=unique_object)
    if not isinstance(overrides, dict) or overrides.keys() - dict(rows).keys() or any(not isinstance(value, dict) for value in overrides.values()):
        raise ValueError("override objects must be keyed by known Frontier set IDs")

    moves = pool.parse_move_info()
    species = pool.parse_species_info(*pool.parse_species_constants())
    lines = ["// Generated by tools/generate_frontier_role_tags.py.", "static const u16 sFrontierRoleTags[] =", "{"]
    for name, block in rows:
        try:
            evidence = classify(block, moves, species)
        except (AttributeError, KeyError, ValueError) as error:
            raise ValueError(f"{name}: cannot classify set: {error}") from error
        if evidence.keys() - definitions.keys() or evidence.keys() & MANUAL_ONLY:
            raise ValueError(f"{name}: invalid automatic tag")
        override = overrides.get(name)
        if args.describe == name:
            print(json.dumps({
                "set": name, "fingerprint": fingerprint(block),
                "suggestions": evidence, "override": override,
            }, indent=2, ensure_ascii=False))
            return
        tags = resolve(name, block, evidence, override, definitions)
        mask = " | ".join(f"FRONTIER_ROLE_{tag}" for tag in tags) or "FRONTIER_ROLE_NONE"
        lines.append(f"    [{name}] = {mask},")
    if args.describe:
        raise ValueError(f"unknown set {args.describe}")
    content = "\n".join([*lines, "};", ""])
    if args.check:
        if not OUTPUT.exists() or pool.read_text(OUTPUT) != content:
            raise ValueError("role table is stale; run python3 tools/generate_frontier_role_tags.py")
    else:
        OUTPUT.write_text(content, encoding="utf-8", newline="\n")
    print(f"Frontier role table: {len(rows)} sets, {len(definitions)} tag bits")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error)) from error
