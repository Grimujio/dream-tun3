"""Contract tests for tools/building_compiler.py negative validation boundaries."""
import copy
import json
import sys
import tempfile
import unittest
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

from building_compiler import compile_buildings_static, finalize_buildings
from editable_assets import SceneAsset


def _make_minimal_env(tmp_dir, instances_override=None, prototypes_override=None, visuals_override=None):
    src = Path(tmp_dir)
    (src / 'buildings').mkdir(parents=True, exist_ok=True)
    prototypes = prototypes_override or {
        'test.gate': {
            'size': [3, 3],
            'collision': [[1, 1, 'conditional']],
            'anchors': {'front': [32, 64, 0]},
            'npc_slots': {
                'normal_guard': {'offset': [0, 2], 'facing': 'south', 'embedded': False},
                'embedded_guard': {'offset': [1, 1], 'facing': 'south', 'embedded': True},
            },
            'parts': [{
                'name': 'main_gate',
                'kind': 'gate',
                'default_state': 'closed',
                'cells': [[1, 1]],
                'closed_passage': 'conditional',
                'open_passage': 'open',
                'transition_ticks': 12,
                'trigger': {'on': 'step', 'when_state': 'open'},
            }],
        }
    }
    visuals = visuals_override or {
        'test.gate': {
            'parts': {
                'main_gate': {
                    'render_mode': 'scenery_frame',
                    'frame': 58,
                    'offset': [32, 32],
                    'visible_when': 'closed',
                }
            }
        }
    }
    instances = instances_override if instances_override is not None else [{
        'id': 'gate.one',
        'prototype': 'test.gate',
        'map': '测试/汜水关',
        'origin': [0, 0],
        'part_overrides': {'main_gate': {'target': 'ev/pass'}},
        'npcs': [],
    }]
    (src / 'buildings/prototypes.json').write_text(
        json.dumps({'schema': 1, 'prototypes': prototypes}), encoding='utf-8')
    (src / 'buildings/visuals.json').write_text(
        json.dumps({'schema': 1, 'visuals': visuals}), encoding='utf-8')
    (src / 'buildings/instances.json').write_text(
        json.dumps({'schema': 1, 'instances': instances}), encoding='utf-8')
    (src / 'scenes').mkdir(parents=True, exist_ok=True)
    (src / 'actors').mkdir(parents=True, exist_ok=True)
    (src / 'actors/08.png').write_bytes(b'')
    (src / 'scenes/maps.json').write_text(json.dumps({
        'schema': 2,
        'maps': {'测试/汜水关': {'id': 28680, 'region': 112}},
        'scenes': {'测试/汜水关/主场景': {'map': '测试/汜水关', 'visual': 0x0700}},
    }, ensure_ascii=False), encoding='utf-8')

    attrs = bytearray([1] * 36)
    scene = SceneAsset(6, 6, (0, 0), (0, 0), 0, 0, [0] * 64, array('H', [0] * 36), bytes(attrs),
                       1, bytes(64), [(None, 0, False, False, False) for _ in range(16)])
    files = {'assets/scenes/7008_0700/scene': scene}
    npc_scenes = {'schema': 3, 'maps': {'28680': {'actors': []}}}
    documents = {
        'events.json': {'nodes': {'ev/pass': {'op': 'end'}}},
        'map_triggers.json': {'schema': 2, 'scenes': {'7008_0700': {}}},
        'map_progress.json': {'schema': 3, 'maps': {'28680': []}},
        'decorations.json': {'objects': []},
    }
    return src, files, npc_scenes, documents


