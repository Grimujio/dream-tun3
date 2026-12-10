"""Published TTZ1 containers restore the exact compiler output bytes."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))

from resource_build import publication_bytes
from resource_build_fixture import full_build
from resource_pipeline import decompress_resource


class ResourceCompressionTests(unittest.TestCase):
    def test_scene_and_sprite_containers_restore_exact_bytes(self):
        files = full_build()
        compressed = 0
        for name, raw in files.items():
            packed = publication_bytes(name, raw)
            if packed is raw:
                continue
            compressed += 1
            self.assertTrue(packed.startswith(b'TTZ1'), name)
            self.assertEqual(decompress_resource(packed), raw, name)
        self.assertGreater(compressed, 700)


if __name__ == '__main__':
    unittest.main()
