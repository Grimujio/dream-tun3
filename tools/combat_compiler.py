"""Validate compiled combat definitions and assign names to skill aliases."""

OPERATIONS = {
    "inspect_enemy", "heal_hp", "elemental_damage",
    "cure_status", "revive", "smoke_escape", "timed_modifier", "drain_hp",
    "drain_mp", "instant_ko", "status_sleep", "status_blind", "status_poison",
    "status_confusion", "status_silence",
}
MODIFIERS = {"attack_boost", "attack_weaken", "defense_boost", "defense_weaken", "haste", "slow"}
TRAIT_EVENTS = {
    "battle_start", "attack_resolving", "attack_landed",
    "attack_received", "attack_missed", "heal_cast", "action_end", "enemy_down",
    "physical_defense", "damage_dealt", "damage_taken", "lethal_damage", "primary_attack_settled",
    "direct_damage_received", "offensive_tactic_landed", "tactic_cost",
    "ally_active_attack", "effective_ally_treatment", "attack_item_power",
    "offensive_action_hit", "action_memory",
    "opening_atb", "ailment_duration", "enemy_attack_target", "normal_attack_hit",
}
TRAIT_EFFECTS = {
    "lifesteal_percent", "reflect_percent",
    "free_strike", "counter_strike", "combo_strike",
    "guard_substitute",
    "capped_defense_pierce", "critical_defense_pierce", "hit_reroll",
    "critical_chance_points", "critical_damage_percent",
    "physical_defense_percent", "damage_percent", "owner_hp_at_most_damage",
    "owner_low_hp_damage", "owner_high_hp_damage", "target_low_hp_damage", "target_ailment_damage",
    "target_atb_scaled_damage", "formation_damage", "elemental_damage",
    "survive_lethal_damage", "splash_attack", "lone_opponent_damage",
    "apply_intimidate", "intimidate_damage", "intimidate_detonate", "execute_threshold",
    "sharp_arrow_crit_bonus", "gain_sharp_arrow", "charged_sniper_shot", "charged_sniper_drain_atb",
    "defense_to_attack_percent", "speed_to_attack_percent", "sealed_target_damage",
    "missing_hp_damage", "atb_drain_resistance", "seal_duration_cap", "repeat_offensive_tactic",
    "ally_health_recovery", "tactic_health_recovery", "item_recovery", "wound", "tactic_mp_reduction",
    "team_active_damage", "heal_attack_boost", "item_attack_power",
    "weaken_next_tactic", "exchange_attack_element",
    "initial_atb", "drain_atb", "refund_kill_atb", "cleanse_on_action_end", "shorten_ailment",
    "regenerate_on_action_end", "poison_on_hit", "drain_special_gauge", "prefer_low_hp_target",
    "seal_combat_traits", "action_chain_recovery", "qimou_follow_up",
}
# Each effect kind only binds to the trigger events whose settlement stage
# provides the data the effect needs.
TRAIT_EFFECT_EVENTS = {
    "free_strike": {"battle_start", "action_end"},
    "combo_strike": {"attack_landed"},
    "counter_strike": {"attack_received", "direct_damage_received"},
    "guard_substitute": {"attack_resolving"},
    "lifesteal_percent": {"attack_landed"},
    "reflect_percent": {"attack_received"},
    "capped_defense_pierce": {"attack_resolving"},
    "critical_defense_pierce": {"attack_resolving"},
    "hit_reroll": {"attack_missed"},
    "critical_chance_points": {"attack_resolving"},
    "critical_damage_percent": {"attack_resolving"},
    "physical_defense_percent": {"physical_defense"},
    "damage_percent": {"damage_dealt", "damage_taken"},
    "owner_low_hp_damage": {"damage_dealt", "damage_taken"},
    "owner_high_hp_damage": {"damage_taken"},
    "formation_damage": {"damage_taken"},
    "owner_hp_at_most_damage": {"damage_dealt"},
    "target_low_hp_damage": {"damage_dealt"},
    "target_ailment_damage": {"damage_dealt"},
    "target_atb_scaled_damage": {"damage_dealt"},
    "elemental_damage": {"damage_dealt"},
    "survive_lethal_damage": {"lethal_damage"},
    "splash_attack": {"attack_landed"},
    "lone_opponent_damage": {"damage_dealt"},
    "apply_intimidate": {"battle_start", "normal_attack_hit", "enemy_down"},
    "intimidate_damage": {"damage_dealt"},
    "intimidate_detonate": {"primary_attack_settled"},
    "execute_threshold": {"primary_attack_settled"},
    "sharp_arrow_crit_bonus": {"attack_resolving"},
    "gain_sharp_arrow": {"attack_landed"},
    "charged_sniper_shot": {"attack_resolving"},
    "charged_sniper_drain_atb": {"attack_landed"},
    "defense_to_attack_percent": {"attack_resolving"},
    "speed_to_attack_percent": {"attack_resolving"},
    "sealed_target_damage": {"damage_dealt"},
    "missing_hp_damage": {"damage_dealt"},
    "atb_drain_resistance": {"damage_taken"},
    "seal_duration_cap": {"damage_taken"},
    "repeat_offensive_tactic": {"offensive_tactic_landed"},
    "ally_health_recovery": {"heal_cast"},
    "tactic_health_recovery": {"heal_cast"},
    "item_recovery": {"heal_cast"},
    "wound": {"attack_landed"},
    "tactic_mp_reduction": {"tactic_cost"},
    "team_active_damage": {"ally_active_attack"},
    "heal_attack_boost": {"effective_ally_treatment"},
    "item_attack_power": {"attack_item_power"},
    "weaken_next_tactic": {"offensive_action_hit"},
    "exchange_attack_element": {"action_memory"},
    "initial_atb": {"opening_atb"},
    "drain_atb": {"attack_landed"},
    "refund_kill_atb": {"enemy_down"},
    "cleanse_on_action_end": {"action_end"},
    "shorten_ailment": {"ailment_duration"},
    "regenerate_on_action_end": {"action_end"},
    "action_chain_recovery": {"action_end"},
    "qimou_follow_up": {"action_end"},
    "poison_on_hit": {"attack_landed"},
    "drain_special_gauge": {"attack_landed"},
    "prefer_low_hp_target": {"enemy_attack_target"},
    "seal_combat_traits": {"normal_attack_hit"},
}
DAMAGE_FILTERS = {"any_direct", "physical", "physical_or_tactic", "tactic", "normal_attack", "elemental"}


SKILL_CATEGORIES = {"field_heal", "support", "attack", "special"}
ELEMENT_NAMES = ("none", "ice", "earth", "thunder", "wind", "fire")
NON_NONE_ELEMENTS = ELEMENT_NAMES[1:]
STATUS_NAMES = ("sleep", "blind", "poison", "confusion", "silence")
ELEMENT_OUTCOMES = ("resisted", "weak")
ENEMY_CATEGORIES = ("normal", "boss", "story_special")
ENEMY_EFFECTS = ("drain_hp", "drain_mp", "assassinate", "assassinate_item")
MAX_EFFECT_BAND = 65_535
NGPLUS_FIELDS = ("周目", "敌人ID", "HP", "攻击", "防御", "仙防", "智力", "速度定位", "目标等级", "经验", "金币")
# Enemies without spellcasting legitimately use intelligence 0.
NGPLUS_STAT_MINIMUMS = {"HP": 1, "攻击": 1, "防御": 1, "仙防": 0, "智力": 0}
characterTraitCapacity = 2
AI_ACTIONS = ("attack", "wait", "escape", "cast")
MAX_RECOVERY_DIVISOR = 65_535
SKILL_FIELDS = {"id", "name", "description", "category", "mp_cost", "all_targets", "operation", "learnable",
                "presentation_skill"}
