import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from combat_compiler import (OPERATIONS, compile_skills, validate_character_traits, validate_enemies, validate_encounters,
                             validate_rules, validate_traits, validate_combat)
from event_resources import validate_resources
from battle_trait_design import expected_document, read_json

ROOT = Path(__file__).resolve().parents[1]


def traits():
    return {
        'schema': 2,
        'traits': [
            {'id': 1, 'effects': [{'event': 'damage_dealt', 'effect': 'damage_percent', 'primary': 20}]},
            {'id': 2, 'effects': [{'event': 'attack_received', 'effect': 'counter_strike', 'probability': 40}]},
        ],
    }


def enemy(identity, **extra):
    return {'id': identity, 'effect_band': 0, 'category': 'normal', 'level': 1, 'hp': 10, 'mp': 0, 'attack': 10, 'defense': 0,
            'magic_defense': 0, 'intelligence': 0, 'speed': 60, 'element': 'wind', 'hit_rate': 100, 'critical_rate': 0,
            'ai': {'attack': 100, 'wait': 0, 'escape': 0, 'cast': 0}, 'skills': [], 'gold_reward': 0,
            'xp_reward': 0, **extra}


def documents(count=3):
    return {
        'battle_traits.json': traits(),
        'skills.json': {'schema': 1, 'skills': [{'id': 1, 'operation': 'heal_hp'}]},
        'items.json': {'schema': 1, 'items': [{'id': 177}, {'id': 2}]},
        'enemies.json': {'schema': 1, 'enemies': [enemy(identity) for identity in range(1, count + 1)]},
    }


def validate(data):
    docs = documents()
    docs['battle_traits.json'] = data
    validate_traits(docs)
    validate_enemies(docs, validate_traits(docs))


def production():
    import json
    names = ('battle_traits.json', 'skills.json', 'items.json', 'enemies.json', 'encounters.json',
             'combat_rules.json', 'ngplus.json', 'battle_art.json')
    docs = {}
    for name in names:
        path = ROOT / 'build/windows-mingw/resources' / name
        docs[name] = json.loads(path.read_text(encoding='utf-8'))
    return docs


