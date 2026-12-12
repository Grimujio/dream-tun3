"""Overworld location edits keep the scene catalog and related tables aligned."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from types import SimpleNamespace


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import overworld_locations  # noqa: E402
from map_catalog import load_path


class OverworldLocationsToolTests(unittest.TestCase):
    def write(self, path, document):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(document, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')

    def read(self, path):
        return json.loads(path.read_text(encoding='utf-8'))

    def test_explicit_region_and_alias_survive_renumbering(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'maps.json'
            document = {
                'schema': 2,
                'maps': {'测试/大地图': {'id': 255, 'region': 7}},
                'scenes': {
                    '测试/大地图/入口': {'map': '测试/大地图', 'visual': 66},
                    '测试/旧名': {'alias_of': '测试/大地图/入口', 'reason': '基准入口的旧名称'},
                    '测试/未用': {'map': '测试/大地图', 'visual': 0, 'unused': True},
                },
            }
            for identity in (255, 256):
                document['maps']['测试/大地图']['id'] = identity
                self.write(path, document)
                catalog = load_path(path)
                self.assertEqual(catalog.map_regions(), {identity: 7})
                self.assertEqual(catalog.scene_id('测试/旧名'), (identity, 66))
                self.assertEqual(catalog.scene_name('测试/大地图', 66), '测试/大地图/入口')
                catalog.check_scene_keys({f'{identity:04X}_0042'}, path)
                with self.assertRaisesRegex(ValueError, '测试/大地图/入口: missing compiled scene'):
                    catalog.check_scene_keys(set(), path)
                with self.assertRaisesRegex(ValueError, 'has no active declaration'):
                    catalog.check_scene_keys({f'{identity:04X}_0042', f'{identity:04X}_0000'}, path)
                with self.assertRaisesRegex(ValueError, 'Unused scene cannot be entered'):
                    catalog.playable_scene('测试/未用')
            for candidate, reason in (
                ({'map': '测试/大地图', 'visual': 66}, 'duplicate scene identity'),
                ({'alias_of': '测试/无效', 'reason': '悬空'}, 'expected an active primary scene'),
                ({'alias_of': '测试/未用', 'reason': '未使用'}, 'expected an active primary scene'),
                ({'alias_of': '测试/旧名', 'reason': '环'}, 'expected an active primary scene'),
            ):
                document['scenes']['测试/旧名'] = candidate
                self.write(path, document)
                with self.subTest(candidate=candidate), self.assertRaisesRegex(ValueError, reason):
                    load_path(path)

    def test_add_registers_the_scene_in_the_single_catalog(self):
        with tempfile.TemporaryDirectory() as folder:
            assets = Path(folder)/'editable_assets'
            scenes = assets/'scenes'
            table = scenes/'overworld_locations.json'
            catalog_path = scenes/'maps.json'
            self.write(catalog_path, {
                'schema': 2,
                'maps': {'测试/大地图': {'id': 256, 'region': 1}},
                'scenes': {'测试/大地图/徐州': {'map': '测试/大地图', 'visual': 0}},
            })
            self.write(table, {
                'schema': 2,
                'map': '测试/大地图',
                'base_scene': '测试/大地图/徐州',
                'locations': [{
                    'name': '测试/大地图/徐州',
                    'entry': {'x': 0, 'y': 0, 'direction': 'south'},
                    'camera_cells': {'x': 0, 'y': 0},
                }],
            })
            self.write(scenes/'0100_0000'/'scene.json', {'width': 40, 'height': 30})

            overworld_locations.cmd_add(SimpleNamespace(
                table=table,
                name='测试/大地图/新地点',
                gx=2,
                gy=3,
                visual=None,
                direction=3,
                tile_x=None,
                tile_y=None,
                block=None,
                passage=None,
            ))

            catalog = self.read(catalog_path)
            self.assertEqual(catalog['scenes']['测试/大地图/新地点'],
                             {'map': '测试/大地图', 'visual': 1})
            locations = self.read(table)['locations']
            self.assertEqual([row['name'] for row in locations],
                             ['测试/大地图/徐州', '测试/大地图/新地点'])
            self.assertEqual(locations[1]['entry'], {'x': 64, 'y': 96, 'direction': 'east'})

    def test_shift_updates_semantic_keys_in_the_related_tables(self):
        with tempfile.TemporaryDirectory() as folder:
            assets = Path(folder)/'editable_assets'
            scenes = assets/'scenes'
            table = scenes/'overworld_locations.json'
            self.write(scenes/'maps.json', {
                'schema': 2,
                'maps': {'测试/大地图': {'id': 256, 'region': 1}, '其他地图': {'id': 257, 'region': 2}},
                'scenes': {
                    '测试/大地图/徐州': {'map': '测试/大地图', 'visual': 0},
                    '测试/另一入口': {'map': '测试/大地图', 'visual': 1},
                    '测试/旧称': {'alias_of': '测试/另一入口', 'reason': '旧称与当前落点相同'},
                    '其他地图/村口': {'map': '其他地图', 'visual': 0},
                },
            })
            self.write(table, {
                'schema': 2,
                'map': '测试/大地图',
                'base_scene': '测试/大地图/徐州',
                'locations': [{
                    'name': '测试/大地图/徐州',
                    'entry': {'x': 32, 'y': 64, 'direction': 'south'},
                    'camera_cells': {'x': 1, 'y': 2},
                    'tile': {'x': 1, 'y': 2},
                }],
                'triggers': [{'x': 1, 'y': 2}],
            })
            map_progress = assets/'story/map_progress.json'
            field = assets/'documents/json/field.json'
            decorations = assets/'documents/json/decorations.json'
            self.write(map_progress, {
                'schema': 3,
                'maps': {'测试/大地图': [{'when': True, 'x': 3, 'y': 4, 'passage': 'open'}]},
            })
            story = assets/'story'
            self.write(story/'campaign.json', {
                'schema': 5, 'entry_namespace': '主线', 'chapters': ['story/chapters/世界.json'],
                'npc_scenes': 'story/npc_scenes.json', 'npc_dialogues': 'story/npc_dialogues.json',
                'bindings': 'story/bindings.json', 'map_progress': 'story/map_progress.json',
            })
            self.write(story/'bindings.json', {'schema': 2, 'flags': {'完成': '夹具完成'}})
            chapter = story/'chapters'/'世界.json'
            self.write(chapter, {
                'schema': 3, 'chapter': '世界', 'package': '主线', 'scripts': ['走访.json'],
                'events': {'示意': {'tiles': [{'map': '测试/大地图', 'on': 'step', 'at': [3, 4]}],
                                   'steps': [{'op': 'end'}]}},
            })
            nested = chapter.with_suffix('')/'走访.json'
            nested.parent.mkdir()
            script = '''{
  "events": {
    "走访": {
      "tiles": [
        {"scene": "测试/大地图/徐州", "on": "step", "at": [3, 4]},
        {"scene": "测试/旧称", "on": "interact", "at":[3,4]},
        {"scene": "其他地图/村口", "on": "step", "at": [3, 4]},
        {"map": "其他地图", "on": "step", "at": [3, 4]}
      ],
      "steps": [{"op": "pan_camera", "position": [3, 4]}, {"op": "end"}]
    }
  }
}
'''
            nested.write_bytes(script.encode('utf-8'))
            detached = chapter.with_suffix('')/'未登记.json'
            detached.write_bytes(script.encode('utf-8'))
            self.write(field, {
                'schema': 4,
                'maps': {'测试/大地图': {'objects': [{'x': 96, 'y': 128}]}},
            })
            self.write(decorations, {
                'objects': [
                    {'name': '测试装饰', 'map': '测试/大地图', 'x': 96, 'y': 128},
                    {'name': '其他装饰', 'map': '其他地图', 'x': 1, 'y': 2},
                ],
            })

            overworld_locations.cmd_shift(SimpleNamespace(table=table, dx=1, dy=2, table_only=False))

            locations = self.read(table)
            self.assertEqual(locations['locations'][0]['entry']['x'], 64)
            self.assertEqual(locations['locations'][0]['entry']['y'], 128)
            self.assertEqual(locations['locations'][0]['camera_cells'], {'x': 2, 'y': 4})
            self.assertEqual(locations['locations'][0]['tile'], {'x': 2, 'y': 4})
            self.assertEqual(locations['triggers'][0], {'x': 2, 'y': 4})
            self.assertEqual(self.read(map_progress)['maps']['测试/大地图'],
                             [{'when': True, 'x': 4, 'y': 6, 'passage': 'open'}])
            self.assertEqual(self.read(chapter)['events']['示意']['tiles'][0]['at'], [4, 6])
            expected = script.replace('"at": [3, 4]', '"at": [4, 6]', 1).replace('"at":[3,4]', '"at":[4,6]', 1)
            self.assertEqual(nested.read_bytes(), expected.encode('utf-8'))
            self.assertEqual(detached.read_bytes(), script.encode('utf-8'))
            self.assertEqual(self.read(field)['maps']['测试/大地图']['objects'], [{'x': 128, 'y': 192}])
            self.assertEqual(self.read(decorations)['objects'][0], {
                'name': '测试装饰', 'map': '测试/大地图', 'x': 128, 'y': 192})
            self.assertEqual(self.read(decorations)['objects'][1], {
                'name': '其他装饰', 'map': '其他地图', 'x': 1, 'y': 2})


if __name__ == '__main__':
    unittest.main()