# Fields a skill may carry beyond the common ones, by operation.
OPERATION_FIELDS = {
    "inspect_enemy": set(), "heal_hp": {"power"},
    "elemental_damage": {"power", "element", "stat_scale_percent", "mdef_pierce_percent"},
    "cure_status": {"cured_status"}, "revive": {"full_revival"}, "smoke_escape": set(),
    "timed_modifier": {"modifier"}, "drain_hp": set(), "drain_mp": set(), "instant_ko": set(),
    "status_sleep": set(), "status_blind": set(), "status_poison": set(), "status_confusion": set(),
    "status_silence": set(),
}


def number(value, maximum, location, minimum=0):
    if type(value) is not int or not minimum <= value <= maximum:
        raise ValueError(f"{location}: expected integer {minimum}..{maximum}")
    return value


def field(document, key, location):
    if not isinstance(document, dict) or key not in document:
        raise ValueError(f"{location}: missing {key}")
    return document[key]


def named(value, allowed, location):
    if not isinstance(value, str) or value not in allowed:
        raise ValueError(f"{location}: unknown name {value!r}")
    return value


def bands(rows, limit, location):
    """Read self-describing band rows such as {level_up_to: 10, ...}; limits must increase."""
    if not isinstance(rows, list) or not rows:
        raise ValueError(f"{location}: expected a non-empty list of bands")
    previous = 0
    limits = []
    for index, row in enumerate(rows):
        at = f"{location}/{index}"
        if not isinstance(row, dict) or limit not in row:
            raise ValueError(f"{at}: band needs {limit}")
        current = number(row[limit], 0xFFFF_FFFF, f"{at}/{limit}", 1)
        if current <= previous:
            raise ValueError(f"{at}/{limit}: band limits must increase")
        limits.append(current)
        previous = current
    return limits


def skill_map(skills_doc):
    rows = skills_doc["skills"] if isinstance(skills_doc, dict) else skills_doc
    return {row["id"]: row for row in rows}


def skill_reference(skills, identity, location):
    by_id = skills if isinstance(skills, dict) else skill_map(skills)
    if type(identity) is not int or identity < 0 or (identity and identity not in by_id):
        raise ValueError(f"{location}: unknown skill ID {identity!r}")
    return identity


def compile_skills(source, documents):
    import copy, json
    from glyph_text import panel_glyphs
    path = source / "skills" / "skills.json"
    raw = json.loads(path.read_text(encoding="utf-8"))
    if set(raw) != {"schema", "skills"} or raw.get("schema") != 1 or not isinstance(raw["skills"], list) or not raw["skills"]:
        raise ValueError("skills/skills.json: expected schema 1 with non-empty skills list")
    glyphs = documents["font_glyphs.json"]["glyphs"]
    by_id = {}
    compiled = []
    for entry in raw["skills"]:
        if not isinstance(entry, dict):
            raise ValueError("skills/skills.json: skill must be an object")
        identity = number(entry.get("id"), 0xFFFF_FFFF, "skills/skills.json/id")
        if not identity or identity in by_id:
            raise ValueError(f"skills/skills.json/{identity}: invalid or duplicate skill ID")
        location = f"skills/skills.json/{identity}"
        name = entry.get("name")
        description = entry.get("description")
        category = entry.get("category")
        if not isinstance(category, str) or category not in SKILL_CATEGORIES:
            raise ValueError(f"{location}/category: unknown category {category!r}")
        number(entry.get("mp_cost"), 0xFFFF_FFFF, f"{location}/mp_cost")
        if type(entry.get("all_targets")) is not bool:
            raise ValueError(f"{location}/all_targets: expected boolean")
        if type(entry.get("learnable")) is not bool:
            raise ValueError(f"{location}/learnable: expected boolean")
        operation = entry.get("operation")
        if not isinstance(operation, str) or operation not in OPERATIONS:
            raise ValueError(f"{location}/operation: unknown operation {operation!r}")
        if entry["all_targets"] and operation in {"drain_hp", "drain_mp"}:
            raise ValueError(f"{location}/all_targets: {operation} requires a single target")
        extra = set(entry) - SKILL_FIELDS - OPERATION_FIELDS[operation]
        if extra:
            raise ValueError(f"{location}: unexpected fields for {operation}: {sorted(extra)}")
        if operation == "heal_hp":
            number(entry.get("power"), 0xFFFF_FFFF, f"{location}/power")
        if operation == "elemental_damage":
            number(entry.get("power"), 0xFFFF_FFFF, f"{location}/power")
            named(entry.get("element"), ELEMENT_NAMES, f"{location}/element")
            if "stat_scale_percent" in entry:
                number(entry["stat_scale_percent"], 1000, f"{location}/stat_scale_percent")
            if "mdef_pierce_percent" in entry:
                number(entry["mdef_pierce_percent"], 100, f"{location}/mdef_pierce_percent")
        if operation == "timed_modifier":
            modifier = entry.get("modifier")
            if not isinstance(modifier, str) or modifier not in MODIFIERS:
                raise ValueError(f"{location}/modifier: unknown battle modifier")
        if "cured_status" in entry:
            named(entry["cured_status"], STATUS_NAMES, f"{location}/cured_status")
        if "full_revival" in entry and type(entry["full_revival"]) is not bool:
            raise ValueError(f"{location}/full_revival: expected boolean")
        row = copy.deepcopy(entry)
        row["name_glyphs"] = panel_glyphs(name, glyphs, f"{location}/name", minimum=4)
        row["description_glyphs"] = panel_glyphs(description, glyphs, f"{location}/description", allow_lines=True)
        by_id[identity] = row
        compiled.append(row)
    for row in compiled:
        if "presentation_skill" in row:
            ref = row["presentation_skill"]
            if type(ref) is not int or ref not in by_id or by_id[ref]["operation"] != row["operation"]:
                raise ValueError(f"skills/skills.json/{row['id']}/presentation_skill: invalid visual reference")
    compiled.sort(key=lambda r: r["id"])
    documents["skills.json"] = {"schema": 1, "skills": compiled}


def compile_combat_tables(source, documents):
    import json
    from enemy_speed_anchor import SpeedAnchor
    compile_skills(source, documents)
    documents["enemies.json"] = json.loads((source / "enemies" / "enemies.json").read_text(encoding="utf-8"))
    anchor = SpeedAnchor(source)
    for index, row in enumerate(documents["enemies.json"]["enemies"], 1):
        tier = number(row["speed_tier"], 0xFFFF_FFFF, f"enemies.json/enemies/{index}/speed_tier")
        compiled = {}
        for key, value in row.items():
            if key == "speed_tier":
                compiled["speed"] = anchor.derived_speed(tier, row["level"])
            else:
                compiled[key] = value
        documents["enemies.json"]["enemies"][index - 1] = compiled
    from map_catalog import find as find_map_catalog
    catalog = find_map_catalog(source)
    encounters = json.loads((source / "encounters" / "encounters.json").read_text(encoding="utf-8"))
    encounters["map_encounters"] = {str(catalog.map_id(name)): kind
                                    for name, kind in encounters["map_encounters"].items()}
    encounters["schema"] = 2
    documents["encounters.json"] = encounters
    documents["combat_rules.json"] = json.loads((source / "combat" / "rules.json").read_text(encoding="utf-8"))
    documents["ngplus.json"] = compile_ngplus(source, documents, anchor)


