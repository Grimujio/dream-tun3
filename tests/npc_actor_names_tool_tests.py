"""Guard NPC scene actors against coordinate derived names."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

from npc_conversations import compile_npc_scenes  # noqa: E402  (path setup must precede the import)

ASSETS = ROOT / 'editable_assets'
SCENES = ASSETS / 'story/npc_scenes.json'


def _scenes(maps):
    return {'schema': 3, 'maps': maps}


def _actor(name):
    return {'name': name, 'appearance': 'npc/08', 'at': [0, 0], 'facing': 'south',
            'conversation': '', 'visible': True, 'layout': 'standard'}


class NpcActorNameTests(unittest.TestCase):
    def test_rejects_a_coordinate_named_actor(self):
        with self.assertRaisesRegex(ValueError, 'Coordinate named NPC actor'):
            compile_npc_scenes(ASSETS, _scenes({'楼桑村/主街': {'actors': [_actor('npc_0100_448_512')]}}))

    def test_accepts_a_semantic_actor(self):
        compiled = compile_npc_scenes(ASSETS, _scenes({'楼桑村/主街': {'actors': [_actor('卖草鞋的汉子')]}}))
        self.assertEqual(len(compiled['maps']), 1)

    def test_published_actors_use_semantic_names(self):
        document = json.loads(SCENES.read_text(encoding='utf-8'))
        names = []
        for map_key, scene in document['maps'].items():
            for actor in scene['actors']:
                with self.subTest(actor=actor['name']):
                    self.assertNotRegex(actor['name'], r'^npc_[0-9a-fA-F]+_\d+_\d+$')
                names.append(actor['name'])
        self.assertEqual(len(names), len(set(names)))

    def test_visibility_targets_exist_in_the_scene_table(self):
        document = json.loads(SCENES.read_text(encoding='utf-8'))
        declared = {actor['name'] for scene in document['maps'].values() for actor in scene['actors']}
        instances = json.loads((ASSETS / 'buildings/instances.json').read_text(encoding='utf-8'))
        for instance in instances['instances']:
            declared.update(npc['name'] for npc in instance.get('npcs', []))
        for path in (ASSETS / 'story/chapters').rglob('*.json'):
            chapter = json.loads(path.read_text(encoding='utf-8'))
            for event in chapter.get('events', {}).values():
                for row in event.get('steps', []):
                    if row.get('op') != 'set_npc_visibility':
                        continue
                    for actor in row['visible']:
                        with self.subTest(event=path.name, actor=actor):
                            self.assertIn(actor, declared)


if __name__ == '__main__':
    unittest.main()
