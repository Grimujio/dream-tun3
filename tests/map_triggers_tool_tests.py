"""Named map triggers, including map-wide visual broadcasts."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from map_catalog import MapCatalog, MapRecord, SceneRecord
from map_triggers import compile_map_triggers


def scene(map_id, visual, width, height):
    prefix = f'assets/scenes/{map_id:04X}_{visual:04X}'
    return {prefix + '/metadata.bin': bytes((width, height)),
            prefix + '/attributes.bin': bytes(width * height)}


class MapTriggerTests(unittest.TestCase):
    def setUp(self):
        self.files = {}
        self.files.update(scene(0x7000, 0x0300, 4, 3))
        self.files.update(scene(0x7000, 0x0301, 4, 3))
        self.files.update(scene(0x7001, 0x0307, 3, 2))
        self.events = {'nodes': {'door': {'op': 'end'}}, 'entries': {}}
        self.progress = {'maps': {}}
        self.catalog = MapCatalog(
            {'测试/主城': MapRecord('测试/主城', 0x7000),
             '测试/副城': MapRecord('测试/副城', 0x7001),
             '测试/空城': MapRecord('测试/空城', 0x7002)},
            {'测试/主城/场景一': SceneRecord('测试/主城/场景一', '测试/主城', 0x0300, False),
             '测试/主城/场景二': SceneRecord('测试/主城/场景二', '测试/主城', 0x0301, False),
             '测试/副城/场景一': SceneRecord('测试/副城/场景一', '测试/副城', 0x0307, False)})

    def test_map_declaration_broadcasts_to_every_visual(self):
        declarations = {'schema': 1, 'scenes': {}, 'maps': {
            '测试/主城': [{'on': 'bump', 'at': [2, 1], 'target': 'door'}]}}
        compiled = compile_map_triggers(self.files, self.events, self.progress, declarations,
                                        catalog=self.catalog)
        self.assertEqual(compiled['schema'], 1)
        for key in ('7000_0300', '7000_0301'):
            self.assertEqual(compiled['scenes'][key]['6'], {'on': 'bump', 'target': 'door', 'number': 0})
        self.assertNotIn('6', compiled['scenes']['7001_0307'])

    def test_broadcast_rejects_unknown_maps_and_overlapping_declarations(self):
        unknown = {'schema': 1, 'scenes': {}, 'maps': {
            '测试/空城': [{'on': 'step', 'at': [0, 0], 'target': 'door'}]}}
        with self.assertRaisesRegex(ValueError, 'map has no compiled visual scenes'):
            compile_map_triggers(self.files, self.events, self.progress, unknown,
                                 catalog=self.catalog)
        overlap = {'schema': 1, 'scenes': {
            '测试/主城/场景一': [{'on': 'step', 'at': [2, 1], 'target': 'door'}]}, 'maps': {
            '测试/主城': [{'on': 'bump', 'at': [2, 1], 'target': 'door'}]}}
        with self.assertRaisesRegex(ValueError, 'duplicate trigger at 2,1'):
            compile_map_triggers(self.files, self.events, self.progress, overlap,
                                 catalog=self.catalog)
        invalid = {'schema': 1, 'scenes': {}, 'maps': {
            '测试/主城': [{'on': 'bump', 'at': [4, 1], 'target': 'door'}]}}
        with self.assertRaisesRegex(ValueError, 'Story number outside supported range'):
            compile_map_triggers(self.files, self.events, self.progress, invalid,
                                 catalog=self.catalog)


if __name__ == '__main__':
    unittest.main()
