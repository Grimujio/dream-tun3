"""Map progress compilation keeps passage semantics and scene bounds explicit."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from map_progress import compile_map_progress


def write(root, name, value):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False), encoding='utf-8')


class MapProgressTests(unittest.TestCase):
    def compile(self, rules):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write(root, 'scenes/0000_0000/scene.json', {'width': 4, 'height': 3})
            write(root, 'scenes/maps.json', {
                'schema': 1,
                'maps': {'大地图': {'id': 0}},
                'scenes': {'大地图/夹具': {'map': '大地图', 'visual': 0}},
            })
            write(root, 'story/map_progress.json', {
                'schema': 2,
                'flags': ['夹具·门'],
                'maps': {'大地图': rules},
            })
            return compile_map_progress(root, 'story/map_progress.json', {'maps': {'0': {}}})

    def test_triggerless_rules_compile_the_declared_passage(self):
        compiled = self.compile([
            {'when': {'flag': '夹具·门'}, 'x': 1, 'y': 1, 'trigger': None, 'passage': 'open'},
            {'when': {'flag': '夹具·门'}, 'x': 2, 'y': 1, 'trigger': None, 'passage': 'conditional'},
        ])
        self.assertEqual([rule['attribute'] for rule in compiled['maps']['0']], [0, 80])
        self.assertTrue(all(rule['trigger'] is None for rule in compiled['maps']['0']))

    def test_triggerless_rules_require_a_supported_passage(self):
        for rule in (
            {'when': {'flag': '夹具·门'}, 'x': 1, 'y': 1, 'trigger': None},
            {'when': {'flag': '夹具·门'}, 'x': 1, 'y': 1, 'trigger': None, 'passage': 'blocked'},
        ):
            with self.subTest(rule=rule), self.assertRaisesRegex(ValueError, 'needs passage open or conditional'):
                self.compile([rule])

    def test_triggered_rules_reject_redundant_passage_and_derive_it(self):
        triggered = self.compile([
            {'when': {'flag': '夹具·门'}, 'x': 1, 'y': 1,
             'trigger': {'on': 'step', 'event': '夹具/开门/步骤000'}},
            {'when': {'flag': '夹具·门'}, 'x': 2, 'y': 1,
             'trigger': {'on': 'bump', 'event': '夹具/关门/步骤000'}},
        ])
        self.assertEqual([rule['attribute'] for rule in triggered['maps']['0']], [0, 81])
        with self.assertRaisesRegex(ValueError, 'cannot declare passage'):
            self.compile([{'when': {'flag': '夹具·门'}, 'x': 1, 'y': 1,
                           'trigger': {'on': 'step', 'event': '夹具/开门/步骤000'}, 'passage': 'open'}])

    def test_cells_must_use_in_bounds_coordinates(self):
        with self.assertRaisesRegex(ValueError, 'needs location or x and y'):
            self.compile([{'when': {'flag': '夹具·门'}, 'cell': 0, 'trigger': None, 'passage': 'open'}])
        with self.assertRaisesRegex(ValueError, 'Story number outside supported range'):
            self.compile([{'when': {'flag': '夹具·门'}, 'x': 4, 'y': 1,
                           'trigger': None, 'passage': 'open'}])


if __name__ == '__main__':
    unittest.main()