def csv_number(value, minimum, maximum, location):
    import re
    text = value.strip() if isinstance(value, str) else ""
    if not re.fullmatch(r"[0-9]+", text):
        raise ValueError(f"{location}: expected integer {minimum}..{maximum}")
    result = int(text)
    if not minimum <= result <= maximum:
        raise ValueError(f"{location}: expected integer {minimum}..{maximum}")
    return result


def ngplus_enemy_categories(enemies_doc):
    expected = {}
    for identity, row in enemy_rows_by_id(enemies_doc).items():
        category = named(row.get("category"), ENEMY_CATEGORIES, f"enemies.json/{identity}/category")
        if category != "story_special":
            expected[identity] = category
    return expected


def ngplus_story_specials(enemies_doc):
    return {row["id"] for row in enemies_doc["enemies"] if row["category"] == "story_special"}


def rows_by_id(document, rows_key, schema, minimum):
    path = f"{rows_key}.json/{rows_key}"
    if (not isinstance(document, dict) or document.get("schema") != schema
            or not isinstance(document.get(rows_key), list) or not document[rows_key]):
        raise ValueError(f"{path}: expected schema {schema} with a non-empty list")
    by_id = {}
    for index, row in enumerate(document[rows_key]):
        if not isinstance(row, dict):
            raise ValueError(f"{path}/{index}: expected a definition")
        identity = number(row.get("id"), 65535, f"{path}/{index}/id", minimum)
        if identity in by_id:
            raise ValueError(f"{path}/{index}/id: duplicate ID {identity}")
        by_id[identity] = row
    return by_id


def enemy_rows_by_id(document):
    return rows_by_id(document, "enemies", 1, 1)


def encounter_rows_by_id(document):
    return rows_by_id(document, "encounters", 2, 0)


def compile_ngplus(source, documents, anchor):
    roles = read_speed_roles(source)
    path = source / "enemies" / "ngplus.csv"
    return parse_ngplus(path.read_text(encoding="utf-8-sig"), "enemies/ngplus.csv",
                        documents["enemies.json"], anchor, roles)


def read_speed_roles(source):
    """Enemy speed = role multiplier times the per-playthrough factor."""
    import json
    path = source / "enemies" / "speed_roles.json"
    document = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(document, dict) or document.get("schema") != 1 or set(document) != {
            "schema", "min_multiplier", "max_multiplier", "roles", "playthrough_multipliers"}:
        raise ValueError("enemies/speed_roles.json: expected schema 1 with the role and playthrough tables")
    def positive(value):
        return type(value) in (int, float) and value > 0
    if not positive(document["min_multiplier"]) or not positive(document["max_multiplier"]) or \
            document["min_multiplier"] > document["max_multiplier"]:
        raise ValueError("enemies/speed_roles.json: multiplier bounds must be positive and ordered")
    roles = document["roles"]
    if not isinstance(roles, dict) or not roles or not all(isinstance(name, str) and positive(value)
                                                           for name, value in roles.items()):
        raise ValueError("enemies/speed_roles.json: roles must map names to positive multipliers")
    playthroughs = document["playthrough_multipliers"]
    if not isinstance(playthroughs, dict) or sorted(playthroughs) != ["2", "3", "4", "5"] or \
            not all(positive(value) for value in playthroughs.values()):
        raise ValueError("enemies/speed_roles.json: playthrough_multipliers must cover playthroughs 2..5")
    return document


def parse_ngplus(text, location, enemies_doc, anchor, roles):
    import csv, io
    expected = ngplus_enemy_categories(enemies_doc)
    special = ngplus_story_specials(enemies_doc)
    if text.startswith("\ufeff"):
        text = text[1:]
    reader = csv.DictReader(io.StringIO(text))
    fields = list(reader.fieldnames or [])
    if fields and fields[0].startswith("\ufeff"):
        fields[0] = fields[0][1:]
    if tuple(fields) != NGPLUS_FIELDS:
        raise ValueError(f"{location}: expected exactly the columns {list(NGPLUS_FIELDS)}")
    rows = []
    seen = set()
    target_by_enemy = {}
    for line, raw in enumerate(reader, 2):
        at = f"{location}/{line}"
        if None in raw:
            raise ValueError(f"{at}: too many columns")
        if any(raw[field] is None for field in NGPLUS_FIELDS):
            raise ValueError(f"{at}: missing column value")
        playthrough = csv_number(raw["周目"], 2, 5, f"{at}/周目")
        identity = csv_number(raw["敌人ID"], 1, 65535, f"{at}/敌人ID")
        if identity not in expected and identity not in special:
            raise ValueError(f"{at}/敌人ID: unknown enemy")
        story_special = identity in special
        key = (playthrough, identity)
        if key in seen:
            raise ValueError(f"{at}: duplicate playthrough/enemy row")
        seen.add(key)
        row = {"playthrough": playthrough, "id": identity}
        for csv_field, json_field in (("HP", "hp"), ("攻击", "attack"), ("防御", "defense"),
                                      ("仙防", "magic_defense"), ("智力", "intelligence")):
            row[json_field] = csv_number(raw[csv_field], NGPLUS_STAT_MINIMUMS[csv_field], 0xFFFF_FFFF,
                                         f"{at}/{csv_field}")
        target_level = csv_number(raw["目标等级"], 1, 0xFFFF_FFFF, f"{at}/目标等级")
        role = raw["速度定位"].strip()
        if role not in roles["roles"]:
            raise ValueError(f"{at}/速度定位: unknown role {role!r}")
        multiplier = roles["roles"][role] * roles["playthrough_multipliers"][str(playthrough)]
        multiplier = min(roles["max_multiplier"], max(roles["min_multiplier"], multiplier))
        row["speed"] = anchor.multiplier_speed(multiplier, target_level)
        row["target_level"] = target_level
        row["xp_reward"] = csv_number(raw["经验"], 0 if story_special else 1, 0xFFFF_FFFF, f"{at}/经验")
        row["gold_reward"] = csv_number(raw["金币"], 0, 0xFFFF_FFFF_FFFF_FFFF, f"{at}/金币")
        target_by_enemy.setdefault(identity, {})[playthrough] = target_level
        rows.append(row)
    for identity, levels in target_by_enemy.items():
        if sorted(levels) != [2, 3, 4, 5]:
            raise ValueError(f"{location}/{identity}: target levels do not cover playthroughs 2..5")
        for playthrough in range(3, 6):
            if levels[playthrough] <= levels[playthrough - 1]:
                raise ValueError(f"{location}/{identity}: target level must increase each playthrough")
    document = {"schema": 3, "enemies": sorted(rows, key=lambda row: (row["playthrough"], row["id"]))}
    validate_ngplus(document, enemies_doc)
    return document