class BattleTraitDocumentTests(unittest.TestCase):
    def test_production_data_matches_the_versioned_design(self):
        expected = expected_document(ROOT)
        data = read_json(ROOT / "editable_assets/documents/json/battle_traits.json")
        base_traits = [row for row in data['traits'] if row['id'] <= 135]
        named_boss_traits = [row for row in data['traits'] if row['id'] >= 136]
        self.assertEqual(data['schema'], 2)
        self.assertEqual(base_traits, expected['traits'])
        self.assertEqual(len(named_boss_traits), 22)
        self.assertEqual([row['id'] for row in named_boss_traits], list(range(136, 158)))
        self.assertEqual(len(data["traits"]), 18 + 35 + 22)
        characters = {row['id']: row for row in read_json(ROOT / 'editable_assets/characters/packages.json')['packages']}
        for owner, bindings in expected['characters'].items():
            source = read_json(ROOT / 'editable_assets' / characters[owner]['definition'])
            self.assertEqual([{k: v for k, v in row.items() if k != 'performance'} for row in source['traits']], bindings)
        enemies = read_json(ROOT / "editable_assets/enemies/enemies.json")['enemies']
        self.assertEqual({str(row['id']) for row in enemies}, set(expected['enemies']))
        valid_ids = {row['id'] for row in data['traits']}
        for row in enemies:
            design = expected['enemies'][str(row['id'])]
            self.assertEqual(row['category'], design['category'])
            traits = row.get('traits', [])
            self.assertTrue(all(tid in valid_ids for tid in traits))
            if not any(tid >= 136 for tid in traits):
                self.assertEqual(traits, design['traits'])
        special = {str(row['id']) for row in enemies if row['category'] == 'story_special'}
        self.assertEqual(special, {"28", "29", "30", "129", "130"})
        self.assertEqual(enemies[-1]['id'], 142)
        self.assertEqual(enemies[-1]['traits'], [140])
        self.assertFalse(special & {str(row['id']) for row in enemies if row.get('traits')})

    def test_enemy_category_decides_which_effects_a_trait_needs(self):
        docs = documents()
        docs['battle_traits.json']['traits'].append(
            {'id': 3, 'effects': [], 'boss_effects': [{'event': 'opening_atb', 'effect': 'initial_atb', 'primary': 8}]})
        docs['enemies.json']['enemies'][2].update(category='boss', traits=[3])
        validate_enemies(docs, validate_traits(docs))
        for category, accepted in (('boss', True), ('normal', False), ('story_special', False), ('unknown', False)):
            with self.subTest(category=category):
                docs['enemies.json']['enemies'][2]['category'] = category
                defined = validate_traits(docs)
                if accepted:
                    validate_enemies(docs, defined)
                else:
                    with self.assertRaises(ValueError):
                        validate_enemies(docs, defined)
        docs['enemies.json']['enemies'][2].update(category='story_special', traits=[])
        validate_enemies(docs, validate_traits(docs))

    def test_valid_document_passes(self):
        docs = documents()
        docs['enemies.json']['enemies'][2]['traits'] = [2]
        validate_enemies(docs, validate_traits(docs))

    def test_enemy_accepts_up_to_three_distinct_traits(self):
        docs = documents()
        docs['battle_traits.json']['traits'].append(dict(docs['battle_traits.json']['traits'][0], id=3))
        docs['enemies.json']['enemies'][2]['traits'] = [1, 2, 3]
        validate_enemies(docs, validate_traits(docs))
        for bound in ([1, 2, 3, 1], [1, 1], [1, 4], [1, True], 'traits'):
            with self.subTest(traits=bound), self.assertRaises(ValueError):
                docs['enemies.json']['enemies'][2]['traits'] = bound
                validate_enemies(docs, validate_traits(docs))

    def test_character_binding_needs_a_positive_unlock_level(self):
        defined = {1: (True, None), 2: (True, None), 3: (True, False)}
        self.assertEqual(validate_character_traits([{'id': 1, 'min_level': 1}, {'id': 2, 'min_level': 18}], defined, 'c'),
                         [{'id': 1, 'min_level': 1}, {'id': 2, 'min_level': 18}])
        for bound in ([1], [{'id': 2}, {'id': 3, 'min_level': 18}], [{'id': True, 'min_level': 18}], [1, 2, 3],
                      [{'id': 1, 'min_level': 1}, {'id': 1, 'min_level': 18}], [{'id': 1, 'min_level': 1}, {'id': 3}]):
            with self.subTest(bindings=bound), self.assertRaises(ValueError):
                validate_character_traits(bound, defined, 'c')
        slots = [{'id': 2, 'min_level': level} for level in (0, -1, True, '18', 18.5, 1 << 64)]
        for slot in slots:
            with self.subTest(slot=slot), self.assertRaises(ValueError):
                validate_character_traits([slot], defined, 'c')

    def test_grouped_effects(self):
        effects = [
            {'event': 'attack_missed', 'effect': 'hit_reroll', 'max_uses': 1},
            {'event': 'attack_resolving', 'effect': 'critical_chance_points', 'primary': 35, 'cooldown_steps': 5},
        ]
        data = traits()
        data['traits'][0] = {'id': 1, 'effects': effects}
        validate(data)
        for invalid in ([], [effects[0], effects[0]], [{'effect': 'hit_reroll', 'event': 'heal_cast'}]):
            with self.subTest(effects=invalid), self.assertRaises(ValueError):
                data['traits'][0]['effects'] = invalid
                validate(data)
        data['traits'][0].update(effects=effects, probability=50)
        with self.assertRaises(ValueError):
            validate(data)

    def test_damage_stage_contract(self):
        data = traits()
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
        data = traits()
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
        data = traits()
        effect = data['traits'][0]['effects'][0]
        effect.update(event='lethal_damage', effect='survive_lethal_damage',
                      primary=1, max_uses=1)
        validate(data)
        for bad in (0, 2):
            with self.subTest(max_uses=bad), self.assertRaises(ValueError):
                effect['max_uses'] = bad
                validate(data)

    def test_splash_and_conditional_guard_parameters(self):
        data = traits()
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

    def test_rending_attack_and_legacy_formats_are_rejected(self):
        data = traits()
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'primary_attack_settled', 'effect': 'intimidate_detonate', 'primary': 9, 'secondary': 300},
            {'event': 'primary_attack_settled', 'effect': 'execute_threshold', 'primary': 15, 'secondary': 5,
             'boss_strength_multiplier': 4},
        ]}
        validate(data)
        data['traits'][1] = {'id': 2, 'effects': [
            {'event': 'attack_resolving', 'effect': 'sharp_arrow_crit_bonus', 'primary': 10, 'secondary': 3},
            {'event': 'attack_landed', 'effect': 'gain_sharp_arrow', 'primary': 1, 'secondary': 2},
            {'event': 'attack_resolving', 'effect': 'charged_sniper_shot', 'primary': 80, 'secondary': 20},
            {'event': 'attack_landed', 'effect': 'charged_sniper_drain_atb', 'primary': 8},
            {'event': 'battle_start', 'effect': 'apply_intimidate', 'primary': 1, 'secondary': 3},
            {'event': 'normal_attack_hit', 'effect': 'apply_intimidate', 'primary': 1, 'secondary': 3},
            {'event': 'damage_dealt', 'effect': 'intimidate_damage', 'primary': 10, 'damage_filter': 'physical'},
        ]}
        validate(data)
        for legacy in ({**data, 'story_special_enemies': [28]}, {**data, 'enemy_categories': {}}, {**data, 'characters': {}},
                       {**data, 'enemies': {}}, {**data, 'schema': 1}):
            with self.subTest(legacy=sorted(legacy)), self.assertRaises(ValueError):
                validate_traits({'battle_traits.json': legacy})
        top_level = traits()
        top_level['traits'][0] = {'id': 1, 'event': 'damage_dealt', 'effect': 'damage_percent', 'primary': 20}
        with self.assertRaises(ValueError):
            validate(top_level)

    def test_defense_reaction_and_repeat_tactic_effects(self):
        data = traits()
        data['traits'][0] = {'id': 1, 'effects': [
            {'event': 'attack_resolving', 'effect': 'defense_to_attack_percent', 'primary': 35},
            {'event': 'direct_damage_received', 'effect': 'counter_strike', 'primary': 80},
        ]}
        data['traits'][1]['effects'][0].update(event='offensive_tactic_landed', effect='repeat_offensive_tactic', primary=50)
        validate(data)
        data['traits'][1]['effects'][0]['primary'] = 0
        with self.assertRaises(ValueError):
            validate(data)

    def test_healing_wound_and_tactic_cost_contract(self):
        data = traits()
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
        data = traits()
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
        data = traits()
        data['traits'][0]['effects'][0].update(event='action_memory', effect='exchange_attack_element', primary=25, secondary=25)
        data['traits'][1]['effects'][0].update(event='offensive_action_hit', effect='weaken_next_tactic', primary=20)
        validate(data)
        data['traits'][0]['effects'][0]['probability'] = 10
        with self.assertRaises(ValueError):
            validate(data)

    def test_atb_status_and_targeting_contract(self):
        data = traits()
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
        data = traits()
        data['traits'][0]['effects'][0].update(event='normal_attack_hit', effect='seal_combat_traits', primary=3, probability=40)
        validate(data)
        for key, value in (('event', 'attack_landed'), ('primary', 0)):
            previous = data['traits'][0]['effects'][0][key]
            data['traits'][0]['effects'][0][key] = value
            with self.subTest(field=key), self.assertRaises(ValueError):
                validate(data)
            data['traits'][0]['effects'][0][key] = previous

    def test_accuracy_and_pierce_effects(self):
        for effect, event, first, second in (
            ('hit_reroll', 'attack_missed', 0, 0),
            ('critical_chance_points', 'attack_resolving', 35, 0),
            ('critical_damage_percent', 'attack_resolving', 15, 0),
            ('capped_defense_pierce', 'attack_resolving', 15, 10),
            ('critical_defense_pierce', 'attack_resolving', 35, 55),
        ):
            with self.subTest(effect=effect):
                data = traits()
                data['traits'][0]['effects'][0].update(effect=effect, event=event, primary=first, secondary=second)
                validate(data)
                data['traits'][0]['effects'][0]['event'] = 'heal_cast'
                with self.assertRaises(ValueError):
                    validate(data)
        data = traits()
        data['traits'][0]['effects'][0].update(effect='critical_defense_pierce', event='attack_resolving', primary=55, secondary=35)
        with self.assertRaises(ValueError):
            validate(data)

    def test_rejects_schema_effect_and_event_mismatch(self):
        cases = []
        base = traits()
        base['schema'] = 1
        cases.append(base)
        for field, value in (
            ('effect', 'unknown_effect'),
            ('event', 'battle_end'),
            ('event', 'attack_received'),
        ):
            broken = traits()
            broken['traits'][0]['effects'][0][field] = value
            cases.append(broken)
        for broken in cases:
            with self.assertRaises(ValueError):
                validate(broken)

    def test_rejects_invalid_limits_and_parameters(self):
        for field, value in (('id', 0), ('id', 65536)):
            broken = traits()
            broken['traits'][0][field] = value
            with self.assertRaises(ValueError, msg=f'{field}={value}'):
                validate(broken)
        for field, value in (
            ('probability', 0), ('probability', 101),
            ('max_uses', 1 << 32), ('cooldown_steps', 1 << 32),
            ('owner_hp_below_percent', 101), ('primary', -101), ('priority', -(1 << 31) - 1),
            ('priority', 1 << 31), ('max_uses', True), ('cooldown_steps', -1),
        ):
            broken = traits()
            broken['traits'][0]['effects'][0][field] = value
            with self.assertRaises(ValueError, msg=f'{field}={value}'):
                validate(broken)

    def test_trait_boundaries_follow_parameter_semantics(self):
        data = traits()
        effect = data['traits'][0]['effects'][0]
        for uses, cooldown, priority in ((255, 65535, -128), (256, 65536, -129),
                                         (0xFFFF_FFFF, 0xFFFF_FFFF, 0x7FFF_FFFF)):
            effect.update(max_uses=uses, cooldown_steps=cooldown, priority=priority)
            validate(data)
        effect.update(event='lethal_damage', effect='survive_lethal_damage',
                      primary=(1 << 63) - 1, max_uses=1)
        validate(data)
        for amount in (0, 1 << 63):
            effect['primary'] = amount
            with self.subTest(amount=amount), self.assertRaises(ValueError):
                validate(data)
        effect.update(event='primary_attack_settled', effect='intimidate_detonate', primary=100, secondary=1000)
        validate(data)
        effect.update(event='effective_ally_treatment', effect='heal_attack_boost', secondary=0xFFFF_FFFF)
        validate(data)
        effect['secondary'] += 1
        with self.assertRaises(ValueError):
            validate(data)
        defined = validate_traits({'battle_traits.json': traits()})
        self.assertEqual(validate_character_traits([{'id': 1, 'min_level': (1 << 64) - 1}], defined, 'c')[0]['min_level'],
                         (1 << 64) - 1)
        with self.assertRaises(ValueError):
            validate_character_traits([{'id': 1, 'min_level': 1 << 64}], defined, 'c')

    def test_rejects_duplicate_ids(self):
        duplicate = traits()
        duplicate['traits'][1]['id'] = 1
        with self.assertRaises(ValueError):
            validate(duplicate)

    def test_enemy_identity_is_explicit_and_unique(self):
        docs = documents()
        rows = docs['enemies.json']['enemies']
        rows[0]['id'] = 256
        rows.reverse()
        defined = validate_traits(docs)
        self.assertEqual(set(validate_enemies(docs, defined)), {2, 3, 256})
        rows[0]['id'] = 256
        with self.assertRaisesRegex(ValueError, 'duplicate ID 256'):
            validate_enemies(docs, defined)
        del rows[0]['id']
        with self.assertRaisesRegex(ValueError, '/id:'):
            validate_enemies(docs, defined)


