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
    "attack_received", "heal_cast", "action_end", "enemy_down",
}
TRAIT_EFFECTS = {
    "attack_power_percent", "defense_pierce_percent", "final_damage_percent",
    "element_enchant", "lifesteal_percent", "reflect_percent",
    "recovery_percent", "free_strike", "counter_strike", "combo_strike",
    "guard_substitute", "kill_hurry",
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
}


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


def validate_traits(documents):
    doc = documents["battle_traits.json"]
    if doc.get("schema") != 1:
        raise ValueError("battle_traits.json: expected schema 1")
    defined = set()
    for row in doc["traits"]:
        path = f"battle_traits.json/traits/{row.get('id')}"
        identity = row.get("id")
        if type(identity) is not int or not 1 <= identity <= 65535 or identity in defined:
            raise ValueError(f"{path}: expected a unique trait id 1..65535")
        defined.add(identity)
        effect = row.get("effect")
        if effect not in TRAIT_EFFECTS:
            raise ValueError(f"{path}/effect: unknown battle trait effect {effect!r}")
        event = row.get("event")
        if event not in TRAIT_EVENTS:
            raise ValueError(f"{path}/event: unknown battle trait event {event!r}")
        if event not in TRAIT_EFFECT_EVENTS[effect]:
            raise ValueError(f"{path}: effect {effect!r} cannot trigger on {event!r}")
        for name, maximum in (("owner_hp_below_percent", 100), ("probability", 100)):
            number(row.get(name, 100), maximum, f"{path}/{name}")
        if row.get("probability", 100) < 1:
            raise ValueError(f"{path}/probability: expected 1..100")
        for name in ("primary", "secondary"):
            value = row.get(name, 0)
            if type(value) is not int or not -65535 <= value <= 65535:
                raise ValueError(f"{path}/{name}: expected integer -65535..65535")
        number(row.get("max_uses", 0), 255, path + "/max_uses")
        number(row.get("cooldown_steps", 0), 65535, path + "/cooldown_steps")
        value = row.get("priority", 0)
        if type(value) is not int or not -128 <= value <= 127:
            raise ValueError(f"{path}/priority: expected integer -128..127")
        for name in ("name", "description"):
            if name in row and not isinstance(row[name], str):
                raise ValueError(f"{path}/{name}: expected a string")

    def bindings(table, capacity):
        enemy_count = len(documents["original_combat.json"]["enemies"])
        for owner, ids in doc[table].items():
            path = f"battle_traits.json/{table}/{owner}"
            if not owner.isdigit() or int(owner) < 1:
                raise ValueError(f"{path}: expected a positive numeric owner id")
            if table == "enemies" and int(owner) > enemy_count:
                raise ValueError(f"{path}: unknown enemy id")
            if not isinstance(ids, list) or not 1 <= len(ids) <= capacity:
                raise ValueError(f"{path}: expected 1..{capacity} trait ids")
            for index, identity in enumerate(ids):
                slot = f"{path}/{index}"
                if table == "characters" and isinstance(identity, dict):
                    if identity.keys() != {"id", "min_level"}:
                        raise ValueError(f"{slot}: expected id and min_level")
                    if not number(identity["min_level"], (1 << 64) - 1, f"{slot}/min_level"):
                        raise ValueError(f"{slot}/min_level: expected a positive level")
                    identity = identity["id"]
                if type(identity) is not int or identity not in defined:
                    raise ValueError(f"{path}/{index}: unknown battle trait {identity!r}")

    bindings("characters", 2)
    bindings("enemies", 3)