def validate_ngplus(document, enemies_doc):
    expected = ngplus_enemy_categories(enemies_doc)
    special = ngplus_story_specials(enemies_doc)
    if not isinstance(document, dict) or set(document) != {"schema", "enemies"} or document.get("schema") != 3:
        raise ValueError("ngplus.json: expected schema 3 with enemies rows")
    base_gold = {row["id"]: row["gold_reward"] for row in enemies_doc["enemies"]}
    rows = document["enemies"]
    if not isinstance(rows, list) or not rows:
        raise ValueError("ngplus.json/enemies: expected a non-empty list")
    seen = set()
    target_by_enemy = {}
    for index, row in enumerate(rows):
        path = f"ngplus.json/enemies/{index}"
        section(row, {"playthrough", "id", "hp", "attack", "defense", "magic_defense", "intelligence", "speed",
                      "target_level", "xp_reward", "gold_reward"}, path)
        playthrough = number(row["playthrough"], 5, f"{path}/playthrough", 1)
        if playthrough == 1:
            raise ValueError(f"{path}/playthrough: playthrough 1 must use enemies.json")
        identity = number(row["id"], 65535, f"{path}/id", 1)
        if identity not in expected and identity not in special:
            raise ValueError(f"{path}/id: unknown enemy")
        story_special = identity in special
        for name, minimum in (("hp", 1), ("attack", 1), ("defense", 1), ("magic_defense", 0), ("intelligence", 0), ("speed", 1)):
            number(row[name], 0xFFFF_FFFF, f"{path}/{name}", minimum)
        target_level = number(row["target_level"], 0xFFFF_FFFF, f"{path}/target_level", 1)
        xp_reward = number(row["xp_reward"], 0xFFFF_FFFF, f"{path}/xp_reward", 0 if story_special else 1)
        gold_reward = number(row["gold_reward"], 0xFFFF_FFFF_FFFF_FFFF, f"{path}/gold_reward")
        if story_special:
            if xp_reward or gold_reward:
                raise ValueError(f"{path}: story special enemies must keep zero reward overrides")
        elif gold_reward != base_gold[identity]:
            raise ValueError(f"{path}/gold_reward: expected {base_gold[identity]} from the playthrough-one gold")
        target_by_enemy.setdefault(identity, {})[playthrough] = target_level
        key = (playthrough, identity)
        if key in seen:
            raise ValueError(f"{path}: duplicate playthrough/enemy row")
        seen.add(key)
    for playthrough in range(2, 6):
        present = {identity for week, identity in seen if week == playthrough}
        required = set(expected) | special
        missing = sorted(required - present)
        extra = sorted(present - required)
        if missing or extra:
            raise ValueError(f"ngplus.json: playthrough {playthrough} missing {missing} extra {extra}")
    for identity, levels in target_by_enemy.items():
        if sorted(levels) != [2, 3, 4, 5]:
            raise ValueError(f"ngplus.json: enemy {identity} target levels do not cover playthroughs 2..5")
        for playthrough in range(3, 6):
            if levels[playthrough] <= levels[playthrough - 1]:
                raise ValueError(f"ngplus.json: enemy {identity} target level must increase each playthrough")


def section(document, keys, location):
    if not isinstance(document, dict) or set(document) != set(keys):
        raise ValueError(f"{location}: expected exactly the fields {sorted(keys)}")
    return document


def validate_rules(rules):
    location = "combat_rules.json"
    section(rules, ("schema", "party_formation", "accuracy", "atb", "element_matchup", "recovery", "effect_chance",
                    "enemy_effect_limits", "poison_damage", "status_frames"), location)
    if rules["schema"] != 3:
        raise ValueError(f"{location}: expected schema 3")
    party = section(rules["party_formation"], ("front_x", "rear_offset", "column_step", "first_y", "row_step"),
                    f"{location}/party_formation")
    for key, maximum in (("front_x", 256), ("rear_offset", 32), ("column_step", 32),
                         ("first_y", 224), ("row_step", 64)):
        number(party[key], maximum, f"{location}/party_formation/{key}")
    if party["front_x"] + 3 * party["column_step"] + party["rear_offset"] > 256:
        raise ValueError(f"{location}/party_formation: rear column leaves the battle viewport")
    if party["first_y"] + 3 * party["row_step"] > 224:
        raise ValueError(f"{location}/party_formation: rear rank leaves the battle viewport")
    accuracy = section(rules["accuracy"], ("level_bands",), f"{location}/accuracy")
    for index, row in enumerate(accuracy["level_bands"]):
        at = f"{location}/accuracy/level_bands/{index}"
        section(row, ("level_up_to", "party_hit_percent", "enemy_hit_percent"), at)
        number(row["party_hit_percent"], 100, f"{at}/party_hit_percent")
        number(row["enemy_hit_percent"], 100, f"{at}/enemy_hit_percent")
    bands(accuracy["level_bands"], "level_up_to", f"{location}/accuracy/level_bands")
    atb = section(rules["atb"], ("base_rate", "speed_exponent", "max_rate", "haste_rate_percent",
                                 "slow_rate_percent", "enemy_action_reset"), f"{location}/atb")
    import math
    for key in ("base_rate", "speed_exponent", "max_rate"):
        value = atb[key]
        if type(value) not in (int, float) or not math.isfinite(value) or value <= 0:
            raise ValueError(f"{location}/atb/{key}: expected a positive finite number")
    number(atb["haste_rate_percent"], 1000, f"{location}/atb/haste_rate_percent", 1)
    number(atb["slow_rate_percent"], 1000, f"{location}/atb/slow_rate_percent", 1)
    reset = section(atb["enemy_action_reset"], ("edge_restart_bound", "bands"), f"{location}/atb/enemy_action_reset")
    number(reset["edge_restart_bound"], 32, f"{location}/atb/enemy_action_reset/edge_restart_bound")
    for index, row in enumerate(reset["bands"]):
        at = f"{location}/atb/enemy_action_reset/bands/{index}"
        section(row, ("level_up_to", "low_restart_bound", "high_restart_bound"), at)
        low = number(row["low_restart_bound"], 32, f"{at}/low_restart_bound")
        if number(row["high_restart_bound"], 32, f"{at}/high_restart_bound") < low:
            raise ValueError(f"{at}: high_restart_bound is below low_restart_bound")
    bands(reset["bands"], "level_up_to", f"{location}/atb/enemy_action_reset/bands")
    matchup = section(rules["element_matchup"], ("physical_defense_change_percent", "spell_weak_bonus_percent",
                                                 "spell_resist_penalty_percent", "resisted", "weak"),
                      f"{location}/element_matchup")
    number(matchup["physical_defense_change_percent"], 100, f"{location}/element_matchup/physical_defense_change_percent")
    number(matchup["spell_weak_bonus_percent"], 100, f"{location}/element_matchup/spell_weak_bonus_percent")
    number(matchup["spell_resist_penalty_percent"], 100, f"{location}/element_matchup/spell_resist_penalty_percent")
    seen = {}
    for outcome in ELEMENT_OUTCOMES:
        if not isinstance(matchup[outcome], list):
            raise ValueError(f"{location}/element_matchup/{outcome}: expected a list of attacker/defender pairs")
        for index, pair in enumerate(matchup[outcome]):
            at = f"{location}/element_matchup/{outcome}/{index}"
            section(pair, ("attacker", "defender"), at)
            key = (named(pair["attacker"], NON_NONE_ELEMENTS, f"{at}/attacker"),
                   named(pair["defender"], NON_NONE_ELEMENTS, f"{at}/defender"))
            if key in seen:
                raise ValueError(f"{at}: {key[0]} against {key[1]} is already {seen[key]}")
            seen[key] = outcome
    recovery = section(rules["recovery"], ("level_bands",), f"{location}/recovery")
    for index, row in enumerate(recovery["level_bands"]):
        at = f"{location}/recovery/level_bands/{index}"
        section(row, ("level_up_to", "divisor"), at)
        number(row["divisor"], MAX_RECOVERY_DIVISOR, f"{at}/divisor", 1)
    bands(recovery["level_bands"], "level_up_to", f"{location}/recovery/level_bands")
    ec = section(rules["effect_chance"], ("base_percent", "band_step_percent", "penalty_step_percent",
                                          "min_percent", "max_percent", "levels_per_band", "max_level_band",
                                          "assassination_penalty"), f"{location}/effect_chance")
    for k in ("base_percent", "band_step_percent", "penalty_step_percent", "min_percent", "max_percent",
              "assassination_penalty"):
        number(ec[k], 100, f"{location}/effect_chance/{k}")
    number(ec["levels_per_band"], MAX_EFFECT_BAND, f"{location}/effect_chance/levels_per_band", 1)
    number(ec["max_level_band"], MAX_EFFECT_BAND, f"{location}/effect_chance/max_level_band")
    if ec["min_percent"] > ec["max_percent"]:
        raise ValueError("combat_rules.json/effect_chance: min_percent exceeds max_percent")
    limits = section(rules["enemy_effect_limits"], ENEMY_EFFECTS, f"{location}/enemy_effect_limits")
    for effect, limit in limits.items():
        if limit is not None:
            number(limit, 0xFFFF_FFFF_FFFF_FFFF, f"{location}/enemy_effect_limits/{effect}")
    poison = section(rules["poison_damage"], ("minimum", "maximum"), f"{location}/poison_damage")
    minimum = number(poison["minimum"], 0xFFFF_FFFF, f"{location}/poison_damage/minimum", 1)
    if number(poison["maximum"], 0xFFFF_FFFF, f"{location}/poison_damage/maximum", 1) < minimum:
        raise ValueError("combat_rules.json/poison_damage: maximum is below minimum")
    frames = section(rules["status_frames"], STATUS_NAMES, f"{location}/status_frames")
    for st, frame in frames.items():
        number(frame, 0xFFFF_FFFF, f"{location}/status_frames/{st}", 1)


