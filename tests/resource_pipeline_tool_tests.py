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
from glyph_text import compile_interface_text
from resource_codecs import compile_interface_cells, compiled_documents, encode_tile_words, interface_cell


class PipelineTests(unittest.TestCase):
    def test_sprite_binding_ranges(self):
        from sprite_sheets import color_bindings
        row = dict(start=70, bank=5, first=1, count=15, foreground=False)
        transparent, colors = color_bindings(dict(transparent=19, rows=[row]))
        self.assertEqual(transparent, 19)
        self.assertEqual(colors[70], (256 + 5 * 16 + 1, False))
        self.assertEqual(colors[84], (256 + 5 * 16 + 15, False))
        for bad in (dict(start=19), dict(count=16), dict(bank=256), dict(foreground=1)):
            with self.assertRaises(ValueError):
                color_bindings(dict(transparent=19, rows=[{**row, **bad}]))
        with self.assertRaises(ValueError):
            color_bindings(dict(transparent=19, rows=[row, row]))

    def test_extended_scene_palette(self):
        from editable_assets import SceneAsset, scene_bundle
        from struct import unpack_from
        scene = SceneAsset(1, 1, (0, 0), (0, 0), 0, 0, [0] * 79 + [0xabcdef],
                           [0], [0], 1, bytes([15] * 64), [(0, 4, False, False, False)] * 16)
        data = scene_bundle(scene)
        self.assertEqual(unpack_from('<H', data, 24)[0], 80)
        self.assertEqual(unpack_from('<I', data, 36 + 79 * 4)[0], 0xabcdef)
        self.assertEqual(data[36 + 80 * 4 + 1 + 2], 4)
        scene.palette.pop()
        with self.assertRaises(ValueError):
            scene_bundle(scene)
        scene.palette = [0] * 64
        with self.assertRaises(ValueError):
            scene_bundle(scene)

    def test_all_tilemap_flags_roundtrip(self):
        for word in range(65536):
            self.assertEqual(encode_cell(decode_cell(word)), word)

    def test_tilemap_invalid_fields(self):
        for key, value in [('tile', -1), ('tile', 2048), ('tile', True), ('palette_bank', 4), ('flip_x', 1)]:
            cell = decode_cell(0)
            cell[key] = value
            with self.assertRaises(ValueError):
                encode_cell(cell)

    def test_interface_cells_publish_runtime_tuples(self):
        source = pipeline.ROOT / 'editable_assets/documents'
        interface = next(doc for name, doc in compiled_documents(source) if name == 'interface.json')
        self.assertEqual(interface['schema'], 2)
        self.assertEqual(interface['menu']['root_map'][0], [36, 0, False, False, False])
        self.assertEqual(interface['menu']['status'][0], [355, 0, False, False, False])
        self.assertEqual(interface['shop']['compare'][0], [427, 0, False, False, True])
        self.assertEqual(interface['battle']['meter_full'][-1], [543, 0, True, False, False])
        self.assertEqual(interface['treasure']['popup'][0], [1280, 2, False, False, True])
        self.assertEqual(set(interface['tactics']), {'icons', 'actions'})
        self.assertNotIn('packed_number_tile_base', interface['battle'])

    def test_interface_cell_validation(self):
        self.assertEqual(interface_cell({'tile': None}, 'cell'), [None, 0, False, False, False])
        self.assertEqual(interface_cell({'tile': 0}, 'cell'), [0, 0, False, False, False])
        for invalid in (0, [0, 0, False, False, False], {}, {'tile': True}, {'tile': -1}, {'tile': 2048},
                        {'tile': 0, 'palette_bank': True}, {'tile': 0, 'palette_bank': 4},
                        {'tile': 0, 'flip_x': 1}, {'tile': 0, 'fg': True}):
            with self.subTest(cell=invalid), self.assertRaisesRegex(ValueError, 'cell'):
                interface_cell(invalid, 'cell')

    def test_interface_tables_reject_obsolete_source(self):
        with self.assertRaisesRegex(ValueError, 'source interface schema 3'):
            compile_interface_text({'schema': 1}, {})
        path = pipeline.ROOT / 'editable_assets/documents/json/interface.json'
        changes = (
            ('menu', 'root_map', {'tile_words': []}, 'menu/root_map'),
            ('menu', 'root_map', [{'tile': 0}], 'menu/root_map'),
            ('tactics', 'scroll', [], 'tactics'),
            ('tactics', 'name_slots', [], 'tactics'),
            ('battle', 'packed_number_tile_base', 0, 'battle/packed_number_tile_base'),
        )
        for section, key, value, location in changes:
            with self.subTest(section=section, key=key), self.assertRaisesRegex(ValueError, location):
                document = pipeline.read_json(path)
                document[section][key] = value
                compile_interface_cells(document)

    def test_battle_banner_map_keeps_its_existing_codec(self):
        self.assertEqual(encode_tile_words({'map': [33024]}), {'map': [[256, 0, False, False, True]]})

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
