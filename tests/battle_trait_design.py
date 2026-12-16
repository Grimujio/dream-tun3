"""Translate the versioned design tables into the shape of the production domain tables."""

import csv
import hashlib
import json
from pathlib import Path


PLAYER_EFFECTS = {
    "章武": (
        ("ally_active_attack", "team_active_damage", "team_active_damage_bonus_pct"),
        ("effective_ally_treatment", "heal_attack_boost", "heal_trigger_bonus_pct", "heal_trigger_attack_count"),
    ),
    "仁德": (("heal_cast", "ally_health_recovery", "heal_bonus_pct", "heal_bonus_pct_if_target_hp_lte50"),),
    "青龙": (
        ("attack_landed", "splash_attack", "splash_damage_pct", "splash_targets_max"),
        ("damage_dealt", "lone_opponent_damage", "single_enemy_bonus_pct", None, {"damage_filter": "physical"}),
    ),
    "武圣": (("attack_landed", "combo_strike", "followup_attack_power_pct", None,
             {"probability": "followup_chance_pct", "replace_defeated_target": True}),),
    "大喝": (
        ("battle_start", "apply_intimidate", "intimidate_apply_stacks", "intimidate_max_stacks"),
        ("normal_attack_hit", "apply_intimidate", "intimidate_apply_stacks", "intimidate_max_stacks"),
        ("damage_dealt", "intimidate_damage", "intimidate_physical_bonus_per_stack_pct",
         "intimidate_defense_pierce_per_stack_pct", {"damage_filter": "physical"}),
    ),
    "宕渠": (
        ("primary_attack_settled", "intimidate_detonate", "detonate_pct_of_target_current_hp",
         "detonate_cap_strength_pct"),
        ("primary_attack_settled", "execute_threshold", "execute_normal_max_hp_pct", "execute_boss_max_hp_pct",
         {"boss_strength_multiplier": "execute_boss_strength_multiplier"}),
        ("enemy_down", "refund_kill_atb", "kill_atb_refund"),
        ("enemy_down", "apply_intimidate", "kill_spread_stacks", "intimidate_max_stacks"),
    ),
    "龙胆": (
        ("damage_taken", "damage_percent", "-direct_damage_reduction_pct", None, {"damage_filter": "any_direct"}),
        ("attack_resolving", "defense_to_attack_percent", "defense_to_attack_pct"),
        ("direct_damage_received", "counter_strike", "counter_attack_power_pct"),
    ),
    "忠勇": (("attack_resolving", "guard_substitute", "ally_low_hp_threshold_pct", "self_hp_gt_pct",
             {"probability": "intercept_chance_pct",
              "low_hp_guard_probability": "intercept_chance_if_ally_low_hp_pct",
              "guard_single_tactic": True,
              "guard_atb_reward": "guard_survive_atb_reward",
              "guard_attack_boost": "guard_survive_next_attack_bonus_pct"}),),
    "神机": (
        ("damage_dealt", "damage_percent", "attack_spell_damage_bonus_pct", None, {"damage_filter": "tactic"}),
        ("attack_item_power", "item_attack_power", "battle_item_effect_bonus_pct", "attack_item_add_total_intelligence_pct"),
        ("heal_cast", "item_recovery", "battle_item_effect_bonus_pct"),
    ),
    "看破": (("offensive_action_hit", "weaken_next_tactic", "target_next_action_attack_spell_reduction_pct",
              "marked_target_damage_taken_bonus_pct"),),
    "烈弓": (
        ("attack_resolving", "critical_chance_points", "critical_chance_bonus_percentage_points"),
        ("attack_resolving", "sharp_arrow_crit_bonus", "sharp_arrow_crit_per_stack_pct", "sharp_arrow_max_stacks"),
        ("attack_landed", "gain_sharp_arrow", "sharp_arrow_gain_normal", "sharp_arrow_gain_crit"),
    ),
    "定军": (
        ("attack_resolving", "critical_defense_pierce", "physical_defense_ignore_pct",
         "critical_physical_defense_ignore_pct"),
        ("attack_resolving", "charged_sniper_shot", "charged_sniper_defense_ignore_pct",
         "charged_sniper_crit_damage_bonus_pct"),
        ("attack_landed", "charged_sniper_drain_atb", "charged_sniper_drain_atb_points"),
    ),
    "奔袭": (
        ("battle_start", "free_strike"),
        ("attack_resolving", "speed_to_attack_percent", "speed_to_attack_pct"),
        ("damage_dealt", "target_atb_scaled_damage", "max_normal_attack_bonus_pct", None,
         {"damage_filter": "physical"}),
    ),
    "铁骑": (
        ("normal_attack_hit", "seal_combat_traits", "duration_ally_active_actions", None,
         {"probability": "proc_chance_pct"}),
        ("attack_resolving", "speed_to_attack_percent", "sealed_target_speed_to_attack_pct", 1),
        ("damage_dealt", "sealed_target_damage", "sealed_target_physical_bonus_pct", None,
         {"damage_filter": "physical"}),
    ),
    "文武": (("action_memory", "exchange_attack_element", "element_spell_to_next_basic_extra_pct",
             "basic_to_next_element_spell_extra_pct"),),
    "志继": (("damage_dealt", "elemental_damage", "element_spell_and_wenwu_extra_damage_bonus_pct",
             "element_weakness_extra_bonus_pct"),),
    "狂骨": (
        ("damage_dealt", "missing_hp_damage", "missing_hp_scale_pct", "missing_hp_damage_cap_pct",
         {"damage_filter": "physical_or_tactic"}),
        ("action_end", "action_chain_recovery", "recovery_pct_of_total_direct_damage",
         "mp_recovery_pct_when_hp_full", {"resource_mode": "resource_mode"}),
    ),
    "奇谋": (("action_end", "qimou_follow_up", "hp_cost_pct", "hp_cost_to_power_pct",
             {"probability": "followup_chance_pct", "free_cost_hp_percent": "free_cost_hp_threshold_pct",
              "replace_defeated_target": True}),),
}

