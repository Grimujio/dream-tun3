"""Declared title images and transition survive runtime publication."""
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from opening_assets import compile_opening
from resource_build import ROOT, publish_runtime


class PublicationTests(unittest.TestCase):
    def test_declared_title_assets_survive_bank_cleanup(self):
        opening = compile_opening(ROOT / 'editable_assets/opening')
        self.assertEqual(len(opening), 6)
        definition=json.loads(opening['opening.json'])
        self.assertEqual(definition['images']['notice'], 'assets/interface/download_notice.png')
        self.assertEqual(set(definition['images'].values()),set(opening)-{'opening.json'})
        files = dict(opening)
        files.update({
            'battle_art.json': json.dumps({'banks': {}}).encode(),
            'assets/interface/unused.bin': b'unused source bank',
            'source/world/sheet.bin': b'compiler intermediate',
        })
        with patch('character_runtime.normalize_npcs', return_value={}):
            publish_runtime(files)
        self.assertEqual(set(files), set(opening) | {'battle_art.json'})
        for name, data in opening.items():
            self.assertEqual(files[name], data)


if __name__ == '__main__':
    unittest.main()
