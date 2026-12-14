"""Deterministic content-addressed resource cache contracts."""
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))

import editable_assets
import resource_build as builder
from editable_assets import SceneAsset, compiled_file_units, scene_bundle
from resource_cache import ResourceCache
from resource_pack import fingerprint
from resource_pipeline import digest


def prefixed_units(source):
    for unit, roots, read in compiled_file_units(source):
        yield unit, roots, lambda read=read: [
            (name if name.startswith('source/') else 'assets/' + name, value) for name, value in read()]


def content_id(resources):
    files = {}
    for name, value in resources.items():
        data = scene_bundle(value) if isinstance(value, SceneAsset) else bytes(value)
        files[name] = {'sha256': digest(data), 'bytes': len(data)}
    return fingerprint(files)


class DocumentGroupsCache(ResourceCache):
    """Run the real group cache for documents and one independent resource group."""

    def __init__(self, source, directory):
        super().__init__(directory, builder.input_fingerprints(source), 'documents-cache-test', fingerprint)
        self.visited = []
        self.compiled = []

    def convert_units(self, category, units):
        return []

    def convert(self, category, roots, read):
        if category not in {'documents', 'dialogue-art'}:
            return []
        self.visited.append(category)

        def compile_group():
            self.compiled.append(category)
            return read()

        return super().convert(category, roots, compile_group)


class ResourceCacheTests(unittest.TestCase):
    def test_battle_documents_do_not_recompile_music(self):
        # Exercise the real group cache without decoding all the official tracks.
        calls = []
        class MusicCache(DocumentGroupsCache):
            def convert(self, category, roots, read):
                if category != 'music':
                    return []
                def compile_music():
                    calls.append(category)
                    return [('test-music', b'music')]
                return ResourceCache.convert(self, category, roots, compile_music)

        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'source'
            music = source / 'music/0000.wav'
            music.parent.mkdir(parents=True)
            art = source / 'documents/json/battle_art.json'
            art.parent.mkdir(parents=True)
            def build():
                builder.source_data(source, MusicCache(source, Path(folder) / 'cache'))
            music.write_bytes(b'tone')
            art.write_bytes(b'{}')
            build()
            art.write_bytes(b'{}\n')
            build()
            self.assertEqual(calls, ['music'])
            music.write_bytes(b'tone\n')
            build()
            self.assertEqual(calls, ['music', 'music'])

    def test_documents_invalidate_on_map_and_region_changes(self):
        editable = builder.ROOT / 'editable_assets'
        work = builder.ROOT / 'build/tmp'
        work.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='documents-cache-', dir=work) as folder:
            root = Path(folder) / 'source'
            shutil.copytree(editable / 'documents', root / 'documents')
            maps = root / 'scenes/maps.json'
            world = root / 'story/chapters/world.json'
            for path in (maps, world):
                path.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(editable / path.relative_to(root), path)

            dialogue = editable / 'dialogue'
            entry = json.loads((dialogue / 'manifest.json').read_text(encoding='utf-8'))['entries'][0]
            atlas = root / 'dialogue' / entry['source']
            atlas.parent.mkdir(parents=True)
            shutil.copy2(dialogue / entry['source'], atlas)
            manifest = root / 'dialogue/manifest.json'
            manifest.write_text(json.dumps({'schema': 1, 'entries': [entry]}), encoding='utf-8')

            def load_groups(name, expected_compiled):
                cache = DocumentGroupsCache(root, Path(folder) / name)
                result = builder.source_data(root, cache)
                self.assertEqual(cache.visited, ['dialogue-art', 'documents'])
                self.assertEqual(cache.compiled, expected_compiled)
                self.assertIn(entry['name'], result[0])
                return result

            def first_treasure(result):
                return result[1]['inventory.json']['treasures']['objects'][0]['map']

            before = load_groups('warm', ['dialogue-art', 'documents'])
            self.assertEqual(first_treasure(before), 260)
            self.assertEqual(load_groups('warm', []), before)

            map_definitions = json.loads(maps.read_text(encoding='utf-8'))
            by_id = {row['id']: row for row in map_definitions['maps'].values()}
            by_id[260]['id'], by_id[261]['id'] = 261, 260
            maps.write_text(json.dumps(map_definitions, ensure_ascii=False), encoding='utf-8')
            edited = load_groups('warm', ['documents'])
            self.assertEqual(first_treasure(edited), 261)
            self.assertEqual(edited, load_groups('map-cold', ['dialogue-art', 'documents']))
            self.assertEqual(load_groups('warm', []), edited)

            world.write_bytes(world.read_bytes() + b'\n')
            self.assertEqual(load_groups('warm', []), edited)
            original_maps = maps.read_bytes()
            map_name = next(iter(map_definitions['maps']))
            del map_definitions['maps'][map_name]['region']
            maps.write_text(json.dumps(map_definitions, ensure_ascii=False), encoding='utf-8')
            failures = []
            for name, expected_compiled in (
                ('warm', ['documents']), ('region-cold', ['dialogue-art', 'documents'])
            ):
                cache = DocumentGroupsCache(root, Path(folder) / name)
                with self.assertRaises(ValueError) as failure:
                    builder.source_data(root, cache)
                self.assertEqual(cache.visited, ['dialogue-art', 'documents'])
                self.assertEqual(cache.compiled, expected_compiled)
                failures.append(str(failure.exception))
            self.assertEqual(failures, [f'{maps}/maps/{map_name}: expected id and region'] * 2)

            maps.write_bytes(original_maps)
            self.assertEqual(load_groups('warm', []), edited)
            manifest.write_text(manifest.read_text(encoding='utf-8') + '\n', encoding='utf-8')
            self.assertEqual(load_groups('warm', ['dialogue-art']), edited)

    def test_scene_and_sprite_units_hit_without_recompiling_and_match_cold_content(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder) / 'source'
            scenes = root / 'scenes'
            scenes.mkdir(parents=True)
            shutil.copytree(builder.ROOT / 'editable_assets/scenes/0000_0000', scenes / '0000_0000')
            shutil.copytree(builder.ROOT / 'editable_assets/scenes/tilesets', scenes / 'tilesets')
            actors = root / 'actors'
            actors.mkdir()
            shutil.copy2(next((builder.ROOT / 'editable_assets/actors').glob('*.png')), actors)
            cache = builder.build_cache(root, Path(folder) / 'cache')

            cold = dict(cache.convert_units('scenes-and-actors', prefixed_units(root)))
            cold_id = content_id(cold)
            self.assertTrue(any(isinstance(value, SceneAsset) for value in cold.values()))
            self.assertTrue(any(name.endswith('.atlas') for name in cold))

            with patch.object(editable_assets, 'compile_scene',
                              side_effect=AssertionError('warm cache recompiled a scene')):
                warm = dict(cache.convert_units('scenes-and-actors', prefixed_units(root)))
            self.assertEqual(content_id(warm), cold_id)

            (scenes / '0000_0000/scene.json').write_text(
                (scenes / '0000_0000/scene.json').read_text(encoding='utf-8') + '\n', encoding='utf-8')
            changed_cache = builder.build_cache(root, Path(folder) / 'cache')
            calls = []
            original = editable_assets.compile_scene

            def counted(*args, **kwargs):
                calls.append(args[0])
                return original(*args, **kwargs)

            with patch.object(editable_assets, 'compile_scene', side_effect=counted):
                changed = dict(changed_cache.convert_units('scenes-and-actors', prefixed_units(root)))
            self.assertEqual(len(calls), 1)
            self.assertEqual(content_id(changed), cold_id)


if __name__ == '__main__':
    unittest.main()