def validate_status_frame_references(rules, battle_art):
    location = "battle_art.json/presentation/status_animations"
    starts = set()
    for index, clip in enumerate(battle_art["presentation"]["status_animations"]):
        at = f"{location}/{index}/frames"
        rows = clip.get("frames")
        if not isinstance(rows, list) or not rows or not isinstance(rows[0], list) or len(rows[0]) != 2:
            raise ValueError(f"{at}: expected an opening frame")
        starts.add(number(rows[0][0], 0xFFFF_FFFF, f"{at}/0/frame"))
    for status, frame in rules["status_frames"].items():
        if frame not in starts:
            raise ValueError(f"combat_rules.json/status_frames/{status}: unknown status animation start {frame}")


def validate_enemy_rewards(enemy, path, items):
    drops = enemy.get("drops")
    if drops is not None:
        if not isinstance(drops, list) or not drops:
            raise ValueError(f"{path}/drops: expected a non-empty drop list")
        total = 0
        for index, entry in enumerate(drops):
            at = f"{path}/drops/{index}"
            section(entry, ("item", "quantity", "chance"), at)
            number(entry["item"], 65535, f"{at}/item", 1)
            if items is not None and entry["item"] not in items:
                raise ValueError(f"{at}/item: unknown item")
            number(entry["quantity"], 99, f"{at}/quantity", 1)
            total += number(entry["chance"], 10000, f"{at}/chance", 1)
        if total > 10000:
            raise ValueError(f"{path}/drops: mutually exclusive drop probabilities exceed 100%")
    first_win = enemy.get("first_win")
    if first_win is not None:
        at = f"{path}/first_win"
        section(first_win, ("item", "quantity"), at)
        number(first_win["item"], 65535, f"{at}/item", 1)
        if items is not None and first_win["item"] not in items:
            raise ValueError(f"{at}/item: unknown item")
        number(first_win["quantity"], 99, f"{at}/quantity", 1)


def validate_enemies(documents, defined, items=None):
    enemies = enemy_rows_by_id(documents["enemies.json"])
    skills = skill_map(documents["skills.json"])
    for identity, enemy in enemies.items():
        path = f"enemies.json/enemies/{identity}"
        required = {"id", "level", "hp", "mp", "attack", "defense", "magic_defense", "intelligence", "speed", "element", "hit_rate",
                    "critical_rate", "ai", "skills", "gold_reward", "xp_reward", "category", "effect_band"}
        optional = {"traits", "drops", "first_win", "hard_hp_percent", "effect_immunities"}
        if not required <= enemy.keys() or not enemy.keys() <= required | optional:
            raise ValueError(f"{path}: invalid enemy fields {sorted(enemy.keys() ^ required)}")
        number(enemy["effect_band"], MAX_EFFECT_BAND, f"{path}/effect_band")
        immunities = enemy.get("effect_immunities", [])
        if not isinstance(immunities, list):
            raise ValueError(f"{path}/effect_immunities: expected a list of effects")
        for index, immunity in enumerate(immunities):
            named(immunity, ENEMY_EFFECTS, f"{path}/effect_immunities/{index}")
        if len(set(immunities)) != len(immunities):
            raise ValueError(f"{path}/effect_immunities: duplicate effect")
        for name in ("hp", "mp", "attack", "defense", "magic_defense", "intelligence", "speed"):
            number(enemy[name], 0xFFFF_FFFF, f"{path}/{name}")
        number(enemy["gold_reward"], 0xFFFF_FFFF_FFFF_FFFF, f"{path}/gold_reward")
        for name in ("hit_rate", "critical_rate"):
            number(enemy[name], 100, f"{path}/{name}")
        number(enemy["xp_reward"], 0xFFFF_FFFF, f"{path}/xp_reward")
        number(enemy["level"], 0xFFFF_FFFF, f"{path}/level")
        named(enemy["element"], ELEMENT_NAMES, f"{path}/element")
        ai = section(enemy["ai"], AI_ACTIONS, f"{path}/ai")
        total_ai = sum(number(ai[k], 100, f"{path}/ai/{k}") for k in AI_ACTIONS)
        if total_ai != 100:
            raise ValueError(f"{path}/ai: weights must sum to 100 (got {total_ai})")
        if not isinstance(enemy["skills"], list):
            raise ValueError(f"{path}/skills: expected a skill list")
        if ai["cast"] and enemy["mp"] and not enemy["skills"]:
            raise ValueError(f"{path}/skills: a positive cast weight with positive MP requires at least one skill")
        for index, skill in enumerate(enemy["skills"]):
            skill_reference(skills, skill, f"{path}/skills/{index}")
        category = named(enemy["category"], ENEMY_CATEGORIES, f"{path}/category")
        if "hard_hp_percent" in enemy:
            if category != "boss":
                raise ValueError(f"{path}/hard_hp_percent: only bosses can declare hard-mode HP")
            number(enemy["hard_hp_percent"], 10000, f"{path}/hard_hp_percent", 1)
        bound = enemy.get("traits", [])
        if not isinstance(bound, list) or len(bound) > 3:
            raise ValueError(f"{path}/traits: expected up to three trait ids")
        if category == "story_special" and bound:
            raise ValueError(f"{path}/traits: story special enemies cannot have traits")
        for index, trait in enumerate(bound):
            at = f"{path}/traits/{index}"
            if type(trait) is not int or trait not in defined:
                raise ValueError(f"{at}: unknown battle trait {trait!r}")
            normal, boss = defined[trait]
            if not (boss if category == "boss" and boss is not None else normal):
                raise ValueError(f"{at}: trait has no effects for a {category} enemy")
        if len(set(bound)) != len(bound):
            raise ValueError(f"{path}/traits: duplicate trait binding")
        validate_enemy_rewards(enemy, path, items)
    return enemies