class EnemyRowTests(unittest.TestCase):
    def test_hard_hp_percent_is_boss_only_and_bounded(self):
        docs = documents(1)
        row = docs['enemies.json']['enemies'][0]
        row.update(category='boss', hard_hp_percent=200)
        validate_enemies(docs, validate_traits(docs))
        for value in (0, 10001, True, '200'):
            row['hard_hp_percent'] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                validate_enemies(docs, validate_traits(docs))
        row['hard_hp_percent'] = 200
        row['category'] = 'normal'
        with self.assertRaisesRegex(ValueError, 'only bosses'):
            validate_enemies(docs, validate_traits(docs))

    def test_drops_and_first_win_rewards(self):
        docs = documents(1)
        row = docs['enemies.json']['enemies'][0]
        items = {item['id'] for item in docs['items.json']['items']}
        validate_enemies(docs, validate_traits(docs), items)
        self.assertIsNone(row.get('drops'))
        row.update(drops=[{'item': 177, 'quantity': 1, 'chance': 10000}], first_win={'item': 2, 'quantity': 1})
        validate_enemies(docs, validate_traits(docs), items)
        for field, value in (
            ('drops', []), ('drops', [{'item': 0, 'quantity': 1, 'chance': 100}]),
            ('drops', [{'item': 65535, 'quantity': 1, 'chance': 100}]), ('drops', [{'item': 177, 'quantity': 0, 'chance': 100}]),
            ('drops', [{'item': 177, 'quantity': 100, 'chance': 100}]), ('drops', [{'item': 177, 'quantity': 1, 'chance': 0}]),
            ('drops', [{'item': 177, 'quantity': 1, 'chance': 1.5}]),
            ('drops', [{'item': 177, 'quantity': 1, 'chance': 6000}, {'item': 2, 'quantity': 1, 'chance': 5000}]),
            ('first_win', {'item': 0, 'quantity': 1}), ('first_win', {'item': 2, 'quantity': 0}),
            ('first_win', {'item': 2}), ('first_win', {'item': 2, 'quantity': 1, 'chance': 1}),
        ):
            previous = row.get(field)
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                row[field] = value
                validate_enemies(docs, validate_traits(docs), items)
            if previous is None:
                del row[field]
            else:
                row[field] = previous
        for field in ('ai_group', 'max_mp', 'element_matchup', 'rom_offset'):
            with self.subTest(field=field), self.assertRaises(ValueError):
                row[field] = 0
                validate_enemies(docs, validate_traits(docs))
            del row[field]

    def test_category_and_weights(self):
        docs = documents(1)
        row = docs['enemies.json']['enemies'][0]
        for field, value in (('category', 'BOSS'), ('element', 'water'), ('ai', {'attack': 90, 'wait': 0, 'escape': 0, 'cast': 0}),
                             ('ai', {'attack': 90, 'wait': 0, 'escape': 0}), ('hit_rate', 101), ('level', 1 << 32)):
            previous = row[field]
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                row[field] = value
                validate_enemies(docs, validate_traits(docs))
            row[field] = previous