class BuildingCompilerBoundaryTests(unittest.TestCase):
    def test_valid_instance_and_embedded_slot_pass(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, docs = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one',
                'prototype': 'test.gate',
                'map': '测试/汜水关',
                'origin': [0, 0],
                'part_overrides': {'main_gate': {'target': 'ev/pass'}},
                'npcs': [{
                    'name': 'gate_guard',
                    'slot': 'embedded_guard',
                    'appearance': 'npc/08',
                    'conversation': 'conv_guard',
                    'visible': True,
                    'layout': 'standard',
                }],
            }])
            compiled = compile_buildings_static(src, files, npc_scenes)
            finalize_buildings(src, files, docs, compiled)
            self.assertEqual(docs['buildings.json']['schema'], 1)
            self.assertEqual(len(npc_scenes['maps']['28680']['actors']), 1)

    def test_rejects_out_of_bounds_instance(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.oob', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [5, 5],
            }])
            with self.assertRaisesRegex(ValueError, 'exceeds scene'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_overlapping_instances(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[
                {'id': 'gate.a', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [0, 0]},
                {'id': 'gate.b', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [0, 0]},
            ])
            with self.assertRaisesRegex(ValueError, 'overlaps'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_normal_npc_slot_on_blocked_cell(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [0, 0],
                'npcs': [{
                    'name': 'bad_guard', 'slot': 'normal_guard', 'appearance': 'npc/08',
                    'conversation': 'conv', 'visible': True, 'layout': 'standard',
                }],
            }])
            # Block cell (0,2) where normal_guard stands.
            scene = files['assets/scenes/7008_0700/scene']
            attrs = bytearray(scene.passage)
            attrs[2 * 6 + 0] = 2
            scene.passage = bytes(attrs)
            with self.assertRaisesRegex(ValueError, 'not open'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_roaming_area_covering_blocked_cell(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [0, 0],
                'npcs': [{
                    'name': 'roamer', 'slot': 'normal_guard', 'appearance': 'npc/08', 'heading': 'south',
                    'conversation': 'conv', 'visible': True, 'layout': 'standard',
                    'roaming': {'area': [0, 32, 32, 64]},  # covers (1,1) which has collision 80
                }],
            }])
            with self.assertRaisesRegex(ValueError, 'roaming box'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_native_trigger_and_progress_conflicts(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, docs = _make_minimal_env(tmp)
            compiled = compile_buildings_static(src, files, npc_scenes)
            docs['map_triggers.json']['scenes']['7008_0700']['7'] = {'on': 'step', 'target': 'ev/pass'}
            with self.assertRaisesRegex(ValueError, 'native map_trigger'):
                finalize_buildings(src, files, docs, compiled)

            docs['map_triggers.json']['scenes']['7008_0700'].clear()
            docs['map_progress.json']['maps']['28680'].append(
                {'when': True, 'cell': 7, 'passage': 'open'})
            with self.assertRaisesRegex(ValueError, 'legacy map_progress'):
                finalize_buildings(src, files, docs, compiled)

    def test_presentation_only_part_coexists_with_native_trigger(self):
        with tempfile.TemporaryDirectory() as tmp:
            prototypes = {
                'presentation.overlay': {
                    'size': [1, 1], 'collision': [], 'anchors': {}, 'npc_slots': {},
                    'parts': [{
                        'name': 'overlay', 'kind': 'door', 'default_state': 'closed',
                        'cells': [[0, 0]], 'closed_passage': 'open', 'open_passage': 'open',
                        'transition_ticks': 0,
                    }],
                },
            }
            visuals = {'presentation.overlay': {'parts': {
                'overlay': {'render_mode': 'overlay', 'overlay': 'door', 'presentation_only': True},
            }}}
            instances = [{'id': 'presentation.overlay', 'prototype': 'presentation.overlay',
                          'map': '测试/汜水关', 'origin': [0, 0]}]
            src, files, npc_scenes, docs = _make_minimal_env(
                tmp, instances_override=instances, prototypes_override=prototypes,
                visuals_override=visuals)
            docs['map_triggers.json']['scenes']['7008_0700']['0'] = {
                'on': 'bump', 'target': 'ev/pass'}
            finalize_buildings(src, files, docs, compile_buildings_static(src, files, npc_scenes))

    def test_replaced_scene_object_has_one_building_owner(self):
        with tempfile.TemporaryDirectory() as tmp:
            prototypes = {
                'presentation.object': {
                    'size': [1, 1], 'collision': [], 'anchors': {}, 'npc_slots': {},
                    'parts': [{
                        'name': 'object_58', 'kind': 'gate', 'default_state': 'open',
                        'cells': [[0, 0]], 'closed_passage': 'open', 'open_passage': 'open',
                        'transition_ticks': 0,
                    }],
                },
            }
            visuals = {'presentation.object': {'parts': {
                'object_58': {'render_mode': 'scenery_frame', 'frame': 58, 'offset': [0, 0],
                              'visible_when': 'open', 'presentation_only': True,
                              'replaces_object': 'object-58'},
            }}}
            instances = [{'id': 'presentation.object', 'prototype': 'presentation.object',
                          'map': '测试/汜水关', 'origin': [0, 0]}]
            src, files, npc_scenes, docs = _make_minimal_env(
                tmp, instances_override=instances, prototypes_override=prototypes,
                visuals_override=visuals)
            docs['decorations.json']['objects'] = [
                {'name': 'object-58', 'map': 28680, 'x': 0, 'y': 0, 'frame': 58}]
            finalize_buildings(src, files, docs, compile_buildings_static(src, files, npc_scenes))
            self.assertEqual(
                docs['buildings.json']['instances'][0]['parts'][0]['visual']['replaces_object'], 'object-58')

            docs['events.json']['nodes']['ev/legacy'] = {
                'op': 'scene_object', 'object': 'object-58', 'visible': True}
            with self.assertRaisesRegex(ValueError, 'building-managed scene_object'):
                finalize_buildings(src, files, docs, compile_buildings_static(src, files, npc_scenes))

            del docs['events.json']['nodes']['ev/legacy']
            docs['decorations.json']['objects'][0]['name'] = 'other-object'
            with self.assertRaisesRegex(ValueError, 'unknown scene object'):
                finalize_buildings(src, files, docs, compile_buildings_static(src, files, npc_scenes))

    def test_replaced_scene_object_requires_presentation_scenery(self):
        with tempfile.TemporaryDirectory() as tmp:
            visuals = {'test.gate': {'parts': {
                'main_gate': {'render_mode': 'scenery_frame', 'frame': 58, 'offset': [32, 32],
                              'visible_when': 'closed', 'replaces_object': 'object-58'},
            }}}
            src, files, npc_scenes, _ = _make_minimal_env(tmp, visuals_override=visuals)
            with self.assertRaisesRegex(ValueError, 'presentation-only scenery_frame'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_two_npcs_sharing_one_cell(self):
        prototypes = {
            'test.hall': {
                'size': [3, 3],
                'collision': [],
                'anchors': {},
                'npc_slots': {
                    'lord': {'offset': [1, 1], 'facing': 'south', 'embedded': False},
                    'deputy': {'offset': [1, 1], 'facing': 'south', 'embedded': False},
                },
                'parts': [],
            },
        }
        visuals = {'test.hall': {'parts': {}}}
        instances = [{
            'id': 'hall.one', 'prototype': 'test.hall', 'map': '测试/汜水关', 'origin': [0, 0],
            'npcs': [
                {'name': 'lord', 'slot': 'lord', 'appearance': 'npc/08', 'conversation': 'conv',
                 'visible': True, 'layout': 'standard'},
                {'name': 'deputy', 'slot': 'deputy', 'appearance': 'npc/08', 'conversation': 'conv',
                 'visible': False, 'layout': 'standard'},
            ],
        }]
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(
                tmp, instances_override=instances, prototypes_override=prototypes,
                visuals_override=visuals)
            with self.assertRaisesRegex(ValueError, 'already occupied'):
                compile_buildings_static(src, files, npc_scenes)

    def test_allows_shared_slot_visibility_switch(self):
        prototypes = {
            'test.hall': {
                'size': [3, 3],
                'collision': [],
                'anchors': {},
                'npc_slots': {
                    'counter': {'offset': [1, 1], 'facing': 'south', 'embedded': False},
                },
                'parts': [],
            },
        }
        visuals = {'test.hall': {'parts': {}}}
        instances = [{
            'id': 'hall.one', 'prototype': 'test.hall', 'map': '测试/汜水关', 'origin': [0, 0],
            'npcs': [
                {'name': 'quartermaster_before', 'slot': 'counter', 'appearance': 'npc/08',
                 'conversation': 'conv', 'visible': True, 'layout': 'standard'},
                {'name': 'quartermaster_after', 'slot': 'counter', 'appearance': 'npc/08',
                 'conversation': 'conv', 'visible': False, 'layout': 'standard'},
            ],
        }]
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(
                tmp, instances_override=instances, prototypes_override=prototypes,
                visuals_override=visuals)
            compile_buildings_static(src, files, npc_scenes)
            self.assertEqual(len(npc_scenes['maps']['28680']['actors']), 2)

    def test_rejects_shared_slot_with_two_visible_npcs(self):
        prototypes = {
            'test.hall': {
                'size': [3, 3],
                'collision': [],
                'anchors': {},
                'npc_slots': {
                    'counter': {'offset': [1, 1], 'facing': 'south', 'embedded': False},
                },
                'parts': [],
            },
        }
        visuals = {'test.hall': {'parts': {}}}
        instances = [{
            'id': 'hall.one', 'prototype': 'test.hall', 'map': '测试/汜水关', 'origin': [0, 0],
            'npcs': [
                {'name': 'first', 'slot': 'counter', 'appearance': 'npc/08', 'conversation': 'conv',
                 'visible': True, 'layout': 'standard'},
                {'name': 'second', 'slot': 'counter', 'appearance': 'npc/08', 'conversation': 'conv',
                 'visible': True, 'layout': 'standard'},
            ],
        }]
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(
                tmp, instances_override=instances, prototypes_override=prototypes,
                visuals_override=visuals)
            with self.assertRaisesRegex(ValueError, 'both visible'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_shared_slot_with_non_adjacent_visible_npcs(self):
        prototypes = {
            'test.hall': {
                'size': [3, 3],
                'collision': [],
                'anchors': {},
                'npc_slots': {
                    'counter': {'offset': [1, 1], 'facing': 'south', 'embedded': False},
                },
                'parts': [],
            },
        }
        visuals = {'test.hall': {'parts': {}}}
        instances = [{
            'id': 'hall.one', 'prototype': 'test.hall', 'map': '测试/汜水关', 'origin': [0, 0],
            'npcs': [
                {'name': 'first', 'slot': 'counter', 'appearance': 'npc/08', 'conversation': 'conv',
                 'visible': True, 'layout': 'standard'},
                {'name': 'hidden_middle', 'slot': 'counter', 'appearance': 'npc/08', 'conversation': 'conv',
                 'visible': False, 'layout': 'standard'},
                {'name': 'third', 'slot': 'counter', 'appearance': 'npc/08', 'conversation': 'conv',
                 'visible': True, 'layout': 'standard'},
            ],
        }]
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(
                tmp, instances_override=instances, prototypes_override=prototypes,
                visuals_override=visuals)
            with self.assertRaisesRegex(ValueError, r"'third' and 'first'.*both visible"):
                compile_buildings_static(src, files, npc_scenes)

    def test_foreground_rect_sets_only_covered_tiles(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [1, 2],
                'foreground': [[0, 0, 16, 8]],
            }])
            compiled = compile_buildings_static(src, files, npc_scenes)
            scene = files['assets/scenes/7008_0700/scene']
            layout = scene.layout
            blocks = scene.blocks
            block = layout[2 * 6 + 1]
            self.assertNotEqual(block, 0, 'foreground must clone the block shared with other cells')
            self.assertEqual(layout[0], 0, 'unrelated cells keep their own block')
            chunk = blocks[block * 16:(block + 1) * 16]
            self.assertTrue(chunk[0][4])
            self.assertTrue(chunk[1][4])
            self.assertFalse(chunk[2][4])
            self.assertFalse(blocks[0][4], 'the original block stays untouched')
            self.assertEqual(compiled['instances'][0]['foreground'], [[0, 0, 16, 8]])

    def test_prototype_foreground_defaults_to_every_building_cell(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [1, 2],
            }])
            prototype_path = Path(tmp) / 'buildings/prototypes.json'
            document = json.loads(prototype_path.read_text(encoding='utf-8'))
            document['prototypes']['test.gate']['foreground'] = [[0, 0, 8, 8]]
            prototype_path.write_text(json.dumps(document), encoding='utf-8')
            compile_buildings_static(src, files, npc_scenes)
            scene = files['assets/scenes/7008_0700/scene']
            layout = scene.layout
            blocks = scene.blocks
            block = layout[2 * 6 + 1]
            self.assertEqual(block, 1)
            self.assertTrue(blocks[block * 16][4])
            self.assertFalse(blocks[block * 16 + 2][4])

    def test_foreground_rect_rejects_unaligned_and_out_of_bounds(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [0, 0],
                'foreground': [[1, 0, 16, 8]],
            }])
            with self.assertRaisesRegex(ValueError, 'align to 8-pixel'):
                compile_buildings_static(src, files, npc_scenes)
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': '测试/汜水关', 'origin': [0, 0],
                'foreground': [[0, 0, 200, 8]],
            }])
            with self.assertRaisesRegex(ValueError, 'outside scene'):
                compile_buildings_static(src, files, npc_scenes)


if __name__ == '__main__':
    unittest.main()