def validate_encounters(documents, enemy_ids):
    encounters_doc = documents["encounters.json"]
    battle_art = documents.get("battle_art.json")
    if not isinstance(battle_art, dict) or not isinstance(battle_art.get("enemies"), dict):
        raise ValueError("battle_art.json: expected an enemies table for encounter bounds")
    enemy_sizes = {int(identity): (row["width"], row["height"]) for identity, row in battle_art["enemies"].items()}
    encounters = encounter_rows_by_id(encounters_doc)
    if not isinstance(encounters_doc.get("map_encounters"), dict) \
            or any(type(kind) is not int or kind not in encounters or not encounters[kind].get("enabled", True)
                   or not encounters[kind].get("formations")
                   for kind in encounters_doc["map_encounters"].values()):
        raise ValueError("encounters.json/map_encounters: expected encounter references")
    for kind, enc in encounters.items():
        path = f"encounters.json/encounters/{kind}"
        required = {"id", "music", "can_escape", "allow_defeat", "choice_count", "formations"}
        if not required <= enc.keys() or not enc.keys() <= required | {"enabled"}:
            raise ValueError(f"{path}: invalid encounter fields")
        enabled = enc.get("enabled", True)
        if type(enabled) is not bool:
            raise ValueError(f"{path}/enabled: expected boolean")
        number(enc["music"], 255, f"{path}/music")
        if type(enc["can_escape"]) is not bool:
            raise ValueError(f"{path}/can_escape: expected boolean")
        if type(enc["allow_defeat"]) is not bool:
            raise ValueError(f"{path}/allow_defeat: expected boolean")
        number(enc["choice_count"], 255, f"{path}/choice_count")
        if not isinstance(enc["formations"], list):
            raise ValueError(f"{path}/formations: expected a formation list")
        if not enabled:
            if enc["formations"] or enc["choice_count"]:
                raise ValueError(f"{path}: disabled encounter must not have formations or choices")
            continue
        choices = set()
        for form in enc["formations"]:
            if not isinstance(form, dict) or set(form) != {"choice", "members"}:
                raise ValueError(f"{path}/formations: expected choice and members")
            fpath = f"{path}/formations/{form['choice']}"
            number(form["choice"], 255, f"{fpath}/choice")
            if form["choice"] in choices:
                raise ValueError(f"{fpath}: duplicate choice")
            choices.add(form["choice"])
            members = form["members"]
            if not isinstance(members, list) or not 1 <= len(members) <= 4:
                raise ValueError(f"{fpath}: expected 1..4 enemies")
            for idx, m in enumerate(members):
                if not isinstance(m, dict) or set(m) != {"enemy", "x", "y"}:
                    raise ValueError(f"{fpath}/{idx}: invalid formation member")
                number(m["enemy"], 65535, f"{fpath}/{idx}/enemy", 1)
                if m["enemy"] not in enemy_ids:
                    raise ValueError(f"{fpath}/{idx}/enemy: unknown enemy ID {m['enemy']}")
                number(m["x"], 65535, f"{fpath}/{idx}/x", -65535)
                number(m["y"], 65535, f"{fpath}/{idx}/y", -65535)
                if m["enemy"] not in enemy_sizes:
                    raise ValueError(f"{fpath}/{idx}: unknown enemy {m['enemy']} for encounter bounds")
                width, height = enemy_sizes[m["enemy"]]
                if m["y"] < 0:
                    raise ValueError(f"{fpath}/{idx}: enemy y must stay inside the battle viewport")
                if m["y"] + height > 144:
                    raise ValueError(f"{fpath}/{idx}: enemy bottom leaves the battle viewport")
                if m["x"] + width > 176:
                    raise ValueError(f"{fpath}/{idx}: enemy right edge leaves the battle viewport")
        if choices != set(range(max(1, enc["choice_count"]))):
            raise ValueError(f"{path}/formations: choices do not match choice_count")


def validate_encounter_gold(encounters, enemies):
    for encounter in encounters["encounters"]:
        for formation in encounter["formations"]:
            gold = sum(enemies[member["enemy"]]["gold_reward"] for member in formation["members"])
            if gold > 0xFFFF_FFFF_FFFF_FFFF:
                raise ValueError(f"encounters.json/encounters/{encounter['id']}/formations/{formation['choice']}: "
                                 "total gold reward exceeds 64-bit range")


def validate_combat(documents):
    if "combat.json" in documents:
        raise ValueError("combat.json: legacy monolithic combat table must be removed")
    skills_doc = documents["skills.json"]
    if skills_doc.get("schema") != 1 or not skills_doc.get("skills"):
        raise ValueError("skills.json: expected schema 1 with non-empty skills")
    skills = skill_map(skills_doc)

    rules = documents["combat_rules.json"]
    validate_rules(rules)
    validate_status_frame_references(rules, documents["battle_art.json"])
    defined = validate_traits(documents)
    items = {item["id"] for item in documents["items.json"]["items"]} if "items.json" in documents else None
    enemies = validate_enemies(documents, defined, items)
    if "interface.json" in documents:
        display_ids = set(documents["interface.json"]["battle"]["enemy_names"])
        expected_ids = {str(identity) for identity in enemies}
        if display_ids != expected_ids:
            raise ValueError(f"interface.json/battle/enemy_names: missing {sorted(expected_ids - display_ids)}, "
                             f"unknown {sorted(display_ids - expected_ids)}")
    validate_encounters(documents, enemies)
    validate_encounter_gold(documents["encounters.json"], enemies)
    if "ngplus.json" not in documents:
        raise ValueError("ngplus.json: missing compiled playthrough table")
    validate_ngplus(documents["ngplus.json"], documents["enemies.json"])

    for item in documents["items.json"]["items"]:
        use = item.get("use")
        if use and use["kind"] in ("skill", "revive_full"):
            path = f"items.json/{item['id']}/use/skill"
            if not skill_reference(skills, use.get("skill"), path):
                raise ValueError(f"{path}: item needs a skill")
        elif use and use["kind"] == "restore":
            validate_restore_use(use, f"items.json/{item['id']}/use")


def validate_restore_use(use, path):
    """Each restored resource uses an amount or an explicit full restore."""
    for field in ("full_hp", "full_mp"):
        if field in use and type(use[field]) is not bool:
            raise ValueError(f"{path}/{field}: expected boolean")
    hp = number(use.get("hp", 0), 0xFFFF_FFFF, f"{path}/hp")
    mp = number(use.get("mp", 0), 0xFFFF_FFFF, f"{path}/mp")
    if (use.get("full_hp") and hp) or (use.get("full_mp") and mp):
        raise ValueError(f"{path}: amount and full restore are mutually exclusive for the same resource")
    if not hp and not mp and not use.get("full_hp") and not use.get("full_mp"):
        raise ValueError(f"{path}: restore item needs hp or mp")