class EncounterTests(unittest.TestCase):
    def test_members_carry_only_identity_and_position(self):
        docs = documents(1)
        docs['encounters.json'] = {'schema': 2, 'map_encounters': {'256': 0}, 'encounters': [
            {'id': 0, 'music': 6, 'can_escape': True, 'allow_defeat': False, 'choice_count': 1, 'formations': [
                {'choice': 0, 'members': [{'enemy': 1, 'x': 16, 'y': 32}]}]},
            {'id': 1, 'music': 6, 'can_escape': True, 'allow_defeat': False, 'enabled': False,
             'choice_count': 0, 'formations': []},
        ]}
        docs['battle_art.json'] = {'enemies': {'1': {'width': 32, 'height': 32}}}
        validate_encounters(docs, {1})
        for field, value in (('kind', 0), ('load_art', True), ('rom_offset', 1)):
            member = docs['encounters.json']['encounters'][0]['formations'][0]['members'][0]
            with self.subTest(field=field), self.assertRaises(ValueError):
                member[field] = value
                validate_encounters(docs, {1})
            del member[field]
        docs['encounters.json']['encounters'][0].pop('music')
        with self.assertRaises(ValueError):
            validate_encounters(docs, {1})
        docs['encounters.json']['encounters'][0]['music'] = 6
        docs['encounters.json']['map_encounters']['7'] = 2
        with self.assertRaises(ValueError):
            validate_encounters(docs, {1})

    def test_disabled_encounter_is_distinct_from_missing_choices(self):
        docs = documents(1)
        disabled = {'id': 29, 'music': 6, 'can_escape': False, 'allow_defeat': False,
                    'choice_count': 0, 'enabled': False, 'formations': []}
        docs['encounters.json'] = {'schema': 2, 'map_encounters': {}, 'encounters': [disabled]}
        docs['battle_art.json'] = {'enemies': {'1': {'width': 32, 'height': 32}}}
        validate_encounters(docs, {1})
        docs['encounters.json']['map_encounters']['256'] = 29
        with self.assertRaisesRegex(ValueError, 'map_encounters'):
            validate_encounters(docs, {1})
        docs['encounters.json']['map_encounters'].clear()
        with self.assertRaisesRegex(ValueError, 'Disabled battle encounter: blocked'):
            validate_resources({'battles': {'blocked': {'kind': 29}}}, docs)
        disabled['choice_count'] = 8
        with self.assertRaisesRegex(ValueError, 'disabled encounter'):
            validate_encounters(docs, {1})
        disabled['enabled'] = True
        with self.assertRaisesRegex(ValueError, 'choices do not match choice_count'):
            validate_encounters(docs, {1})
        disabled['choice_count'] = 2
        member = {'enemy': 1, 'x': 16, 'y': 32}
        disabled['formations'] = [{'choice': 0, 'members': [member]}, {'choice': 0, 'members': [member]}]
        with self.assertRaisesRegex(ValueError, 'duplicate choice'):
            validate_encounters(docs, {1})

    def test_unexpressible_skills_fail_at_the_authored_field(self):
        skills = json.loads((ROOT / 'editable_assets/skills/skills.json').read_bytes())['skills']
        by_id = {entry['id']: entry for entry in skills}
        cases = ((14, 'all_targets', True), (15, 'all_targets', True), (16, 'duration', 4),
                 (33, 'status', 'poison'), (33, 'effects', ['elemental_damage', 'status_poison']),
                 (33, 'operation', ['elemental_damage', 'status_poison']),
                 (33, 'target_count', 2), (33, 'target_power', [1, 2]))
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'skills').mkdir()
            for identity, field, value in cases:
                with self.subTest(identity=identity, field=field):
                    edited = {**by_id[identity], field: value}
                    (root / 'skills/skills.json').write_text(
                        json.dumps({'schema': 1, 'skills': [edited]}), encoding='utf-8')
                    with self.assertRaisesRegex(ValueError, rf'skills/skills.json/{identity}.*{field}'):
                        compile_skills(root, {'font_glyphs.json': {'glyphs': {}}})


