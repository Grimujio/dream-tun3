"""Published TTZ1 containers restore the exact compiler output bytes."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))

from resource_build import publication_files
from resource_build_fixture import full_build
from resource_pipeline import decompress_resource


class ResourceCompressionTests(unittest.TestCase):
    def test_scene_and_sprite_containers_restore_exact_bytes(self):
        files = full_build()
        outputs = publication_files(files)
        bodies = set()
        entries = 0
        for name, raw in files.items():
            packed = outputs[name]
            if name.endswith('/scene.ttsc'):
                entries += 1
                self.assertEqual(len(packed), 82)
                key = packed[18:].decode('ascii')
                bodies.add(key)
                body = decompress_resource(outputs[f'assets/scene_bodies/{key}.ttsc'])
                self.assertEqual(body[:12] + packed[8:18] + body[22:], raw, name)
                continue
            if packed is raw:
                continue
            self.assertTrue(packed.startswith(b'TTZ1'), name)
            self.assertEqual(decompress_resource(packed), raw, name)
        self.assertLess(len(bodies), entries)
        self.assertEqual(len(outputs), len(files) + len(bodies))

    def test_entry_and_body_invalidation(self):
        raw = full_build()['assets/scenes/0000_0000/scene.ttsc']
        a, b = ('assets/scenes/' + key + '/scene.ttsc' for key in ('0000_0000', '0000_0001'))
        first = publication_files({a: raw, b: raw})
        moved = publication_files({a: raw[:12] + bytes([raw[12] ^ 1]) + raw[13:], b: raw})
        self.assertEqual(set(first), set(moved))
        self.assertEqual([k for k in moved if moved[k] != first[k]], [a])
        changed = raw[:-1] + bytes([raw[-1] ^ 1])
        split = publication_files({a: changed, b: raw})
        self.assertEqual(len(split), 4)
        self.assertEqual(split[b], first[b])
        shared = publication_files({a: changed, b: changed})
        self.assertEqual(len(shared), 3)
        self.assertEqual(shared[a], shared[b])
        self.assertNotEqual(shared[b], first[b])


if __name__ == '__main__':
    unittest.main()
