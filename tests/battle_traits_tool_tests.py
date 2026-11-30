import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from combat_compiler import validate_traits
from battle_trait_design import expected_document, read_json


def document():
    return {
        'schema': 1,
        'traits': [
            {'id': 1, 'effects': [{'event': 'damage_dealt', 'effect': 'damage_percent', 'primary': 20}]},
            {'id': 2, 'effects': [{'event': 'attack_received', 'effect': 'counter_strike', 'probability': 40}]},
        ],
        'characters': {'1': [{'id': 1, 'min_level': 1}, {'id': 2, 'min_level': 18}]},
        'enemies': {'3': [2]},
    }


def validate(data):
    validate_traits({'battle_traits.json': data, 'enemies.json': {'enemies': [{}] * 138}})


class BattleTraitDocumentTests(unittest.TestCase):
    def test_production_data_matches_the_versioned_design(self):
        root = Path(__file__).resolve().parents[1]
        data = read_json(root / "editable_assets/documents/json/battle_traits.json")
        validate(data)
        self.assertEqual(data, expected_document(root))
        self.assertEqual(len(data["traits"]), 16 + 35)
        self.assertEqual(len(data["enemy_categories"]), 138)
        self.assertEqual(data["enemies"]["138"], [122, 124, 132])
        special = {identity for identity, category in data["enemy_categories"].items()
                   if category == "story_special"}
        self.assertEqual(special, {"28", "29", "30", "129", "130"})
        self.assertFalse(special.intersection(data["enemies"]))

    def test_enemy_category_overrides_are_validated_at_binding(self):
        data = document()
        data["enemy_categories"] = {str(identity): "normal" for identity in range(1, 139)}
        data["enemy_categories"].update({"3": "boss", "28": "story_special"})
        data["traits"].append({"id": 3, "effects": [], "boss_effects": [
            {"event": "opening_atb", "effect": "initial_atb", "primary": 8},
        ]})
        data["enemies"] = {"3": [3]}
        validate(data)
        for category in ("normal", "story_special", "unknown"):
            with self.subTest(category=category):
                data["enemy_categories"]["3"] = category
                with self.assertRaises(ValueError):
                    validate(data)

    def test_valid_document_passes(self):
        validate(document())

    def test_enemy_accepts_three_traits(self):
        data = document()
        data['traits'].append(dict(data['traits'][0], id=3))
        data['enemies'] = {'138': [1, 2, 3]}
        validate(data)

    def test_character_requires_unlock_level_object(self):
        data = document()
        data['characters']['1'] = [{'id': 1, 'min_level': 1}, {'id': 2, 'min_level': 18}]
        validate(data)
        data['characters']['1'] = [1, {'id': 2, 'min_level': 18}]
        with self.assertRaises(ValueError):
            validate(data)

    def test_grouped_effects(self):
        effects = [
            {'event': 'attack_missed', 'effect': 'hit_reroll', 'max_uses': 1},
            {'event': 'attack_resolving', 'effect': 'critical_chance_points', 'primary': 35, 'cooldown_steps': 5},
        ]
        data = document()
        data['traits'][0] = {'id': 1, 'effects': effects}
        validate(data)
        for invalid in ([], [effects[0], effects[0]], [{'effect': 'hit_reroll', 'event': 'heal_cast'}]):
            with self.subTest(effects=invalid), self.assertRaises(ValueError):
                data['traits'][0]['effects'] = invalid
                validate(data)
        data['traits'][0].update(effects=effects, probability=50)
        with self.assertRaises(ValueError):
            validate(data)

    def test_rejects_duplicate_trait_binding(self):
        data = document()
        data['characters']['1'] = [{'id': 1, 'min_level': 1}, {'id': 1, 'min_level': 18}]
        with self.assertRaises(ValueError):
            validate(data)

    def test_damage_stage_contract(self):
        data = document()
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'physical_defense', 'effect': 'physical_defense_percent', 'primary': 60},
            {'event': 'damage_taken', 'effect': 'owner_high_hp_damage', 'damage_filter': 'physical_or_tactic',
             'primary': -45, 'secondary': 50},
            {'event': 'damage_dealt', 'effect': 'elemental_damage', 'primary': 10, 'secondary': 15},
        ]}
        validate(data)
        effect = data['traits'][0]['effects'][1]
        for name, value in (('event', 'damage_dealt'), ('damage_filter', 'spells'), ('primary', -101), ('secondary', 101)):
            original = effect[name]
            with self.subTest(field=name), self.assertRaises(ValueError):
                effect[name] = value
                validate(data)
            effect[name] = original

    def test_derived_attack_target_and_power(self):
        data = document()
        effect = data['traits'][0]['effects'][0]
        effect.update(event='attack_landed', effect='combo_strike', primary=60, replace_defeated_target=True)
        validate(data)
        effect['primary'] = 101
        with self.assertRaises(ValueError):
            validate(data)
        effect.update(event='attack_received', effect='counter_strike', primary=60)
        with self.assertRaises(ValueError):
            validate(data)
        del effect['replace_defeated_target']
        validate(data)

    def test_first_lethal_protection_requires_one_use(self):
        data = document()
        effect = data['traits'][0]['effects'][0]
        effect.update(event='lethal_damage', effect='survive_lethal_damage', primary=1, max_uses=1)
        validate(data)
        for bad in (0, 2):
            with self.subTest(max_uses=bad), self.assertRaises(ValueError):
                effect['max_uses'] = bad
                validate(data)

    def test_splash_and_conditional_guard_parameters(self):
        data = document()
        effect = data['traits'][0]['effects'][0]
        effect.update(event='attack_landed', effect='splash_attack', primary=50, secondary=2)
        validate(data)
        effect['secondary'] = 0
        with self.assertRaises(ValueError):
            validate(data)
        effect.update(event='attack_resolving', effect='guard_substitute', primary=30, secondary=40,
                      probability=0, low_hp_guard_probability=75)
        validate(data)
        effect['low_hp_guard_probability'] = 101
        with self.assertRaises(ValueError):
            validate(data)

    def test_rending_attack_and_legacy_format_rejection(self):
        data = document()
        data['enemy_categories'] = {str(identity): 'normal' for identity in range(1, 139)}
        for identity in (28, 29, 30, 129, 130):
            data['enemy_categories'][str(identity)] = 'story_special'
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'primary_attack_settled', 'effect': 'remaining_hp_damage', 'primary': 3, 'secondary': 2},
            {'event': 'primary_attack_settled', 'effect': 'execute_low_hp_target', 'primary': 10, 'secondary': 8},
        ]}
        validate(data)
        legacy = document()
        legacy['story_special_enemies'] = [28, 29, 30, 129, 130]
        with self.assertRaises(ValueError):
            validate(legacy)
        top_level = document()
        top_level['traits'][0] = {'id': 1, 'event': 'damage_dealt', 'effect': 'damage_percent', 'primary': 20}
        with self.assertRaises(ValueError):
            validate(top_level)

    def test_defense_reaction_and_repeat_tactic_effects(self):
        data = document()
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'primary_attack_settled', 'effect': 'defense_attack_bonus', 'primary': 25},
            {'event': 'direct_damage_received', 'effect': 'defense_reflection', 'primary': 60},
        ]}
        data['traits'][1]['effects'][0].update(event='offensive_tactic_landed', effect='repeat_offensive_tactic', primary=50)
        validate(data)
        data['traits'][1]['effects'][0]['primary'] = 0
        with self.assertRaises(ValueError):
            validate(data)

    def test_healing_wound_and_tactic_cost_contract(self):
        data = document()
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'heal_cast', 'effect': 'ally_health_recovery', 'primary': 30, 'secondary': 50},
            {'event': 'heal_cast', 'effect': 'tactic_health_recovery', 'primary': 20},
            {'event': 'tactic_cost', 'effect': 'tactic_mp_reduction', 'primary': 30},
        ]}
        data['traits'][1]['effects'][0].update(event='attack_landed', effect='wound', primary=35)
        validate(data)
        for key, value in (('probability', 20), ('max_uses', 1), ('owner_hp_below_percent', 50)):
            data['traits'][0]['effects'][2][key] = value
            with self.subTest(field=key), self.assertRaises(ValueError):
                validate(data)
            del data['traits'][0]['effects'][2][key]

    def test_team_damage_and_attack_item_contract(self):
        data = document()
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'ally_active_attack', 'effect': 'team_active_damage', 'primary': 18},
            {'event': 'effective_ally_treatment', 'effect': 'heal_attack_boost', 'primary': 30, 'secondary': 2},
        ]}
        data['traits'][1]['effects'][0].update(event='attack_item_power', effect='item_attack_power', primary=30, secondary=100)
        validate(data)
        data['traits'][0]['effects'][1]['secondary'] = 0
        with self.assertRaises(ValueError):
            validate(data)

    def test_attack_memory_and_tactic_mark_contract(self):
        data = document()
        data['traits'][0]['effects'][0].update(event='action_memory', effect='exchange_attack_element', primary=25, secondary=25)
        data['traits'][1]['effects'][0].update(event='offensive_action_hit', effect='weaken_next_tactic', primary=20)
        validate(data)
        data['traits'][0]['effects'][0]['probability'] = 10
        with self.assertRaises(ValueError):
            validate(data)

    def test_atb_status_and_targeting_contract(self):
        data = document()
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'opening_atb', 'effect': 'initial_atb', 'primary': 8},
            {'event': 'attack_landed', 'effect': 'drain_atb', 'primary': 6, 'probability': 25},
            {'event': 'enemy_down', 'effect': 'refund_kill_atb', 'primary': 10},
            {'event': 'action_end', 'effect': 'cleanse_on_action_end', 'probability': 40},
            {'event': 'ailment_duration', 'effect': 'shorten_ailment', 'primary': 50},
            {'event': 'action_end', 'effect': 'regenerate_on_action_end', 'primary': 1},
            {'event': 'attack_landed', 'effect': 'poison_on_hit', 'probability': 20},
            {'event': 'attack_landed', 'effect': 'drain_special_gauge', 'primary': 6, 'probability': 30},
            {'event': 'enemy_attack_target', 'effect': 'prefer_low_hp_target', 'primary': 50, 'probability': 40},
        ]}
        validate(data)
        data['traits'][0]['effects'][0]['primary'] = 34
        with self.assertRaises(ValueError):
            validate(data)

    def test_normal_hit_trait_seal_contract(self):
        data = document()
        data['traits'][0]['effects'][0].update(event='normal_attack_hit', effect='seal_combat_traits', primary=3, probability=40)
        validate(data)
        for key,value in (('event','attack_landed'),('primary',0)):
            previous=data['traits'][0]['effects'][0][key]
            data['traits'][0]['effects'][0][key]=value
            with self.subTest(field=key), self.assertRaises(ValueError):
                validate(data)
            data['traits'][0]['effects'][0][key]=previous

    def test_accuracy_and_pierce_effects(self):
        for effect, event, first, second in (
            ('hit_reroll', 'attack_missed', 0, 0),
            ('critical_chance_points', 'attack_resolving', 35, 0),
            ('critical_damage_percent', 'attack_resolving', 15, 0),
            ('capped_defense_pierce', 'attack_resolving', 15, 10),
            ('critical_defense_pierce', 'attack_resolving', 35, 55),
        ):
            with self.subTest(effect=effect):
                data = document()
                data['traits'][0]['effects'][0].update(effect=effect, event=event, primary=first, secondary=second)
                validate(data)
                data['traits'][0]['effects'][0]['event'] = 'heal_cast'
                with self.assertRaises(ValueError):
                    validate(data)
        data = document()
        data['traits'][0]['effects'][0].update(effect='critical_defense_pierce', event='attack_resolving', primary=55, secondary=35)
        with self.assertRaises(ValueError):
            validate(data)

    def test_rejects_invalid_character_unlock(self):
        slots = [{'id': 2}, {'id': 3, 'min_level': 18}, {'id': True, 'min_level': 18}]
        slots.extend({'id': 2, 'min_level': level}
                     for level in (0, -1, True, '18', 18.5, 1 << 64))
        for slot in slots:
            with self.subTest(slot=slot), self.assertRaises(ValueError):
                data = document()
                data['characters']['1'] = [slot]
                validate(data)
        data = document()
        data['enemies']['3'] = [{'id': 2, 'min_level': 18}]
        with self.assertRaises(ValueError):
            validate(data)

    def test_rejects_schema_effect_and_event_mismatch(self):
        cases = []
        base = document()
        base['schema'] = 2
        cases.append(base)
        for field, value in (
            ('effect', 'unknown_effect'),
            ('event', 'battle_end'),
            ('event', 'attack_received'),
        ):
            broken = document()
            broken['traits'][0]['effects'][0][field] = value
            cases.append(broken)
        for broken in cases:
            with self.assertRaises(ValueError):
                validate(broken)

    def test_rejects_invalid_limits_and_parameters(self):
        for field, value in (('id', 0), ('id', 65536)):
            broken = document()
            broken['traits'][0][field] = value
            with self.assertRaises(ValueError, msg=f'{field}={value}'):
                validate(broken)
        for field, value in (
            ('probability', 0), ('probability', 101),
            ('max_uses', 256), ('cooldown_steps', 65536),
            ('owner_hp_below_percent', 101), ('primary', -65536), ('priority', -129),
        ):
            broken = document()
            broken['traits'][0]['effects'][0][field] = value
            with self.assertRaises(ValueError, msg=f'{field}={value}'):
                validate(broken)

    def test_rejects_duplicate_ids_and_bad_bindings(self):
        duplicate = document()
        duplicate['traits'][1]['id'] = 1
        with self.assertRaises(ValueError):
            validate(duplicate)
        for table, value in (
            ('characters', [3]), ('characters', []), ('characters', [1, 2, 3]),
            ('enemies', '2'), ('enemies', [1, 2, 1, 2]),
        ):
            broken = document()
            broken[table] = {'1': value}
            with self.assertRaises(ValueError, msg=f'{table}={value!r}'):
                validate(broken)

    def test_rejects_unknown_enemy_binding(self):
        documents = {
            'battle_traits.json': document(),
            'enemies.json': {'enemies': [{}, {}, {}]},
        }
        documents['battle_traits.json']['enemies'] = {'4': [2]}
        with self.assertRaises(ValueError):
            validate_traits(documents)


if __name__ == '__main__':
    unittest.main()
