"""Validate compiled combat definitions and assign names to skill aliases."""

OPERATIONS = {
    "unavailable", "source_no_effect", "heal_hp", "elemental_damage",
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
    "owner_hp_scaled_damage", "target_atb_scaled_damage", "formation_damage", "elemental_damage",
    "survive_lethal_damage", "splash_attack", "lone_opponent_damage", "remaining_hp_damage", "execute_low_hp_target",
    "defense_attack_bonus", "defense_reflection", "repeat_offensive_tactic",
    "ally_health_recovery", "tactic_health_recovery", "item_recovery", "wound", "tactic_mp_reduction",
    "team_active_damage", "heal_attack_boost", "item_attack_power",
    "weaken_next_tactic", "exchange_attack_element",
    "initial_atb", "drain_atb", "refund_kill_atb", "cleanse_on_action_end", "shorten_ailment",
    "regenerate_on_action_end", "poison_on_hit", "drain_special_gauge", "prefer_low_hp_target",
    "seal_combat_traits",
}
# Each effect kind only binds to the trigger events whose settlement stage
# provides the data the effect needs.
TRAIT_EFFECT_EVENTS = {
    "free_strike": {"battle_start", "action_end"},
    "combo_strike": {"attack_landed"},
    "counter_strike": {"attack_received"},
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
    "owner_hp_scaled_damage": {"damage_dealt"},
    "target_atb_scaled_damage": {"damage_dealt"},
    "elemental_damage": {"damage_dealt"},
    "survive_lethal_damage": {"lethal_damage"},
    "splash_attack": {"attack_landed"},
    "lone_opponent_damage": {"damage_dealt"},
    "remaining_hp_damage": {"primary_attack_settled"},
    "execute_low_hp_target": {"primary_attack_settled"},
    "defense_attack_bonus": {"primary_attack_settled"},
    "defense_reflection": {"direct_damage_received"},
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
AI_ACTIONS = ("attack", "wait", "escape", "cast")


def number(value, maximum, location):
    if type(value) is not int or not 0 <= value <= maximum:
        raise ValueError(f"{location}: expected integer 0..{maximum}")
    return value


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
    from unicode_font import register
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
        identity = number(entry.get("id"), 255, "skills/skills.json/id")
        if not identity or identity in by_id:
            raise ValueError(f"skills/skills.json/{identity}: invalid or duplicate skill ID")
        location = f"skills/skills.json/{identity}"
        name = entry.get("name")
        description = entry.get("description")
        if not isinstance(name, str) or len(name) > 4:
            raise ValueError(f"{location}/name: expected string of at most 4 characters")
        if not isinstance(description, str) or any(ch in description for ch in "\r\n\t"):
            raise ValueError(f"{location}/description: invalid description")
        if sum(8 if ord(ch) < 128 else 16 for ch in description) > 232:
            raise ValueError(f"{location}/description: exceeds one line (232 pixels)")
        category = entry.get("category")
        if category not in SKILL_CATEGORIES:
            raise ValueError(f"{location}/category: unknown category {category!r}")
        number(entry.get("mp_cost"), 65535, f"{location}/mp_cost")
        if type(entry.get("all_targets")) is not bool:
            raise ValueError(f"{location}/all_targets: expected boolean")
        if type(entry.get("learnable")) is not bool:
            raise ValueError(f"{location}/learnable: expected boolean")
        operation = entry.get("operation")
        if operation not in OPERATIONS or operation == "unavailable":
            raise ValueError(f"{location}/operation: unknown or unavailable operation {operation!r}")
        if operation == "heal_hp":
            number(entry.get("power"), 65535, f"{location}/power")
        if operation == "elemental_damage":
            number(entry.get("power"), 65535, f"{location}/power")
            number(entry.get("element"), 5, f"{location}/element")
        if operation == "timed_modifier" and entry.get("modifier") not in MODIFIERS:
            raise ValueError(f"{location}/modifier: unknown battle modifier")
        if "cured_status" in entry:
            number(entry["cured_status"], 4, f"{location}/cured_status")
        if "full_revival" in entry and type(entry["full_revival"]) is not bool:
            raise ValueError(f"{location}/full_revival: expected boolean")
        row = copy.deepcopy(entry)
        row["name_glyphs"] = [register(ch, glyphs, f"{location}/name") for ch in name.ljust(4, "　")]
        row["description_glyphs"] = [register(ch, glyphs, f"{location}/description") for ch in description]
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
    compile_skills(source, documents)
    documents["enemies.json"] = json.loads((source / "enemies" / "enemies.json").read_text(encoding="utf-8"))
    documents["encounters.json"] = json.loads((source / "encounters" / "encounters.json").read_text(encoding="utf-8"))
    documents["combat_rules.json"] = json.loads((source / "combat" / "rules.json").read_text(encoding="utf-8"))


def validate_combat(documents):
    if "original_combat.json" in documents:
        raise ValueError("original_combat.json: legacy monolithic combat table must be removed")
    skills_doc = documents["skills.json"]
    if skills_doc.get("schema") != 1 or not skills_doc.get("skills"):
        raise ValueError("skills.json: expected schema 1 with non-empty skills")
    skills = skill_map(skills_doc)

    rules = documents["combat_rules.json"]
    if rules.get("schema") != 1 or set(rules) != {"schema", "accuracy", "atb", "element_matchup", "recovery", "effect_chance", "status_frames"}:
        raise ValueError("combat_rules.json: expected schema 1 with unified combat rule sections")
    accuracy = rules["accuracy"]
    level_count = len(accuracy["level_thresholds"])
    for field in ("party_level_hit_rates", "enemy_level_hit_rates"):
        rates = accuracy.get(field)
        if not isinstance(rates, list) or len(rates) != level_count:
            raise ValueError(f"combat_rules.json/accuracy/{field}: expected {level_count} percentage entries")
        for index, rate in enumerate(rates):
            number(rate, 100, f"combat_rules.json/accuracy/{field}/{index}")
    matchup = rules["element_matchup"]
    if set(matchup) != set(NON_NONE_ELEMENTS):
        raise ValueError("combat_rules.json/element_matchup: expected five named elements")
    for defender, row in matchup.items():
        if set(row) != set(NON_NONE_ELEMENTS):
            raise ValueError(f"combat_rules.json/element_matchup/{defender}: expected five attacker elements")
        for attacker, val in row.items():
            number(val, 2, f"combat_rules.json/element_matchup/{defender}/{attacker}")
    ec = rules["effect_chance"]
    if set(ec) != {"base_percent", "band_step_percent", "penalty_step_percent", "min_percent", "max_percent"}:
        raise ValueError("combat_rules.json/effect_chance: invalid formula parameters")
    for k in ec:
        number(ec[k], 100, f"combat_rules.json/effect_chance/{k}")
    if ec["min_percent"] > ec["max_percent"]:
        raise ValueError("combat_rules.json/effect_chance: min_percent exceeds max_percent")
    if set(rules["status_frames"]) != set(STATUS_NAMES):
        raise ValueError("combat_rules.json/status_frames: expected five status names")
    for st, frame in rules["status_frames"].items():
        number(frame, 65535, f"combat_rules.json/status_frames/{st}")

    enemies_doc = documents["enemies.json"]
    if enemies_doc.get("schema") != 1 or not isinstance(enemies_doc.get("enemies"), list) or not enemies_doc["enemies"]:
        raise ValueError("enemies.json: expected schema 1 with non-empty enemies list")
    enemies = enemies_doc["enemies"]
    for identity, enemy in enumerate(enemies, 1):
        path = f"enemies.json/enemies/{identity}"
        if enemy.get("id") != identity:
            raise ValueError(f"{path}/id: must equal its catalog index")
        if {"ai_group", "max_mp", "hit_probability_group", "critical_probability_group", "skill_list_source"} & enemy.keys():
            raise ValueError(f"{path}: remove legacy group/duplicate/ROM fields")
        for name in ("hp", "mp", "attack", "defense", "intelligence", "speed", "gold_reward"):
            number(enemy.get(name), 65535, f"{path}/{name}")
        for name in ("hit_rate", "critical_rate"):
            number(enemy.get(name), 100, f"{path}/{name}")
        number(enemy.get("xp_reward"), 0xFFFF_FFFF, path + "/xp_reward")
        number(enemy.get("level"), 99, path + "/level")
        if enemy.get("element") not in ELEMENT_NAMES:
            raise ValueError(f"{path}/element: unknown element {enemy.get('element')!r}")
        ai = enemy.get("ai")
        if not isinstance(ai, dict) or set(ai) != set(AI_ACTIONS):
            raise ValueError(f"{path}/ai: expected attack/wait/escape/cast percentage weights")
        total_ai = sum(number(ai[k], 100, f"{path}/ai/{k}") for k in AI_ACTIONS)
        if total_ai != 100:
            raise ValueError(f"{path}/ai: weights must sum to 100 (got {total_ai})")
        for index, skill in enumerate(enemy["skills"]):
            skill_reference(skills, skill, f"{path}/skills/{index}")

    encounters_doc = documents["encounters.json"]
    if encounters_doc.get("schema") != 1 or not isinstance(encounters_doc.get("encounters"), list):
        raise ValueError("encounters.json: expected schema 1 with encounters list")
    for kind, enc in enumerate(encounters_doc["encounters"]):
        path = f"encounters.json/encounters/{kind}"
        if enc.get("kind") != kind:
            raise ValueError(f"{path}/kind: must equal its index")
        number(enc.get("music"), 255, f"{path}/music")
        if type(enc.get("can_escape")) is not bool:
            raise ValueError(f"{path}/can_escape: expected boolean")
        number(enc.get("choice_count"), 255, f"{path}/choice_count")
        for form in enc["formations"]:
            fpath = f"{path}/formations/{form.get('choice')}"
            number(form.get("choice"), 255, f"{fpath}/choice")
            members = form.get("members")
            if not isinstance(members, list) or not 1 <= len(members) <= 4:
                raise ValueError(f"{fpath}: expected 1..4 enemies")
            for idx, m in enumerate(members):
                if not isinstance(m, dict) or set(m) != {"enemy", "x", "y", "load_art"}:
                    raise ValueError(f"{fpath}/{idx}: invalid formation member")
                if not 1 <= number(m["enemy"], len(enemies), f"{fpath}/{idx}/enemy") <= len(enemies):
                    raise ValueError(f"{fpath}/{idx}: unknown enemy reference")
                number(m["x"], 65535, f"{fpath}/{idx}/x")
                number(m["y"], 65535, f"{fpath}/{idx}/y")
                if type(m["load_art"]) is not bool:
                    raise ValueError(f"{fpath}/{idx}/load_art: expected boolean")

    for item in documents["items.json"]["items"]:
        use = item.get("use")
        if use and use["kind"] in ("skill", "revive_full"):
            path = f"items.json/{item['id']}/use/skill"
            if not skill_reference(skills, use.get("skill"), path):
                raise ValueError(f"{path}: item needs a skill")
    validate_traits(documents)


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
    for name in ("primary", "secondary"):
        value = entry.get(name, 0)
        if type(value) is not int or not -65535 <= value <= 65535:
            raise ValueError(f"{path}/{name}: expected integer -65535..65535")
    damage_event = event in {"damage_dealt", "damage_taken"}
    if "damage_filter" in entry:
        mode = entry["damage_filter"]
        if not damage_event or not isinstance(mode, str) or mode not in DAMAGE_FILTERS:
            raise ValueError(f"{path}/damage_filter: expected a known filter on a damage event")
    if damage_event:
        if not -100 <= entry.get("primary", 0) <= 100:
            raise ValueError(f"{path}/primary: expected a percentage -100..100")
        number(entry.get("secondary", 0), 100, f"{path}/secondary")
    if effect in {"physical_defense_percent", "owner_hp_scaled_damage", "target_atb_scaled_damage",
                  "formation_damage", "elemental_damage"}:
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
        effect != "combo_strike" or type(entry["replace_defeated_target"]) is not bool
    ):
        raise ValueError(f"{path}/replace_defeated_target: expected a boolean on a combo strike")
    if "low_hp_guard_probability" in entry:
        if effect != "guard_substitute":
            raise ValueError(f"{path}/low_hp_guard_probability: expected a guard effect")
        if not number(entry["low_hp_guard_probability"], 100, f"{path}/low_hp_guard_probability"):
            raise ValueError(f"{path}/low_hp_guard_probability: expected 1..100")
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive protected HP threshold")
    if effect == "guard_substitute":
        number(entry.get("secondary", 0), 100, f"{path}/secondary")
    if effect == "splash_attack":
        if not number(entry.get("primary", 0), 100, f"{path}/primary") or not number(entry.get("secondary", 0), 3, f"{path}/secondary"):
            raise ValueError(f"{path}: expected positive splash power and target count")
    if effect in {"remaining_hp_damage", "execute_low_hp_target"}:
        if not number(entry.get("primary", 0), 100, f"{path}/primary") or entry.get("secondary", 0) < 1:
            raise ValueError(f"{path}: expected a positive HP percentage and strength multiplier")
    if effect in {"defense_attack_bonus", "defense_reflection", "repeat_offensive_tactic"}:
        if not number(entry.get("primary", 0), 100, f"{path}/primary"):
            raise ValueError(f"{path}/primary: expected a positive percentage")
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
    if effect == "seal_combat_traits" and entry.get("primary", 0) < 1:
        raise ValueError(f"{path}/primary: trait seal needs a positive allied action limit")
    number(entry.get("max_uses", 0), 255, path + "/max_uses")
    if effect == "survive_lethal_damage" and (entry.get("primary", 0) < 1 or entry.get("max_uses") != 1):
        raise ValueError(f"{path}: lethal damage protection needs retained HP and exactly one use")
    number(entry.get("cooldown_steps", 0), 65535, path + "/cooldown_steps")
    if effect in {"tactic_mp_reduction", "team_active_damage", "exchange_attack_element", "initial_atb", "shorten_ailment"} and (entry.get("probability", 100) != 100 or any(
        entry.get(field, 0) for field in ("max_uses", "cooldown_steps", "owner_hp_below_percent")
    )):
        raise ValueError(f"{path}: passive trait property must be unconditional")
    value = entry.get("priority", 0)
    if type(value) is not int or not -128 <= value <= 127:
        raise ValueError(f"{path}/priority: expected integer -128..127")
    return event, effect


