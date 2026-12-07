"""Contract tests for tools/building_compiler.py negative validation boundaries."""
import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

from building_compiler import compile_buildings_static, finalize_buildings


def _make_minimal_env(tmp_dir, instances_override=None, prototypes_override=None, visuals_override=None):
    src = Path(tmp_dir)
    (src / 'buildings').mkdir(parents=True, exist_ok=True)
    prototypes = prototypes_override or {
        'test.gate': {
            'size': [3, 3],
            'collision': [[1, 1, 80]],
            'anchors': {'front': [32, 64, 0]},
            'npc_slots': {
                'normal_guard': {'offset': [0, 2], 'pose': 4, 'embedded': False},
                'embedded_guard': {'offset': [1, 1], 'pose': 4, 'embedded': True},
            },
            'parts': [{
                'name': 'main_gate',
                'kind': 'gate',
                'default_state': 'closed',
                'cells': [[1, 1]],
                'closed_attribute': 80,
                'open_attribute': 0,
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
        'map': 28680,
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

    meta = bytearray(12)
    meta[0], meta[1] = 6, 6
    attrs = bytearray([0] * 36)
    files = {
        'assets/scenes/7008_0700/metadata.bin': bytes(meta),
        'assets/scenes/7008_0700/attributes.bin': bytes(attrs),
    }
    npc_scenes = {'schema': 2, 'maps': {'28680': {'actors': []}}}
    documents = {
        'original_events.json': {'nodes': {'ev/pass': {'op': 'end'}}},
        'map_triggers.json': {'scenes': {'7008_0700': {}}},
        'map_progress.json': {'maps': {'28680': []}},
        'original_decorations.json': {'objects': []},
    }
    return src, files, npc_scenes, documents


class BuildingCompilerBoundaryTests(unittest.TestCase):
    def test_valid_instance_and_embedded_slot_pass(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, docs = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one',
                'prototype': 'test.gate',
                'map': 28680,
                'origin': [0, 0],
                'part_overrides': {'main_gate': {'target': 'ev/pass'}},
                'npcs': [{
                    'name': 'gate_guard',
                    'slot': 'embedded_guard',
                    'graphic': 8,
                    'facing': 255,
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
                'id': 'gate.oob', 'prototype': 'test.gate', 'map': 28680, 'origin': [5, 5],
            }])
            with self.assertRaisesRegex(ValueError, 'exceeds scene'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_overlapping_instances(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[
                {'id': 'gate.a', 'prototype': 'test.gate', 'map': 28680, 'origin': [0, 0]},
                {'id': 'gate.b', 'prototype': 'test.gate', 'map': 28680, 'origin': [0, 0]},
            ])
            with self.assertRaisesRegex(ValueError, 'overlaps'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_normal_npc_slot_on_blocked_cell(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': 28680, 'origin': [0, 0],
                'npcs': [{
                    'name': 'bad_guard', 'slot': 'normal_guard', 'graphic': 8, 'facing': 255,
                    'conversation': 'conv', 'visible': True, 'layout': 'standard',
                }],
            }])
            # Block cell (0,2) where normal_guard stands.
            attrs = bytearray(files['assets/scenes/7008_0700/attributes.bin'])
            attrs[2 * 6 + 0] = 80
            files['assets/scenes/7008_0700/attributes.bin'] = bytes(attrs)
            with self.assertRaisesRegex(ValueError, 'blocked cell'):
                compile_buildings_static(src, files, npc_scenes)

    def test_rejects_roaming_area_covering_blocked_cell(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, files, npc_scenes, _ = _make_minimal_env(tmp, instances_override=[{
                'id': 'gate.one', 'prototype': 'test.gate', 'map': 28680, 'origin': [0, 0],
                'npcs': [{
                    'name': 'roamer', 'slot': 'normal_guard', 'graphic': 8, 'facing': 255,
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
            docs['map_progress.json']['maps']['28680'].append({'x': 1, 'y': 1, 'attribute': 0})
            with self.assertRaisesRegex(ValueError, 'legacy map_progress'):
                finalize_buildings(src, files, docs, compiled)


if __name__ == '__main__':
    unittest.main()