def validate_effect(entry, path):
    if not isinstance(entry, dict):
        raise ValueError(f"{path}: expected an effect object")
    effect = entry.get("effect")
    if not isinstance(effect, str) or effect not in TRAIT_EFFECTS:
        raise ValueError(f"{path}/effect: unknown battle trait effect {effect!r}")
    event = entry.get("event")
    if not isinstance(event, str) or event not in TRAIT_EVENTS:
        raise ValueError(f"{path}/event: unknown battle trait event {event!r}")
    if event not in TRAIT_EFFECT_EVENTS[effect]:
        raise ValueError(f"{path}: effect {effect!r} cannot trigger on {event!r}")
    for name, maximum in (("owner_hp_below_percent", 100), ("probability", 100)):
        number(entry.get(name, 100), maximum, f"{path}/{name}")
    if entry.get("probability", 100) < 1 and "low_hp_guard_probability" not in entry:
        raise ValueError(f"{path}/probability: expected 1..100")
    damage_event = event in {"damage_dealt", "damage_taken"}
    primary_maximum = {"survive_lethal_damage": (1 << 63) - 1, "seal_combat_traits": 0xFFFF_FFFF}.get(effect, 100)
    secondary_maximum = {"intimidate_detonate": 1000, "qimou_follow_up": 1000,
                         "heal_attack_boost": 0xFFFF_FFFF, "action_chain_recovery": 1000}.get(effect, 100)
    number(entry.get("primary", 0), primary_maximum, f"{path}/primary", -100 if damage_event else 0)
    number(entry.get("secondary", 0), secondary_maximum, f"{path}/secondary")
    if "damage_filter" in entry:
        mode = entry["damage_filter"]
        if not damage_event or not isinstance(mode, str) or mode not in DAMAGE_FILTERS:
            raise ValueError(f"{path}/damage_filter: expected a known filter on a damage event")
    if damage_event:
        if not -100 <= entry.get("primary", 0) <= 100:
            raise ValueError(f"{path}/primary: expected a percentage -100..100")
        number(entry.get("secondary", 0), 100, f"{path}/secondary")
    if effect in {"physical_defense_percent", "target_atb_scaled_damage",
                  "formation_damage", "elemental_damage", "intimidate_damage"}:
        number(entry.get("primary", 0), 100, f"{path}/primary")
    pierce_pair = effect in {"capped_defense_pierce", "critical_defense_pierce"}
    if pierce_pair or effect in {"critical_chance_points", "critical_damage_percent"}:
        number(entry.get("primary", 0), 100, f"{path}/primary")
    if pierce_pair:
        secondary = number(entry.get("secondary", 0), 100, f"{path}/secondary")
        if effect == "critical_defense_pierce" and secondary < entry.get("primary", 0):
            raise ValueError(f"{path}/secondary: must be at least the normal pierce rate")
    if effect in {"combo_strike", "counter_strike", "reflect_percent"}:
        number(entry.get("primary", 0), 100, f"{path}/primary")
    if effect == "reflect_percent":
        number(entry.get("secondary", 0), 100, f"{path}/secondary")
    if "replace_defeated_target" in entry and (
        effect not in {"combo_strike", "qimou_follow_up"} or type(entry["replace_defeated_target"]) is not bool
    ):
        raise ValueError(f"{path}/replace_defeated_target: expected a boolean on a follow-up strike")
    if "resource_mode" in entry:
        mode = entry["resource_mode"]
        if effect != "action_chain_recovery" or mode not in {"hp_first_then_mp", "hp_only", "mp_only"}:
            raise ValueError(f"{path}/resource_mode: expected a known recovery mode on action_chain_recovery")
    if "low_hp_guard_probability" in entry:
        if effect != "guard_substitute":
            raise ValueError(f"{path}/low_hp_guard_probability: expected a guard effect")
        if not number(entry["low_hp_guard_probability"], 100, f"{path}/low_hp_guard_probability"):
            raise ValueError(f"{path}/low_hp_guard_probability: expected 1..100")
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive protected HP threshold")
    if effect == "guard_substitute":
        number(entry.get("secondary", 0), 100, f"{path}/secondary")
        if "guard_single_tactic" in entry and type(entry["guard_single_tactic"]) is not bool:
            raise ValueError(f"{path}/guard_single_tactic: expected a boolean")
        if "guard_atb_reward" in entry:
            number(entry["guard_atb_reward"], 33, f"{path}/guard_atb_reward")
        if "guard_attack_boost" in entry:
            number(entry["guard_attack_boost"], 100, f"{path}/guard_attack_boost")
    if effect == "splash_attack":
        if not number(entry.get("primary", 0), 100, f"{path}/primary") or not number(entry.get("secondary", 0), 3, f"{path}/secondary"):
            raise ValueError(f"{path}: expected positive splash power and target count")
    if effect == "apply_intimidate":
        stacks = number(entry.get("primary", 0), 3, f"{path}/primary", 1)
        maximum = number(entry.get("secondary", 0), 3, f"{path}/secondary", stacks)
        if not stacks or not maximum:
            raise ValueError(f"{path}: expected positive intimidate stacks and max stacks")
    if effect == "intimidate_damage":
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive intimidate damage percentage")
        number(entry.get("secondary", 0), 100, f"{path}/secondary")
    if effect == "intimidate_detonate":
        if not number(entry.get("primary", 0), 100, f"{path}/primary") or not number(entry.get("secondary", 0), 1000, f"{path}/secondary"):
            raise ValueError(f"{path}: expected positive detonate HP percentage and strength cap percentage")
    if "boss_strength_multiplier" in entry:
        if effect != "execute_threshold" or not number(entry["boss_strength_multiplier"], 1000, f"{path}/boss_strength_multiplier", 1):
            raise ValueError(f"{path}/boss_strength_multiplier: expected a positive multiplier on execute_threshold")
    if effect == "execute_threshold":
        if not number(entry.get("primary", 0), 100, f"{path}/primary") or not number(entry.get("secondary", 0), 100, f"{path}/secondary") or entry.get("boss_strength_multiplier", 0) < 1:
            raise ValueError(f"{path}: expected positive normal/boss HP percentages and boss strength multiplier")
    if effect == "sharp_arrow_crit_bonus":
        if not number(entry.get("primary", 0), 100, f"{path}/primary") or not number(entry.get("secondary", 0), 3, f"{path}/secondary", 1):
            raise ValueError(f"{path}: expected positive sharp arrow crit bonus and max stacks 1..3")
    if effect == "gain_sharp_arrow":
        normal_gain = number(entry.get("primary", 0), 3, f"{path}/primary", 1)
        crit_gain = number(entry.get("secondary", 0), 3, f"{path}/secondary", normal_gain)
        if not normal_gain or not crit_gain:
            raise ValueError(f"{path}: expected positive sharp arrow gains")
    if effect == "charged_sniper_shot":
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected positive charged sniper defense pierce percentage")
        number(entry.get("secondary", 0), 100, f"{path}/secondary")
    if effect == "charged_sniper_drain_atb":
        if not number(entry.get("primary", 0), 33, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive gauge adjustment")
    if effect in {"repeat_offensive_tactic", "defense_to_attack_percent", "speed_to_attack_percent",
                  "sealed_target_damage", "missing_hp_damage", "atb_drain_resistance"}:
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive percentage")
    if effect == "missing_hp_damage" and not number(entry.get("secondary", 0), 100, f"{path}/secondary"):
        raise ValueError(f"{path}/secondary: expected a positive missing HP damage cap")
    if effect == "seal_duration_cap" and not number(entry.get("primary", 0), 10, f"{path}/primary", 1):
        raise ValueError(f"{path}/primary: expected a positive seal duration cap")
    if effect in {"ally_health_recovery", "tactic_health_recovery", "item_recovery", "wound", "tactic_mp_reduction"}:
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive percentage")
    if effect == "ally_health_recovery" and not number(entry.get("secondary", 0), 100, f"{path}/secondary"):
        raise ValueError(f"{path}/secondary: expected a positive low-HP recovery percentage")
    if effect in {"team_active_damage", "heal_attack_boost", "item_attack_power"}:
        primary = number(entry.get("primary", 0), 100, f"{path}/primary")
        if not primary and effect != "item_attack_power":
            raise ValueError(f"{path}/primary: expected a positive attack bonus percentage")
        if effect == "heal_attack_boost" and entry.get("secondary", 0) < 1:
            raise ValueError(f"{path}/secondary: expected a positive attack count")
        if effect == "item_attack_power":
            number(entry.get("secondary", 0), 100, f"{path}/secondary")
    if effect in {"weaken_next_tactic", "exchange_attack_element"}:
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive percentage")
        if effect == "weaken_next_tactic":
            number(entry.get("secondary", 0), 100, f"{path}/secondary")
        if effect == "exchange_attack_element" and not number(entry.get("secondary", 0), 100, f"{path}/secondary"):
            raise ValueError(f"{path}/secondary: expected a positive percentage")
    if effect in {"initial_atb", "drain_atb", "refund_kill_atb", "drain_special_gauge"}:
        if not number(entry.get("primary", 0), 33, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive gauge adjustment")
    if effect in {"shorten_ailment", "regenerate_on_action_end", "prefer_low_hp_target"}:
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive percentage")
    if effect == "action_chain_recovery":
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive recovery ratio percentage")
        number(entry.get("secondary", 0), 1000, f"{path}/secondary")
    if effect == "qimou_follow_up":
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive HP cost percentage")
        number(entry.get("secondary", 0), 1000, f"{path}/secondary")
        if "free_cost_hp_percent" in entry:
            number(entry["free_cost_hp_percent"], 100, f"{path}/free_cost_hp_percent")
    if effect == "seal_combat_traits" and entry.get("primary", 0) < 1:
        raise ValueError(f"{path}/primary: trait seal needs a positive allied action limit")
    number(entry.get("max_uses", 0), 0xFFFF_FFFF, path + "/max_uses")
    if effect == "survive_lethal_damage" and (entry.get("primary", 0) < 1 or entry.get("max_uses") != 1):
        raise ValueError(f"{path}: lethal damage protection needs retained HP and exactly one use")
    number(entry.get("cooldown_steps", 0), 0xFFFF_FFFF, path + "/cooldown_steps")
    if effect in {"tactic_mp_reduction", "team_active_damage", "exchange_attack_element", "initial_atb", "shorten_ailment"} and (entry.get("probability", 100) != 100 or any(
        entry.get(field, 0) for field in ("max_uses", "cooldown_steps", "owner_hp_below_percent")
    )):
        raise ValueError(f"{path}: passive trait property must be unconditional")
    number(entry.get("priority", 0), (1 << 31) - 1, path + "/priority", -(1 << 31))
    return event, effect


def character_trait_ids(source):
    """Trait ids bound by the editable character definitions."""
    import json
    ids = set()
    for path in sorted(source.glob("characters/*.json")):
        if path.name in ("packages.json", "experience.json"):
            continue
        for binding in json.loads(path.read_text(encoding="utf-8")).get("traits", []):
            ids.add(binding["id"])
    return ids


def register_trait_glyphs(documents, source=None):
    font = documents.get("font_glyphs.json")
    traits_doc = documents.get("battle_traits.json")
    if not font or not traits_doc:
        return
    from unicode_font import register
    glyphs = font["glyphs"]
    player_trait_ids = character_trait_ids(source) if source is not None else set()
    for row in traits_doc.get("traits", []):
        for ch in row.get("name", ""):
            register(ch, glyphs, f"battle_traits/{row.get('id')}/name")
        if row.get("id") in player_trait_ids:
            for ch in row.get("description", ""):
                register(ch, glyphs, f"battle_traits/{row.get('id')}/description")
    for ch in "无特性（封）、已未解锁级：":
        register(ch, glyphs, "battle_traits/inspect_labels")


def validate_traits(documents):
    """Validate trait definitions; returns trait id -> (has normal effects, has boss effects or None)."""
    doc = documents["battle_traits.json"]
    if not isinstance(doc, dict) or set(doc) != {"schema", "traits"} or doc["schema"] != 2 \
            or not isinstance(doc["traits"], list):
        raise ValueError("battle_traits.json: expected schema 2 with trait definitions only")
    defined = {}
    for row in doc["traits"]:
        path = f"battle_traits.json/traits/{row.get('id')}"
        identity = row.get("id")
        if type(identity) is not int or not 1 <= identity <= 65535 or identity in defined:
            raise ValueError(f"{path}: expected a unique trait id 1..65535")
        for name in ("name", "description"):
            if name in row and not isinstance(row[name], str):
                raise ValueError(f"{path}/{name}: expected a string")

        if "effects" not in row:
            raise ValueError(f"{path}: expected grouped effects")
        if row.keys() - {"id", "name", "description", "effects", "boss_effects"}:
            raise ValueError(f"{path}: grouped effects cannot have top-level effect fields")
        for field in ("effects", "boss_effects"):
            if field not in row:
                continue
            effects = row[field]
            if not isinstance(effects, list):
                raise ValueError(f"{path}/{field}: expected an effect array")
            keys = set()
            for index, entry in enumerate(effects):
                effect_path = f"{path}/{field}/{index}"
                key = validate_effect(entry, effect_path)
                if key in keys:
                    raise ValueError(f"{effect_path}: duplicate effect for the same event")
                keys.add(key)
        normal = bool(row["effects"])
        boss = bool(row["boss_effects"]) if "boss_effects" in row else None
        if not normal and not boss:
            raise ValueError(f"{path}/effects: expected one or more effects")
        defined[identity] = (normal, boss)
    return defined


def validate_character_traits(bindings, defined, location):
    """Character trait bindings are {id, min_level}; at most two, never boss-only traits."""
    if not isinstance(bindings, list) or len(bindings) > characterTraitCapacity:
        raise ValueError(f"{location}: expected up to {characterTraitCapacity} trait bindings")
    unique = set()
    for index, binding in enumerate(bindings):
        at = f"{location}/{index}"
        if not isinstance(binding, dict) or set(binding) != {"id", "min_level"}:
            raise ValueError(f"{at}: expected object with id and min_level")
        identity = binding["id"]
        if type(identity) is not int or identity not in defined:
            raise ValueError(f"{at}: unknown battle trait {identity!r}")
        if defined[identity][1] is not None:
            raise ValueError(f"{at}: character trait cannot have boss effects")
        if not number(binding["min_level"], (1 << 64) - 1, f"{at}/min_level", 1):
            raise ValueError(f"{at}/min_level: expected a positive level")
        if identity in unique:
            raise ValueError(f"{at}: duplicate trait binding {identity}")
        unique.add(identity)
    return bindings