ENEMY_EFFECTS = {
    "E01": (("damage_dealt", "owner_hp_at_most_damage", "{category}_physical_bonus_pct", "hp_threshold_pct",
             {"damage_filter": "physical"}),),
    "E02": (("attack_landed", "combo_strike", "followup_power_pct", None, {"probability": "{category}_proc_pct"}),),
    "E03": (("attack_resolving", "capped_defense_pierce", "{category}_defense_ignore_pct",
             "{category}_attack_power_cap_pct"),),
    "E04": (("attack_landed", "drain_atb", "{category}_atb_reduce", None, {"probability": "{category}_proc_pct"}),),
    "E05": (("damage_dealt", "target_low_hp_damage", "{category}_damage_bonus_pct", "target_hp_threshold_pct"),),
    "E06": (("attack_landed", "splash_attack", "{category}_splash_pct", "splash_targets"),),
    "E07": (("opening_atb", "initial_atb", "{category}_initial_atb_bonus"),),
    "E08": (("attack_missed", "hit_reroll", None, None, {"probability": "{category}_miss_reroll_chance_pct"}),),
    "E09": (("attack_resolving", "critical_damage_percent", "{category}_critical_bonus_pct"),),
    "E10": (("enemy_down", "refund_kill_atb", "{category}_kill_atb_refund"),),
    "E11": (("damage_taken", "damage_percent", "-{category}_physical_damage_reduction_pct", None,
             {"damage_filter": "physical"}),),
    "E12": (("damage_taken", "damage_percent", "-{category}_spell_damage_reduction_pct", None,
             {"damage_filter": "tactic"}),),
    "E13": (("attack_landed", "lifesteal_percent", "{category}_basic_attack_lifesteal_pct"),),
    "E14": (("attack_received", "reflect_percent", "{category}_reflect_actual_physical_damage_pct",
             "{category}_attacker_maxhp_cap_pct"),),
    "E15": (("attack_received", "counter_strike", "counter_power_pct", None, {"probability": "proc_pct"}),),
    "E16": (("lethal_damage", "survive_lethal_damage", "first_lethal_hit_preserve_hp", None, {"max_uses": 1}),),
    "E17": (("action_end", "cleanse_on_action_end", None, None,
             {"probability": "{category}_end_action_cleanse_chance_pct"}),),
    "E18": (("ailment_duration", "shorten_ailment", "{category}_abnormal_duration_reduction_pct"),),
    "E19": (("action_end", "regenerate_on_action_end", "{category}_end_action_regen_maxhp_pct"),),
    "E20": (("damage_taken", "formation_damage", "{category}_per_other_alive_enemy_damage_reduction_pct",
             "{category}_damage_reduction_cap_pct", {"damage_filter": "any_direct"}),),
    "E21": (("attack_landed", "poison_on_hit", None, None, {"probability": "{category}_poison_proc_pct"}),),
    "E22": (("damage_dealt", "target_ailment_damage", "{category}_damage_bonus_vs_abnormal_pct"),),
    "E23": (("damage_dealt", "damage_percent", "{category}_attack_spell_bonus_pct", None, {"damage_filter": "tactic"}),),
    "E24": (("offensive_tactic_landed", "repeat_offensive_tactic", "followup_spell_power_pct", None,
             {"probability": "{category}_followup_spell_chance_pct"}),),
    "E25": (("tactic_cost", "tactic_mp_reduction", "{category}_spell_mp_cost_reduction_pct"),),
    "E26": (("attack_landed", "wound", "{category}_next_heal_reduction_pct", None,
             {"probability": "{category}_wound_proc_pct"}),),
    "E27": (("attack_landed", "drain_special_gauge", "{category}_gauge_reduce", None,
             {"probability": "{category}_special_gauge_reduce_proc_pct"}),),
    "E28": (("heal_cast", "tactic_health_recovery", "{category}_heal_spell_bonus_pct"),),
    "E29": (("physical_defense", "physical_defense_percent", "{category}_physical_defense_stat_bonus_pct"),),
    "E30": (
        ("damage_dealt", "owner_low_hp_damage", "-damage_reduction_pct", "hp_threshold_pct"),
        ("damage_taken", "owner_low_hp_damage", "-incoming_damage_reduction_pct", "hp_threshold_pct"),
    ),
    "E31": (("enemy_attack_target", "prefer_low_hp_target", "target_hp_threshold_pct", None,
             {"probability": "{category}_low_hp_target_priority_chance_pct"}),),
    "E32": (("damage_taken", "damage_percent", "-boss_physical_and_spell_damage_reduction_pct", None,
             {"damage_filter": "physical_or_tactic"}),),
    "E33": (("damage_taken", "formation_damage", "per_other_alive_enemy_damage_reduction_pct", "damage_reduction_cap_pct"),),
    "E34": (("damage_taken", "damage_percent", "-first_valid_hit_damage_reduction_pct", None,
             {"damage_filter": "physical_or_tactic", "max_uses": 1}),),
    "E35": (("damage_taken", "owner_high_hp_damage", "-{category}_physical_and_spell_damage_reduction_pct",
             "self_hp_threshold_pct", {"damage_filter": "physical_or_tactic"}),),
}