def register_trait_glyphs(documents):
    font = documents.get("font_glyphs.json")
    traits_doc = documents.get("battle_traits.json")
    if not font or not traits_doc:
        return
    from unicode_font import register
    glyphs = font["glyphs"]
    player_trait_ids = set()
    for binds in traits_doc.get("characters", {}).values():
        for entry in binds:
            player_trait_ids.add(entry["id"])
    for row in traits_doc.get("traits", []):
        for ch in row.get("name", ""):
            register(ch, glyphs, f"battle_traits/{row.get('id')}/name")
        if row.get("id") in player_trait_ids:
            for ch in row.get("description", ""):
                register(ch, glyphs, f"battle_traits/{row.get('id')}/description")
    for ch in "无特性（封）、已未解锁级：":
        register(ch, glyphs, "battle_traits/inspect_labels")


def validate_traits(documents):
    doc = documents["battle_traits.json"]
    if doc.get("schema") != 1:
        raise ValueError("battle_traits.json: expected schema 1")
    enemy_count = len(documents["enemies.json"]["enemies"])
    if "story_special_enemies" in doc:
        raise ValueError("battle_traits.json: use enemy_categories instead of story_special_enemies")
    categories = doc.get("enemy_categories", {})
    if "enemy_categories" in doc and (
        not isinstance(categories, dict)
        or categories.keys() != {str(identity) for identity in range(1, enemy_count + 1)}
        or any(value not in ("normal", "boss", "story_special") for value in categories.values())
    ):
        raise ValueError("battle_traits.json/enemy_categories: expected a category for every enemy ID")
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

    def bindings(table, capacity):
        for owner, ids in doc[table].items():
            path = f"battle_traits.json/{table}/{owner}"
            if not owner.isdigit() or int(owner) < 1:
                raise ValueError(f"{path}: expected a positive numeric owner id")
            if table == "enemies" and int(owner) > enemy_count:
                raise ValueError(f"{path}: unknown enemy id")
            category = categories.get(str(int(owner))) if table == "enemies" else None
            if category == "story_special":
                raise ValueError(f"{path}: story special enemies cannot have traits")
            if not isinstance(ids, list) or not 1 <= len(ids) <= capacity:
                raise ValueError(f"{path}: expected 1..{capacity} trait ids")
            unique = set()
            for index, identity in enumerate(ids):
                binding = f"{path}/{index}"
                if table == "characters":
                    if not isinstance(identity, dict) or identity.keys() != {"id", "min_level"}:
                        raise ValueError(f"{binding}: expected object with id and min_level")
                    if not number(identity["min_level"], (1 << 64) - 1, f"{binding}/min_level"):
                        raise ValueError(f"{binding}/min_level: expected a positive level")
                    identity = identity["id"]
                if type(identity) is not int or identity not in defined:
                    raise ValueError(f"{binding}: unknown battle trait {identity!r}")
                normal, boss = defined[identity]
                if table == "characters" and boss is not None:
                    raise ValueError(f"{binding}: character trait cannot have boss effects")
                if table == "enemies" and not (boss if category == "boss" and boss is not None else normal):
                    raise ValueError(f"{binding}: trait has no effects for the assigned category")
                if identity in unique:
                    raise ValueError(f"{binding}: duplicate trait binding {identity}")
                unique.add(identity)

    bindings("characters", 2)
    bindings("enemies", 3)
