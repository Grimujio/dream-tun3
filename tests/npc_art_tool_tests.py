"""Authored true-colour NPC art and the shared 255-ID NPC contract."""
import copy
import hashlib
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from character_runtime import normalize_npcs
from npc_art import compile_npc_art, read_manifest
from npc_conversations import compile_npc_scenes, compile_project_conversations
from scene_actions import actor_references


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'editable_assets'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class NpcArtTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = read_manifest(SOURCE)
        cls.products = compile_npc_art(SOURCE)

    def prepare(self, root):
        shutil.copytree(SOURCE / 'npc_art', root / 'npc_art')
        shutil.copytree(SOURCE / 'actors', root / 'actors')
        shutil.copy2(SOURCE / 'world_layouts.json', root / 'world_layouts.json')
        return root / 'npc_art/manifest.json'

    def test_authored_sheets_publish_sixteen_pure_rgba_frames(self):
        self.assertEqual([row['id'] for row in self.manifest['npcs']], [50, 51, 52])
        self.assertEqual(set(self.products), {
            name for identity in ('32', '33', '34')
            for name in (f'npcs/{identity}/world.json', f'npcs/{identity}/world.rgba')})
        for identity in ('32', '33', '34'):
            descriptor = json.loads(self.products[f'npcs/{identity}/world.json'])
            self.assertEqual((descriptor['schema'], descriptor['format']), (1, 'rgba8'))
            self.assertNotIn('bindings', descriptor)
            self.assertEqual(set(descriptor['frames']), {str(frame) for frame in range(16)})
            for frame in descriptor['frames'].values():
                self.assertEqual(len(frame['parts']), 1)
                self.assertEqual((frame['parts'][0]['width'], frame['parts'][0]['height']), (32, 32))
            self.assertEqual(len(self.products[descriptor['pixels']]), 16 * 32 * 32 * 4)
            self.assertNotIn(f'npcs/{identity}/world.roles', self.products)

    def test_shared_source_sheet_keeps_its_silhouette_and_changes_colour(self):
        first = self.products['npcs/32/world.rgba']
        second = self.products['npcs/33/world.rgba']
        self.assertEqual(first[3::4], second[3::4])
        self.assertNotEqual(first[0::4], second[0::4])
        self.assertNotEqual(first[1::4], second[1::4])
        self.assertNotEqual(first[2::4], second[2::4])

    def test_source_actor_fingerprints_are_read_only(self):
        protected = [SOURCE / 'actors/17.png', SOURCE / 'actors/1B.png', SOURCE / 'actors/1A.png']
        before = [digest(path) for path in protected]
        compile_npc_art(SOURCE)
        self.assertEqual([digest(path) for path in protected], before)

    def test_manifest_output_and_legacy_collisions_are_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            manifest_path = self.prepare(root)
            manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
            manifest['npcs'][0]['source_actor_untouched'] = False
            manifest_path.write_text(json.dumps(manifest, ensure_ascii=False), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'source_actor_untouched'):
                read_manifest(root)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            manifest_path = self.prepare(root)
            manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
            manifest['npcs'][0]['output_sha256'] = '0' * 64
            manifest_path.write_text(json.dumps(manifest, ensure_ascii=False), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'authored output changed'):
                compile_npc_art(root)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            self.prepare(root)
            shutil.copy2(root / 'actors/1B.png', root / 'actors/32.png')
            with self.assertRaisesRegex(ValueError, 'conflicts with a legacy actor sheet'):
                compile_npc_art(root)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            manifest_path = self.prepare(root)
            manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
            output = root / 'npc_art/32/world.png'
            from PIL import Image
            with Image.open(output) as image:
                indexed = image.convert('P')
            indexed.save(output)
            manifest['npcs'][0]['output_sha256'] = digest(output)
            manifest_path.write_text(json.dumps(manifest, ensure_ascii=False), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'true-colour RGBA PNG'):
                compile_npc_art(root)

    def test_legacy_publication_rejects_an_authored_identity(self):
        files = dict(self.products)
        files['source/world/sheets/32.bin'] = bytes(16 * 16 * 32)
        with self.assertRaisesRegex(ValueError, 'both a legacy actor sheet and authored art'):
            normalize_npcs(files)

    def test_npc_references_and_native_scenes_accept_255(self):
        references = actor_references({'max': {'npc': 'max'}}, {}, {'max': 255}, 'fixture/')
        self.assertEqual(references['max']['reference'], {'kind': 'npc', 'id': 255})
        with self.assertRaises(ValueError):
            actor_references({'max': {'npc': 'max'}}, {}, {'max': 256}, 'fixture/')
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'story').mkdir()
            (root / 'story/npc_dialogues.json').write_text(json.dumps({'schema': 3, 'groups': {}}), encoding='utf-8')
            (root / 'scenes').mkdir()
            (root / 'scenes/maps.json').write_text(json.dumps({
                'schema': 1,
                'maps': {'测试场景': {'id': 1}},
                'scenes': {'测试场景/主场景': {'map': '测试场景', 'visual': 0}},
            }, ensure_ascii=False), encoding='utf-8')
            (root / 'actors').mkdir()
            (root / 'actors/FF.png').write_bytes(b'')
            actor = {'name': '高编号', 'appearance': 'npc/FF', 'at': [0, 0], 'facing': 'north',
                     'conversation': '', 'visible': True, 'layout': 'standard'}
            scenes = {'schema': 3, 'maps': {'测试场景': {'actors': [actor]}}}
            (root / 'story/npc_scenes.json').write_text(json.dumps(scenes, ensure_ascii=False), encoding='utf-8')
            shutil.copy2(SOURCE / 'world_layouts.json', root / 'world_layouts.json')
            authored = {'package': '主线', 'actors': [], 'characters': {}, 'regions': {}}
            documents = {}
            compile_project_conversations(
                {'npc_dialogues': 'story/npc_dialogues.json', 'npc_scenes': 'story/npc_scenes.json'},
                authored, [authored], documents, root, {}, None,
                npc_scenes=compile_npc_scenes(root, scenes))
            self.assertEqual(documents['npc_scenes.json']['maps']['1']['actors'][0]['graphic'], 255)
            scenes['maps']['测试场景']['actors'][0]['appearance'] = 'npc/100'
            with self.assertRaises(ValueError):
                compile_npc_scenes(root, scenes)


if __name__ == '__main__':
    unittest.main()