def effects(specs, parameters, category=""):
    def value(field):
        if not isinstance(field, str):
            return field
        if field.startswith("-"):
            return -parameters[field[1:].format(category=category)]
        return parameters[field.format(category=category)]

    result = []
    for event, kind, *arguments in specs:
        row = {"event": event, "effect": kind}
        fields = dict(zip(("primary", "secondary"), arguments[:2]))
        if len(arguments) == 3:
            fields.update(arguments[2])
        for field, parameter in fields.items():
            if parameter is not None:
                row[field] = parameter if field == "damage_filter" else value(parameter)
        result.append(row)
    return result


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def expected_document(root):
    """The design expressed where production keeps it: trait definitions, character bindings, enemy rows."""
    fixtures = root / "tests/fixtures/battle_traits"
    assets = root / "editable_assets"
    manifest = read_json(fixtures / "sources.json")

    def read_table(name):
        path = fixtures / name
        if hashlib.sha256(path.read_bytes()).hexdigest() != manifest[name]["sha256"]:
            raise ValueError(f"Design fixture digest changed: {name}")
        with path.open(encoding="utf-8-sig", newline="") as stream:
            return list(csv.DictReader(stream))

    character_ids = {
        read_json(assets / package["definition"])["name"]: package["id"]
        for package in read_json(assets / "characters/packages.json")["packages"]
    }
    character_ids["诸葛亮"] = character_ids["孔明"]
    document = {"traits": [], "characters": {}, "enemies": {}}
    for row in read_table("player_traits_16.csv"):
        owner = character_ids[row["武将"]]
        trait_id = (owner - 1) * 2 + int(row["特性槽位"])
        name = row["特性名称"]
        document["traits"].append({
            "id": trait_id, "name": name, "description": row["效果说明"],
            "effects": effects(PLAYER_EFFECTS[name], json.loads(row["参数JSON"])),
        })
        document["characters"].setdefault(owner, []).append(
            {"id": trait_id, "min_level": int(row["解锁等级"])})
    document["traits"].sort(key=lambda trait: trait["id"])

    enemy_traits = {}
    for row in read_table("enemy_traits_35.csv"):
        design_id = row["特性ID"]
        parameters = json.loads(row["参数JSON"])
        definition = {"id": 100 + int(design_id[1:]), "name": row["特性名称"],
                      "description": f'普通怪物：{row["普通怪物效果"]}。BOSS：{row["BOSS效果"]}。'}
        for category, field in (("normal", "effects"), ("boss", "boss_effects")):
            definition[field] = (
                effects(ENEMY_EFFECTS[design_id], parameters, category)
                if parameters.get(f"{category}_allocated", True) else []
            )
        document["traits"].append(definition)
        enemy_traits[design_id] = definition

    categories = {"普通怪物": "normal", "BOSS": "boss", "剧情特殊": "story_special"}
    stats = {"等级": "level", "HP": "hp", "MP": "mp", "攻击": "attack", "防御": "defense",
             "智力": "intelligence", "速度": "speed_tier"}
    source_enemies = {str(enemy["id"]): enemy for enemy in read_json(assets / "enemies/enemies.json")["enemies"]}
    for row in read_table("enemy_assignments_142.csv"):
        identity = row["EnemyID"]
        enemy = source_enemies.pop(identity)
        if any(int(row[column]) != enemy[field] for column, field in stats.items()):
            raise ValueError(f"Enemy combat statistics disagree with the design for ID {identity}")
        bound = []
        for index in range(1, 4):
            design_id = row[f"特性{index}_ID"]
            if design_id:
                definition = enemy_traits[design_id]
                if definition["name"] != row[f"特性{index}名称"]:
                    raise ValueError(f"Enemy trait name disagrees with {design_id} for enemy {identity}")
                bound.append(definition["id"])
        if len(bound) != int(row["特性数量"]):
            raise ValueError(f"Enemy trait count disagrees with enemy {identity}")
        document["enemies"][identity] = {"category": categories[row["敌人类别"]], "traits": bound}
    if source_enemies:
        raise ValueError("Design assignment table does not cover all enemies")
    return document


if __name__ == "__main__":
    print(json.dumps(expected_document(Path(__file__).resolve().parents[1]), ensure_ascii=False, indent=2))
