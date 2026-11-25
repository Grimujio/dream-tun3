import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from combat_compiler import validate_traits


def document():
    return {
        'schema': 1,
        'traits': [
            {'id': 1, 'event': 'action_start', 'effect': 'final_damage_percent', 'primary': 20},
            {'id': 2, 'event': 'attack_received', 'effect': 'counter_strike', 'probability': 40},
        ],
        'characters': {'1': [1, 2]},
        'enemies': {'3': [2]},
    }


def validate(data):
    validate_traits({'battle_traits.json': data, 'original_combat.json': {'enemies': [{}] * 138}})


class BattleTraitDocumentTests(unittest.TestCase):
    def test_valid_document_passes(self):
        validate(document())

    def test_enemy_accepts_three_traits(self):
        data = document()
        data['traits'].append(dict(data['traits'][0], id=3))
        data['enemies'] = {'138': [1, 2, 3]}
        validate(data)

    def test_character_accepts_unlock_level_and_legacy_slot(self):
        data = document()
        data['characters']['1'] = [1, {'id': 2, 'min_level': 18}]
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
            ('event', 'attack_received'),  # final damage cannot trigger on a hit received
        ):
            broken = document()
            broken['traits'][0][field] = value
            cases.append(broken)
        for broken in cases:
            with self.assertRaises(ValueError):
                validate(broken)

    def test_rejects_invalid_limits_and_parameters(self):
        for field, value in (
            ('id', 0), ('id', 65536), ('probability', 0), ('probability', 101),
            ('max_uses', 256), ('cooldown_steps', 65536),
            ('owner_hp_below_percent', 101), ('primary', -65536), ('priority', -129),
        ):
            broken = document()
            broken['traits'][0][field] = value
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
            'original_combat.json': {'enemies': [{}, {}, {}]},
        }
        documents['battle_traits.json']['enemies'] = {'4': [2]}
        with self.assertRaises(ValueError):
            validate_traits(documents)


if __name__ == '__main__':
    unittest.main()