class RuleTableTests(unittest.TestCase):
    def test_production_rules_validate(self):
        validate_rules(production()['combat_rules.json'])

    def test_atb_curve_and_bands_stay_in_range(self):
        rules = production()['combat_rules.json']
        atb = rules['atb']
        validate_rules(rules)
        atb['base_rate'] = 0
        with self.assertRaisesRegex(ValueError, 'base_rate'):
            validate_rules(rules)
        atb['base_rate'] = 0.048
        atb['haste_rate_percent'] = 0
        with self.assertRaisesRegex(ValueError, 'haste_rate_percent'):
            validate_rules(rules)
        atb['haste_rate_percent'] = 150
        atb['enemy_action_reset']['bands'][0]['low_restart_bound'] = 40
        with self.assertRaises(ValueError):
            validate_rules(rules)
        atb['enemy_action_reset']['bands'][0]['low_restart_bound'] = 30
        atb['enemy_action_reset']['bands'][0]['high_restart_bound'] = 29
        with self.assertRaisesRegex(ValueError, 'high_restart_bound'):
            validate_rules(rules)
        rules = production()['combat_rules.json']
        rules['accuracy']['level_bands'][0]['party_hit_percent'] = 101
        with self.assertRaises(ValueError):
            validate_rules(rules)
        rules = production()['combat_rules.json']
        rules['recovery']['level_bands'][4]['divisor'] = 0
        with self.assertRaises(ValueError):
            validate_rules(rules)

    def test_element_matchup_lists_pairs_once(self):
        rules = production()['combat_rules.json']
        matchup = rules['element_matchup']
        validate_rules(rules)
        matchup['weak'].append(dict(matchup['resisted'][0]))
        with self.assertRaisesRegex(ValueError, 'already'):
            validate_rules(rules)
        matchup['weak'].pop()
        for broken in ({'attacker': 'water', 'defender': 'ice'}, {'attacker': 'ice'}, ['ice', 'earth'], 'ice'):
            matchup['weak'].append(broken)
            with self.subTest(broken=broken), self.assertRaises(ValueError):
                validate_rules(rules)
            matchup['weak'].pop()
        matchup['physical_defense_change_percent'] = 101
        with self.assertRaises(ValueError):
            validate_rules(rules)


