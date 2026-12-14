"""Static cross-layer contracts reject cells and identities the runtime cannot load."""
import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from resource_build import validate_content_contracts
from combat_compiler import compile_skills, validate_enemies, validate_rules, validate_status_frame_references


class ContentContractTests(unittest.TestCase):
    def documents(self):
        return {
            'sfx.json': {'schema': 1, 'signals': ['progress'], 'sounds': [
                {'id': 0, 'signal': 'progress', 'usage': 'fixture', 'file': 'assets/sfx/progress.wav'}]},
            'assets/audio/manifest.json': {'tracks': [{'command': 2}]},
            'progress_flags.json': {'schema': 1, 'flags': ['夹具·门']},
            'map_progress.json': {'schema': 3, 'maps': {
                '0': [{'when': True, 'cell': 11, 'passage': 'open'}]}},
            'map_triggers.json': {'schema': 2, 'scenes': {
                '0000_0000': {'11': {'on': 'step', 'target': '门'}}}},
            'buildings.json': {'instances': [], 'prototypes': []},
            'inventory.json': {'treasures': {'objects': [
                {'map': 0, 'cell': 11, 'reward': {'kind': 'item', 'id': 1}}]}},
            'items.json': {'items': [{'id': 1}]},
            'skills.json': {'skills': [{'id': 1}]},
            'npc_scenes.json': {'schema': 3, 'maps': {'0': {'actors': [
                {'facing': 'north', 'position': [0, 0]}]}}},
            'events.json': {'nodes': {}, 'map_music': {}},
            'battle_art.json': {'backgrounds': {'0': {'palette': [0] * 16}}},
            'encounters.json': {'schema': 2, 'encounters': [{'id': 0, 'music': 2, 'formations': [
                {'members': [{'enemy': 1, 'x': -4, 'y': 8}]}]}], 'map_encounters': {'0': 0}},
            'enemies.json': {'enemies': [{'id': 1}]},
        }

    def validate(self, documents):
        validate_content_contracts(documents, {}, {'0000_0000': (4, 3)})

    def test_current_shapes_pass(self):
        self.validate(self.documents())

    def test_numbered_encounter_requires_its_explicit_background(self):
        documents = self.documents()
        encounters = documents['encounters.json']
        encounters['encounters'][0]['id'] = 256
        encounters['map_encounters']['0'] = 256
        backgrounds = documents['battle_art.json']['backgrounds']
        backgrounds['256'] = backgrounds.pop('0')
        self.validate(documents)
        backgrounds['0'] = backgrounds.pop('256')
        with self.assertRaisesRegex(ValueError, '/256: missing battle background'):
            self.validate(documents)
        documents['battle_art.json']['backgrounds'] = [{'palette': [0] * 16}]
        with self.assertRaisesRegex(ValueError, 'expected encounter ID keys'):
            self.validate(documents)

    def test_recovery_divisor_accepts_full_range_and_rejects_overflow(self):
        root = Path(__file__).resolve().parents[1]
        source = json.loads((root / 'editable_assets/combat/rules.json').read_text(encoding='utf-8'))
        validate_rules(source)
        band = source['recovery']['level_bands'][0]
        for divisor in (255, 256, 65535):
            with self.subTest(divisor=divisor):
                band['divisor'] = divisor
                validate_rules(source)
        for divisor in (0, 65536, True):
            with self.subTest(divisor=divisor):
                band['divisor'] = divisor
                with self.assertRaisesRegex(ValueError, r'/recovery/level_bands/0/divisor'):
                    validate_rules(source)

    def test_positive_cast_weight_and_mp_require_a_skill_list(self):
        root = Path(__file__).resolve().parents[1]
        enemies = json.loads((root / 'editable_assets/enemies/enemies.json').read_text(encoding='utf-8'))
        enemy = enemies['enemies'][59]
        self.assertEqual(enemy['id'], 60)
        self.assertEqual((enemy['ai']['cast'], enemy['mp'], enemy['skills']), (25, 0, []))
        enemy = {**enemy, 'id': 1, 'speed': 1, 'traits': []}
        del enemy['speed_tier']
        documents = {'enemies.json': {'schema': 1, 'enemies': [enemy]},
                     'skills.json': {'skills': [{'id': 1}]}}
        validate_enemies(documents, {})
        enemy['mp'] = 1
        with self.assertRaisesRegex(ValueError, r'/skills: .*positive cast weight with positive MP'):
            validate_enemies(documents, {})
        enemy['skills'] = [1]
        validate_enemies(documents, {})
        enemy['skills'] = []
        enemy['ai'] = {'attack': 100, 'wait': 0, 'escape': 0, 'cast': 0}
        validate_enemies(documents, {})

    def test_enemy_effect_rules_require_independent_limits_and_explicit_bands(self):
        root = Path(__file__).resolve().parents[1]
        rules = json.loads((root / 'editable_assets/combat/rules.json').read_text(encoding='utf-8'))
        self.assertEqual(rules['enemy_effect_limits'], {
            'drain_hp': 999, 'drain_mp': 999, 'assassinate': 999, 'assassinate_item': 999})
        rules['enemy_effect_limits'].update(drain_hp=None, drain_mp=10_000, assassinate=0)
        validate_rules(rules)
        for limit in (-1, True, 1 << 64):
            rules['enemy_effect_limits']['assassinate_item'] = limit
            with self.subTest(limit=limit), self.assertRaisesRegex(ValueError, 'enemy_effect_limits/assassinate_item'):
                validate_rules(rules)
        rules['enemy_effect_limits']['assassinate_item'] = 999
        rules['effect_chance']['levels_per_band'] = 0
        with self.assertRaisesRegex(ValueError, 'effect_chance/levels_per_band'):
            validate_rules(rules)

        enemy = json.loads((root / 'editable_assets/enemies/enemies.json').read_text(encoding='utf-8'))['enemies'][0]
        enemy['speed'] = enemy.pop('speed_tier')
        enemy.update(effect_band=14, effect_immunities=['drain_mp', 'assassinate_item'])
        documents = {'enemies.json': {'schema': 1, 'enemies': [enemy]},
                     'skills.json': {'skills': [{'id': 1}]}}
        validate_enemies(documents, {})
        for immunities in (['assassinate', 'assassinate'], ['visible'], False):
            enemy['effect_immunities'] = immunities
            with self.subTest(immunities=immunities), self.assertRaisesRegex(ValueError, 'effect_immunities'):
                validate_enemies(documents, {})
        del enemy['effect_immunities']
        for band in (-1, True, 65_536):
            enemy['effect_band'] = band
            with self.subTest(band=band), self.assertRaisesRegex(ValueError, 'effect_band'):
                validate_enemies(documents, {})
        del enemy['effect_band']
        with self.assertRaisesRegex(ValueError, 'effect_band'):
            validate_enemies(documents, {})

    def test_skill_amounts_poison_and_status_references_have_separate_bounds(self):
        root = Path(__file__).resolve().parents[1] / 'editable_assets'
        authored = json.loads((root / 'skills/skills.json').read_bytes())
        skill = next(row for row in authored['skills'] if row['id'] == 1)
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory)
            (source / 'skills').mkdir()
            path = source / 'skills/skills.json'
            for cost, potency in ((0, 65535), (65536, 65536), (0xFFFF_FFFF, 0xFFFF_FFFF), (1 << 32, 1), (1, 1 << 32)):
                edited = {**skill, 'mp_cost': cost, 'power': potency}
                path.write_text(json.dumps({'schema': 1, 'skills': [edited]}, ensure_ascii=False), encoding='utf-8')
                documents = {'font_glyphs.json': {'glyphs': {}}}
                with self.subTest(cost=cost, potency=potency):
                    if max(cost, potency) > 0xFFFF_FFFF:
                        with self.assertRaisesRegex(ValueError, r'/mp_cost|/power'):
                            compile_skills(source, documents)
                    else:
                        compile_skills(source, documents)
                        compiled = documents['skills.json']['skills'][0]
                        self.assertEqual((compiled['mp_cost'], compiled['power']), (cost, potency))
        rules = json.loads((root / 'combat/rules.json').read_bytes())
        art = json.loads((root / 'documents/json/battle_art.json').read_bytes())
        rules['poison_damage'] = {'minimum': 65536, 'maximum': 0xFFFF_FFFF}
        rules['status_frames']['poison'] = 65536
        validate_rules(rules)
        with self.assertRaisesRegex(ValueError, r'poison: unknown status animation'):
            validate_status_frame_references(rules, art)
        art['presentation']['status_animations'].append({'frames': [[65536, 1]]})
        validate_status_frame_references(rules, art)
        rules['poison_damage']['maximum'] = 1 << 32
        with self.assertRaisesRegex(ValueError, 'poison_damage/maximum'):
            validate_rules(rules)

    def test_scene_cells_must_stay_inside_every_consumer(self):
        documents = self.documents()
        documents['map_progress.json']['maps']['0'][0]['cell'] = 12
        with self.assertRaisesRegex(ValueError, 'map_progress.*outside 12 cells'):
            self.validate(documents)

        documents = self.documents()
        documents['map_triggers.json']['scenes']['0000_0000']['12'] = {'on': 'step', 'target': '门'}
        with self.assertRaisesRegex(ValueError, 'map_triggers.*outside 12 cells'):
            self.validate(documents)

        documents = self.documents()
        documents['buildings.json']['instances'] = [{
            'id': '门', 'map': 0, 'visuals': [0],
            'parts': [{'name': 'door', 'cells': [[4, 0]]}]}]
        with self.assertRaisesRegex(ValueError, 'buildings.*outside 4x3'):
            self.validate(documents)

        documents = self.documents()
        documents['inventory.json']['treasures']['objects'][0]['cell'] = 12
        with self.assertRaisesRegex(ValueError, 'inventory.*outside 12 cells'):
            self.validate(documents)

    def test_battle_and_story_identities_must_be_known(self):
        documents = self.documents()
        documents['events.json']['nodes']['提示'] = {'op': 'sound', 'value': 10}
        with self.assertRaisesRegex(ValueError, 'unknown sound signal 10'):
            self.validate(documents)

        documents = self.documents()
        documents['buildings.json']['prototypes'] = [{
            'id': '门', 'parts': [{'name': 'door', 'sound_open': 'missing'}]}]
        with self.assertRaisesRegex(ValueError, 'unknown sound signal'):
            self.validate(documents)

        documents = self.documents()
        documents['events.json']['nodes']['战斗'] = {'op': 'music', 'value': 9}
        with self.assertRaisesRegex(ValueError, 'unknown music ID 9'):
            self.validate(documents)

        documents = self.documents()
        documents['encounters.json']['encounters'][0]['formations'][0]['members'][0]['enemy'] = 9
        with self.assertRaisesRegex(ValueError, 'unknown enemy ID 9'):
            self.validate(documents)

        documents = self.documents()
        documents['encounters.json']['map_encounters']['0'] = 9
        with self.assertRaisesRegex(ValueError, 'invalid encounter kind 9'):
            self.validate(documents)

    def test_coordinates_and_npc_pose_are_bounded(self):
        documents = self.documents()
        documents['encounters.json']['encounters'][0]['formations'][0]['members'][0]['x'] = 513
        with self.assertRaisesRegex(ValueError, 'invalid member coordinate'):
            self.validate(documents)

        documents = self.documents()
        documents['npc_scenes.json']['maps']['0']['actors'][0]['facing'] = 'up'
        with self.assertRaisesRegex(ValueError, 'invalid facing up'):
            self.validate(documents)

        documents = self.documents()
        documents['npc_scenes.json']['maps']['0']['actors'][0]['frame'] = 4
        with self.assertRaisesRegex(ValueError, 'invalid frame 4'):
            self.validate(documents)

        documents = self.documents()
        documents['buildings.json']['instances'] = [{
            'id': '门', 'map': 0, 'visuals': [0],
            'parts': [{'name': 'door', 'cells': [], 'visual': {'sound_open_id': 1}}]}]
        with self.assertRaisesRegex(ValueError, 'unknown building sound id 1'):
            self.validate(documents)

        documents = self.documents()
        documents['inventory.json']['treasures']['objects'][0]['reward']['id'] = 9
        with self.assertRaisesRegex(ValueError, 'unknown item 9'):
            self.validate(documents)


if __name__ == '__main__':
    unittest.main()
