"""Independent resource pipeline regression tests; no runtime or ROM dependency."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import resource_pipeline as pipeline
from asset_attributes import decode_cell, encode_cell
from editable_assets import decode_tiles, unpack_tiles, write_json


class PipelineTests(unittest.TestCase):
    def test_all_tilemap_flags_roundtrip(self):
        for word in range(65536):
            self.assertEqual(encode_cell(decode_cell(word)), word)

    def test_tilemap_invalid_fields(self):
        for key, value in [('tile', -1), ('tile', 2048), ('tile', True), ('palette_bank', 4), ('flip_x', 1)]:
            cell = decode_cell(0)
            cell[key] = value
            with self.assertRaises(ValueError):
                encode_cell(cell)

    def test_path_escape(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            with self.assertRaises(ValueError):
                pipeline.safe(root, '../outside')
            self.assertEqual(pipeline.safe(root, 'inside/file'), root / 'inside/file')

    def test_protected_output(self):
        for output in (pipeline.ROOT / 'content/new', pipeline.ROOT, pipeline.ROOT / 'editable_assets/graphics/new'):
            with self.assertRaises(ValueError):
                pipeline.output_directory(output, pipeline.ROOT / 'editable_assets/graphics')
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'keep').write_text('user edits')
            with self.assertRaises(ValueError):
                pipeline.output_directory(root, pipeline.ROOT / 'editable_assets/graphics')

    def test_output_path_depends_on_project_and_selected_inputs(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder).resolve()
            project = root / 'checkout'
            selected = root / 'selected-assets'
            with patch.object(pipeline, 'ROOT', project):
                for forbidden in (project / '.git/resources', project / 'schemas/output', selected/'nested'):
                    with self.assertRaisesRegex(ValueError, 'protected source'):
                        pipeline.output_directory(forbidden, selected, allow_existing=True)
                self.assertEqual(pipeline.output_directory(root/'handoff', selected), root/'handoff')

    def make_source(self, root):
        data = bytes(range(32))
        unpack_tiles(data).save(root / 'tiles.png')
        entry = {'name': 'assets/test.atlas', 'codec': 'indexed8', 'source': 'tiles.png',
                 'tiles': 1, 'columns': 16}
        write_json(root / 'manifest.json', {'schema': 1, 'entries': [entry]})
        return data, entry

    def test_pixel_edit_reaches_binary(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            data, entry = self.make_source(root)
            expected = decode_tiles(data, 1)
            compiled = list(pipeline.compiled_graphics(root))[0][1]
            self.assertEqual(compiled[16:], expected)
            image = pipeline.open_indices(root / 'tiles.png', (128, 8))
            image.putpixel((0, 0), 15)
            image.save(root / 'tiles.png')
            changed = list(pipeline.compiled_graphics(root))[0][1]
            self.assertEqual(changed[16], 15)
            self.assertEqual(changed[17:], expected[1:])
            self.assertNotEqual(pipeline.digest(changed), pipeline.digest(compiled))

    def test_invalid_image_mode_and_index(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            self.make_source(root)
            image = pipeline.open_indices(root / 'tiles.png', (128, 8))
            image.putpixel((0, 0), 16)
            image.save(root / 'tiles.png')
            with self.assertRaises(ValueError):
                list(pipeline.compiled_graphics(root))
            image.convert('RGB').save(root / 'tiles.png')
            with self.assertRaises(ValueError):
                list(pipeline.compiled_graphics(root))

    def test_duplicate_output_and_unknown_codec(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            _, entry = self.make_source(root)
            write_json(root / 'manifest.json', {'schema': 1, 'entries': [entry, entry]})
            with self.assertRaisesRegex(ValueError, 'Duplicate'):
                list(pipeline.compiled_graphics(root))
            for codec in ('packed4bpp', 'unknown'):
                entry['codec'] = codec
                write_json(root / 'manifest.json', {'schema': 1, 'entries': [entry]})
                with self.assertRaisesRegex(ValueError, 'Unknown codec'):
                    list(pipeline.compiled_graphics(root))

    def test_reference_pointers(self):
        value = {'a/b': ['assets/missing.bin', {'~file': 'assets/ok.bin'}], 'number': 23}
        self.assertEqual(list(pipeline.references(value)), [('/a~1b/0', 'assets/missing.bin'), ('/a~1b/1/~0file', 'assets/ok.bin')])

if __name__ == '__main__':
    unittest.main()