class SkillRowTests(unittest.TestCase):
    def test_operations_use_names(self):
        docs = production()
        validate_combat(docs)
        skills = {row['id']: row for row in docs['skills.json']['skills']}
        self.assertEqual(skills[6]['cured_status'], 'sleep')
        self.assertEqual(skills[10]['cured_status'], 'silence')
        self.assertEqual(skills[29]['operation'], 'inspect_enemy')
        self.assertNotIn(4, {row.get('cured_status') for row in skills.values()})
        # What a skill row may hold is decided when the source table is compiled.
        source = ROOT / 'editable_assets'
        raw = json.loads((source / 'skills/skills.json').read_text(encoding='utf-8'))
        font = json.loads((ROOT / 'build/windows-mingw/resources/font_glyphs.json').read_text(encoding='utf-8'))
        for identity, field, value in ((6, 'cured_status', 0), (6, 'cured_status', 'dead'), (29, 'operation', 'source_no_effect'),
                                       (1, 'element', 'fire'), (2, 'power', None)):
            edited = copy.deepcopy(raw)
            row = next(row for row in edited['skills'] if row['id'] == identity)
            with self.subTest(id=identity, field=field, value=value), \
                    self.assertRaisesRegex(ValueError, f'skills/skills.json/{identity}'):
                if value is None:
                    del row[field]
                else:
                    row[field] = value
                with tempfile.TemporaryDirectory() as folder:
                    (Path(folder) / 'skills').mkdir()
                    (Path(folder) / 'skills/skills.json').write_text(json.dumps(edited, ensure_ascii=False), encoding='utf-8')
                    compile_skills(Path(folder), {'font_glyphs.json': copy.deepcopy(font)})


if __name__ == '__main__':
    unittest.main()
