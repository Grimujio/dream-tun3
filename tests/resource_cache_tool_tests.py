"""Deterministic content-addressed resource cache contracts."""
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


class ResourceCacheTests(unittest.TestCase):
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
