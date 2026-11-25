"""Validate compiled combat definitions and assign names to skill aliases."""

OPERATIONS = {
    "unavailable", "source_no_effect", "heal_hp", "elemental_damage",
    "cure_status", "revive", "smoke_escape", "timed_modifier", "drain_hp",
    "drain_mp", "instant_ko", "status_sleep", "status_blind", "status_poison",
    "status_confusion", "status_silence",
}
MODIFIERS = {"attack_boost", "attack_weaken", "defense_boost", "defense_weaken", "haste", "slow"}
TRAIT_EVENTS = {
    "battle_start", "action_start", "attack_resolving", "attack_landed",
    "attack_received", "attack_missed", "heal_cast", "action_end", "enemy_down",
    "physical_defense", "damage_dealt", "damage_taken", "lethal_damage", "primary_attack_settled",
    "direct_damage_received", "offensive_tactic_landed", "tactic_cost",
    "ally_active_attack", "effective_ally_treatment", "attack_item_power",
    "offensive_action_hit", "action_memory",
    "opening_atb", "ailment_duration", "enemy_attack_target", "normal_attack_hit",
}
TRAIT_EFFECTS = {
    "attack_power_percent", "defense_pierce_percent", "final_damage_percent",
    "element_enchant", "lifesteal_percent", "reflect_percent",
    "recovery_percent", "free_strike", "counter_strike", "combo_strike",
    "guard_substitute", "kill_hurry",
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
    "kill_hurry": {"enemy_down"},
    "lifesteal_percent": {"attack_landed"},
    "reflect_percent": {"attack_received"},
    "recovery_percent": {"heal_cast"},
    "attack_power_percent": {"action_start", "attack_resolving"},
    "defense_pierce_percent": {"action_start", "attack_resolving"},
    "final_damage_percent": {"action_start", "attack_resolving"},
    "element_enchant": {"action_start", "attack_resolving"},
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


def number(value, maximum, location):
    if type(value) is not int or not 0 <= value <= maximum:
        raise ValueError(f"{location}: expected integer 0..{maximum}")
    return value


def skill_reference(skills, identity, location):
    if type(identity) is not int or not 0 <= identity < len(skills):
        raise ValueError(f"{location}: unknown skill ID {identity!r}")
    if identity and skills[identity]["operation"] == "unavailable":
        raise ValueError(f"{location}: skill {identity} is unavailable")
    return identity


def compile_skill_presentations(documents):
    skills = documents["original_combat.json"]["skills"]
    names = documents["original_interface.json"]["battle"]["skill_names"]
    original_count = len(names) // 4
    for identity in range(original_count, len(skills)):
        row = skills[identity]
        path = f"original_combat.json/skills/{identity}/presentation_skill"
        presentation = number(row.get("presentation_skill"), original_count - 1, path)
        if not presentation or row["operation"] != skills[presentation]["operation"]:
            raise ValueError(f"{path}: expected an existing skill with the same effect")
        names.extend(names[4 * presentation:4 * presentation + 4])


def validate_combat(documents):
    combat = documents["original_combat.json"]
    if combat.get("schema") != 3 or {"weapon_attack_rows", "skill_equipment_rows", "accessory_element_resistance"} & combat.keys():
        raise ValueError("original_combat.json: expected schema 3 with unified equipment definitions")
    for identity, equipment in combat["equipment"].items():
        path = f"original_combat.json/equipment/{identity}"
        for field in ("attack", "defense"):
            number(equipment.get(field), 65535, f"{path}/{field}")
        for field in ("hit_group", "critical_group", "element", "weapon_element", "spell_element", "half_element"):
            number(equipment.get(field), 255, f"{path}/{field}")
        for field, maximum in (("intelligence", 127), ("speed", 255)):
            value = equipment.get(field)
            if type(value) is not int or not -128 <= value <= maximum:
                raise ValueError(f"{path}/{field}: expected integer -128..{maximum}")
    skills = combat["skills"]
    if not skills or len(skills) > 256:
        raise ValueError("original_combat.json/skills: expected 1..256 indexed skills")
    names = documents["original_interface.json"]["battle"]["skill_names"]
    if len(names) != len(skills) * 4:
        raise ValueError("original_interface.json/battle/skill_names: expected four glyphs per skill")
    for identity, definition in enumerate(skills):
        path = f"original_combat.json/skills/{identity}"
        if definition.get("id") != identity:
            raise ValueError(f"{path}/id: must equal its catalog index")
        operation = definition.get("operation")
        if operation not in OPERATIONS:
            raise ValueError(f"{path}/operation: unknown operation {operation!r}")
        number(definition.get("battle_mp_cost"), 65535, path + "/battle_mp_cost")
        if operation != "unavailable" and type(definition.get("all_targets_mask_bit")) is not bool:
            raise ValueError(f"{path}/all_targets_mask_bit: expected boolean")
        if operation == "heal_hp":
            number(definition.get("healing_base_power"), 65535, path + "/healing_base_power")
        if operation == "elemental_damage":
            number(definition.get("offensive_base_power"), 65535, path + "/offensive_base_power")
            number(definition.get("offensive_element"), 5, path + "/offensive_element")
        if operation == "timed_modifier" and definition.get("modifier") not in MODIFIERS:
            raise ValueError(f"{path}/modifier: unknown battle modifier")
        if "presentation_skill" in definition:
            reference = skill_reference(skills, definition["presentation_skill"], path + "/presentation_skill")
            if not reference or "presentation_skill" in skills[reference] or skills[reference]["operation"] != operation:
                raise ValueError(f"{path}/presentation_skill: expected a base skill with the same effect")

    enemies = combat["enemies"]
    decisions = combat["enemy_ai_rows"]
    for group, row in enumerate(decisions):
        if len(row) != 20:
            raise ValueError(f"original_combat.json/enemy_ai_rows/{group}: expected 20 decisions")
        for index, decision in enumerate(row):
            number(decision, 3, f"original_combat.json/enemy_ai_rows/{group}/{index}")
    for identity, enemy in enumerate(enemies, 1):
        path = f"original_combat.json/enemies/{identity}"
        if enemy.get("id") != identity:
            raise ValueError(f"{path}/id: must equal its catalog index")
        for name in ("hp", "max_mp", "attack", "defense", "intelligence", "speed", "gold_reward"):
            number(enemy.get(name), 65535, f"{path}/{name}")
        number(enemy.get("xp_reward"), 0xFFFF_FFFF, path + "/xp_reward")
        number(enemy.get("level"), 99, path + "/level")
        number(enemy.get("type"), 5, path + "/type")
        number(enemy.get("ai_group"), len(decisions) - 1, path + "/ai_group")
        for index, skill in enumerate(enemy["skills"]):
            skill_reference(skills, skill, f"{path}/skills/{index}")
    for formation in combat["formations"]["formations"]:
        path = f"original_combat.json/formations/{formation['kind']}/{formation['choice']}"
        if not 1 <= len(formation["rows"]) <= 4:
            raise ValueError(f"{path}: expected 1..4 enemies")
        for index, row in enumerate(formation["rows"]):
            if len(row) != 3 or not 1 <= (number(row[0], 65535, path) & 32767) <= len(enemies):
                raise ValueError(f"{path}/{index}: unknown enemy reference")
    items = documents["original_inventory.json"]["battle_items"]
    for identity, item in enumerate(items):
        if item and item["operation"] in ("skill", "timed_modifier", "revive_full"):
            path = f"original_inventory.json/battle_items/{identity}/skill"
            if not skill_reference(skills, item.get("skill"), path):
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


def validate_traits(documents):
    doc = documents["battle_traits.json"]
    if doc.get("schema") != 1:
        raise ValueError("battle_traits.json: expected schema 1")
    enemy_count = len(documents["original_combat.json"]["enemies"])
    story_protected = doc.get("story_special_enemies", [])
    if not isinstance(story_protected, list) or any(
        type(identity) is not int or not 1 <= identity <= enemy_count for identity in story_protected
    ) or len(story_protected) != len(set(story_protected)):
        raise ValueError("battle_traits.json/story_special_enemies: expected unique enemy IDs")
    categories = doc.get("enemy_categories", {})
    if "enemy_categories" in doc and (
        "story_special_enemies" in doc or not isinstance(categories, dict)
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
            if "boss_effects" in row:
                raise ValueError(f"{path}: boss effects require grouped effects")
            validate_effect(row, path)
            defined[identity] = (True, None)
            continue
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
                if table == "characters" and isinstance(identity, dict):
                    if identity.keys() != {"id", "min_level"}:
                        raise ValueError(f"{binding}: expected id and min_level")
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
