"""Character authoring: RGBA and PNG art packages, named definitions and data-driven trait performances."""
import copy
import hashlib
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from character_packages import compile_packages, read_source
from character_runtime import authored, normalize_npcs, read_world_motion, UNBOUND
from character_source import compile_character, validate_growth
from combat_compiler import validate_traits
from npc_art import compile_npc_art
from palette import pack_words
from resource_build import check_content
from resource_build_fixture import full_build

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'editable_assets'
MANIFEST = 'characters/packages.json'


def base_documents():
    names = ('battle_traits.json', 'interface.json', 'field.json', 'battle_art.json')
    documents = {name: json.loads((SOURCE / 'documents/json' / name).read_text(encoding='utf-8')) for name in names}
    documents['items.json'] = json.loads((SOURCE / 'items/items.json').read_text(encoding='utf-8'))
    documents['skills.json'] = json.loads((SOURCE / 'skills/skills.json').read_text(encoding='utf-8'))
    return documents


class CharacterPipelineTests(unittest.TestCase):
    def test_package_and_tactics_keep_sparse_ids_above_byte_boundaries(self):
        manifest = read_source(SOURCE, MANIFEST)
        package = next(row for row in manifest['packages'] if row['key'] == 'jiangwei')
        package.update(id=257, world_actor_id=128, battle_actor_id=256)
        source = read_source(SOURCE, package['definition'])
        source['initial']['tactics'] = [{'slot': slot, 'skill': identity}
                                       for slot, identity in enumerate((255, 256, 257))]
        documents = base_documents()
        skills = documents['skills.json']['skills']
        skills.extend({**skills[0], 'id': identity} for identity in (255, 256, 257))

        def read_fixture(root, name):
            if name == MANIFEST:
                return manifest
            if name == package['definition']:
                return source
            return read_source(root, name)

        with patch('character_packages.read_source', side_effect=read_fixture):
            files, _ = compile_packages(SOURCE, documents, {'font_glyphs.json': b'{"glyphs": {}}'})
        registry = json.loads(files['character_packages.json'])
        entry = next(row for row in registry['characters'] if row['id'] == 257)
        self.assertEqual((entry['world_actor_id'], entry['battle_actor_id']), (128, 256))
        initial = json.loads(files[entry['definition_file']])['initial']
        self.assertEqual(initial['tactic_slots'][:3], [255, 256, 257])

        skills.pop(-2)
        with self.assertRaisesRegex(ValueError, 'unknown skill ID 256'):
            compile_character(source, package, documents['skills.json'], documents['items.json'],
                              validate_traits(documents))

    def test_character_manifest_requires_package_owned_assets_and_png_frame_manifest(self):
        manifest = read_source(SOURCE, MANIFEST)
        legacy = {**manifest, 'schema': 3, 'presentations': {}}
        missing_source = copy.deepcopy(manifest)
        character = next(package for package in missing_source['packages'] if package['key'] == 'jiangwei')
        del character['assets']['source']
        legacy_format = copy.deepcopy(manifest)
        legacy_format['packages'][0]['assets']['format'] = 'rgba8'
        stray_gameplay = copy.deepcopy(manifest)
        stray_gameplay['packages'][0]['resources'] = {'battle': {'hit_kind': 0}}
        for declaration, message in ((legacy, 'schema 5'), (missing_source, 'jiangwei: invalid png_frames asset fields'),
                                     (legacy_format, 'unknown character image format'),
                                     (stray_gameplay, 'invalid character package fields')):
            with self.subTest(message=message):
                def read_manifest(root, name):
                    return declaration if name == MANIFEST else read_source(root, name)
                with patch('character_packages.read_source', side_effect=read_manifest):
                    with self.assertRaisesRegex(ValueError, message):
                        compile_packages(SOURCE, base_documents(), {})

    def test_manifest_is_an_art_manifest_and_definitions_own_the_rules(self):
        manifest = read_source(SOURCE, MANIFEST)
        self.assertEqual(manifest['schema'], 5)
        for package in manifest['packages']:
            self.assertTrue({'key', 'id', 'world_actor_id', 'battle_actor_id', 'definition'} <= set(package))
            self.assertFalse({'resources', 'presentation', 'trait_effects'} & set(package))
            if 'assets' in package:
                self.assertEqual(set(package['assets']), {'format', 'source'})
                self.assertEqual(package['assets']['format'], 'png_frames')
                self.assertEqual(set(package['battle']), {'hit_kind', 'finish_attack_clip'})
                self.assertEqual(set(package['ui']), {'battle_name_background', 'shop_spacing', 'record_spacing'})
            definition = read_source(SOURCE, package['definition'])
            self.assertEqual(definition['schema'], 3)
            self.assertNotRegex(json.dumps(definition), r'parameters_by_stat|base_level_1|name_resource|notifications|show_notice|palette_words')
            self.assertEqual(set(definition['growth']), {'shape', 'middle_level', 'tail_start_level', 'tail_width', 'stats'})
            self.assertEqual(set(definition['growth']['stats']), {'hp', 'mp', 'strength', 'defense', 'magic_defense', 'intelligence', 'speed'})
            self.assertTrue(all(type(binding['id']) is int and 'min_level' in binding for binding in definition['traits']))
            self.assertTrue(all(len(tactic) == 2 for tactic in definition['initial']['tactics']))

    def test_growth_and_special_progression_use_ordered_extended_levels(self):
        package = next(row for row in read_source(SOURCE, MANIFEST)['packages'] if row['key'] == 'jiangwei')
        source = read_source(SOURCE, package['definition'])
        documents = base_documents()
        trait_ids = validate_traits(documents)
        source['growth'].update(middle_level=100, tail_start_level=270)
        source['special_progression'] += [{'level_upper_bound': 1 << 32, 'skill': 85},
                                          {'level_upper_bound': (1 << 32) + 1, 'skill': 86}]
        compiled, _, progression, _ = compile_character(
            source, package, documents['skills.json'], documents['items.json'], trait_ids)
        self.assertEqual((compiled['growth']['middle_level'], compiled['growth']['tail_start_level']), (100, 270))
        self.assertEqual(progression, source['special_progression'])
        self.assertEqual(compiled['special_notifications'][-2:], [
            {'level': 100, 'special_name_index': 85},
            {'level': (1 << 32) + 1, 'special_name_index': 86},
        ])
        for middle, tail in ((15, 100), (270, 270), (270, 100), (100, 1 << 64)):
            with self.subTest(middle=middle, tail=tail), self.assertRaises(ValueError):
                validate_growth({**source['growth'], 'middle_level': middle, 'tail_start_level': tail})
        for bound in (99, (1 << 32), True, 1 << 64):
            invalid = copy.deepcopy(source)
            invalid['special_progression'][-1]['level_upper_bound'] = bound
            with self.subTest(bound=bound), self.assertRaises(ValueError):
                compile_character(invalid, package, documents['skills.json'], documents['items.json'], trait_ids)

    def test_missing_name_background_fails_check_and_compilation(self):
        path = MANIFEST
        manifest = read_source(SOURCE, path)
        character = next(package for package in manifest['packages'] if package['key'] == 'jiangwei')
        del character['ui']['battle_name_background']

        def read_without_background(root, name):
            return manifest if name == path else read_source(root, name)

        with patch('character_packages.read_source', side_effect=read_without_background):
            with self.assertRaisesRegex(ValueError, 'jiangwei/ui: invalid interface fields'):
                check_content(SOURCE)
            with self.assertRaisesRegex(ValueError, 'jiangwei/ui: invalid interface fields'):
                compile_packages(SOURCE, base_documents(), {})

    def test_original_flare_frames_include_visible_shared_art(self):
        for directory in sorted((SOURCE / 'characters/art').iterdir()):
            if not (directory / 'battle/manifest.json').is_file():
                continue
            with self.subTest(character=directory.name):
                manifest = json.loads((directory / 'battle/manifest.json').read_text(encoding='utf-8'))
                flare = [key for key, frame in manifest['frames'].items() if frame.get('name') == 'flare']
                if not flare:
                    continue
                visible = False
                for key in flare:
                    for part in manifest['frames'][key]['parts']:
                        image = Image.open(directory / part['file']).convert('RGBA')
                        if image.getchannel('A').getbbox() is not None:
                            visible = True
                self.assertTrue(visible, 'The flare frames carry no visible art')

    def test_character_hit_art_is_baked_true_colour(self):
        expected = {
            'liubei': {(182, 0, 0), (255, 0, 0), (255, 146, 36), (255, 255, 36)},
            'guanyu': {(182, 0, 0), (255, 0, 0), (255, 146, 36), (255, 255, 36)},
            'zhangfei': {(0, 36, 182), (36, 109, 255), (182, 182, 182), (255, 255, 255)},
            'kongming': {(0, 36, 182), (36, 109, 255), (182, 182, 182), (255, 255, 255)},
            'zhaoyun': {(182, 0, 0), (255, 0, 0), (255, 146, 36), (255, 255, 36)},
            'machao': {(182, 0, 0), (255, 0, 0), (255, 146, 36), (255, 255, 36)},
            'huangzhong': {(0, 36, 182), (36, 109, 255), (182, 182, 182), (255, 255, 255)},
        }
        for directory in sorted((SOURCE / 'characters/art').iterdir()):
            manifest_path = directory / 'battle/manifest.json'
            if not manifest_path.is_file():
                continue
            with self.subTest(character=directory.name):
                manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
                self.assertNotIn('palette', manifest['hit'])
                colors = set()
                for frame_id, _ticks in manifest['hit']['animation']['frames']:
                    for part in manifest['frames'][str(frame_id)]['parts']:
                        with Image.open(directory / part['file']) as image:
                            self.assertEqual(image.mode, 'RGBA')
                            pixels = image.convert('RGBA').tobytes()
                        for offset in range(0, len(pixels), 4):
                            if pixels[offset + 3]:
                                colors.add(tuple(pixels[offset:offset + 3]))
                self.assertTrue(colors)
                self.assertNotIn((0, 0, 0), colors)
                if directory.name in expected:
                    self.assertEqual(colors, expected[directory.name])

    def test_character_hit_art_rejects_palette_and_black_frames(self):
        manifest = read_source(SOURCE, MANIFEST)
        spec = copy.deepcopy(next(p['assets'] for p in manifest['packages'] if p['key'] == 'jiangwei'))
        selected = (SOURCE / spec['source']).resolve()
        with tempfile.TemporaryDirectory(prefix='hit-art-') as directory:
            source = Path(directory) / 'selected'; shutil.copytree(selected, source)
            manifest_path = source / 'battle/manifest.json'
            art = json.loads(manifest_path.read_text(encoding='utf-8'))
            art['hit']['palette'] = [[255, 255, 255]]
            manifest_path.write_text(json.dumps(art, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'hit/palette: character hit art must be true colour'):
                authored(source, 'characters/jiangwei', read_world_motion(SOURCE)['default'])

            del art['hit']['palette']
            manifest_path.write_text(json.dumps(art, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
            frame_id = art['hit']['animation']['frames'][0][0]
            part = art['frames'][str(frame_id)]['parts'][0]
            path = source / part['file']
            Image.new('RGBA', (part['width'], part['height']), (0, 0, 0, 255)).save(path)
            with self.assertRaisesRegex(ValueError, 'hit frame has no visible non-black colour'):
                authored(source, 'characters/jiangwei', read_world_motion(SOURCE)['default'])

            Image.new('P', (part['width'], part['height']), 1).save(path)
            with self.assertRaisesRegex(ValueError, 'character art must be a true colour PNG'):
                authored(source, 'characters/jiangwei', read_world_motion(SOURCE)['default'])

    def test_opaque_source_art_is_normalised_into_the_frame_box(self):
        manifest = read_source(SOURCE, MANIFEST)
        spec = copy.deepcopy(next(p['assets'] for p in manifest['packages'] if p['key'] == 'jiangwei'))
        selected = (SOURCE / spec['source']).resolve()
        with tempfile.TemporaryDirectory(prefix='opaque-source-') as directory:
            source = Path(directory) / 'selected'; shutil.copytree(selected, source)
            art = json.loads((source / 'battle/manifest.json').read_text(encoding='utf-8'))
            ko = next(key for key, frame in art['frames'].items() if frame.get('name') == 'ko')
            part = art['frames'][ko]['parts'][0]
            width, height = part['width'], part['height']
            drawing = Image.new('RGB', (width * 4, height * 4), (255, 255, 255))
            for y in range(height // 2 - 6, height // 2 + 6):
                for x in range(width // 2 - 12, width // 2 + 12):
                    drawing.paste((182, 0, 0), (x * 4, y * 4, x * 4 + 4, y * 4 + 4))
            drawing.save(source / part['file'])
            prefix = 'characters/jiangwei'
            files = authored(source, prefix, read_world_motion(SOURCE)['default'])
            descriptor = json.loads(files[prefix + '/battle.json'])
            entry = descriptor['frames'][ko]['parts'][0]
            self.assertEqual((entry['width'], entry['height']), (width, height))
            pixels = files[descriptor['pixels']]
            def pixel(x, y):
                offset = (entry['offset'] + y * entry['width'] + x) * 4
                return tuple(pixels[offset:offset + 4])
            self.assertEqual(pixel(0, 0), (0, 0, 0, 0))
            self.assertEqual(pixel(width // 2, height // 2), (182, 0, 0, 255))

    def test_full_rgba_world_battle_and_alpha_survive_compilation(self):
        manifest = read_source(SOURCE, MANIFEST)
        spec = copy.deepcopy(next(p['assets'] for p in manifest['packages'] if p['key'] == 'jiangwei'))
        selected = (SOURCE / spec['source']).resolve()
        with tempfile.TemporaryDirectory(prefix='rgba-source-') as directory:
            source = Path(directory) / 'selected'; shutil.copytree(selected, source)
            world = Image.open(source / 'world/frames/pose-00.png').convert('RGBA')
            for i in range(40): world.putpixel((i % 32, i // 32), (17 + i, 98, 203, 128))
            world.save(source / 'world/frames/pose-00.png')
            art = json.loads((source / 'battle/manifest.json').read_text(encoding='utf-8'))
            idle = next(key for key, frame in art['frames'].items() if frame.get('name') == 'idle')
            frame = source / art['frames'][idle]['parts'][0]['file']
            image = Image.open(frame).convert('RGBA'); image.putpixel((40, 20), (17, 98, 203, 128)); image.save(frame)
            prefix = 'characters/jiangwei'
            files = authored(source, prefix, read_world_motion(SOURCE)['default'])
            descriptor = json.loads(files[prefix + '/world.json']); part = descriptor['frames']['0']['parts'][0]
            self.assertEqual(files[descriptor['pixels']][part['offset'] * 4:part['offset'] * 4 + 4], bytes((17, 98, 203, 128)))
            self.assertNotIn('bindings', descriptor)
            descriptor = json.loads(files[prefix + '/battle.json']); part = descriptor['frames'][idle]['parts'][0]
            offset = (part['offset'] + 20 * part['width'] + 40) * 4
            self.assertEqual(files[descriptor['pixels']][offset:offset + 4], bytes((17, 98, 203, 128)))
            self.assertNotIn('bindings', descriptor)
            self.assertEqual(descriptor['clips'], art['clips'])

    def test_authored_world_motion_can_add_a_fifth_frame(self):
        manifest = read_source(SOURCE, MANIFEST)
        package = next(row for row in manifest['packages'] if row['key'] == 'jiangwei')
        motion = read_world_motion(SOURCE)
        extra = copy.deepcopy(motion['default'])
        extra['walk']['east'].append('17')
        extra['jump'] = '18'
        motion['characters']['jiangwei'] = extra
        with tempfile.TemporaryDirectory(prefix='world-motion-') as directory:
            root = Path(directory)
            source = root / 'character'
            shutil.copytree(SOURCE / package['assets']['source'], source)
            (root / 'actors').mkdir()
            (root / 'actors/world_motion.json').write_text(json.dumps(motion), encoding='utf-8')
            profile = read_world_motion(root)['characters']['jiangwei']
            prefix = 'characters/jiangwei'
            frames = source / 'world/frames'
            with self.assertRaisesRegex(ValueError, 'missing declared world motion frame 17'):
                authored(source, prefix, profile)
            shutil.copy2(frames / 'pose-13.png', frames / 'pose-17.png')
            shutil.copy2(frames / 'pose-16.png', frames / 'pose-18.png')
            files = authored(source, prefix, profile)
            descriptor = json.loads(files[prefix + '/world.json'])
            self.assertEqual(set(descriptor['frames']), {*map(str, range(16)), '17', '18'})

    def test_authored_npc_art_is_published_without_legacy_bindings(self):
        products = compile_npc_art(SOURCE)
        for identity in ('32', '33', '34'):
            descriptor = json.loads(products[f'npcs/{identity}/world.json'])
            self.assertNotIn('bindings', descriptor)
            self.assertEqual(set(descriptor['frames']), {str(frame) for frame in range(16)})
            self.assertEqual(len(products[descriptor['pixels']]), 16 * 32 * 32 * 4)
        collision = dict(products)
        collision['source/world/sheets/33.atlas'] = bytes(16 + 16 * 16 * 64)
        with self.assertRaisesRegex(ValueError, 'both a legacy actor sheet and authored art'):
            normalize_npcs(collision)

    def test_trait_performances_follow_their_character_definition(self):
        files = full_build(SOURCE)
        registry = json.loads(files['character_packages.json'])
        self.assertNotIn('source_dependencies', registry)
        self.assertEqual(registry.get('status_icons'), 'assets/battle/trait_status_icons.json')
        for presentation in registry['presentations'].values():
            ui = presentation['ui']
            self.assertEqual(set(ui) - {'format', 'file', 'name_glyphs', 'battle_name_background',
                                        'shop_spacing', 'record_spacing'}, set())
        icon_desc = json.loads(files['assets/battle/trait_status_icons.json'])
        self.assertEqual(set(icon_desc['frames']), {'feng', 'po'})
        for key in ('feng', 'po'):
            self.assertEqual(icon_desc['frames'][key]['parts'][0]['height'], 18)
        # Every performance key is a trait bound in the same definition file.
        for entry in registry['characters']:
            definition = json.loads(files[entry['definition_file']])
            effects = registry['presentations'][entry['presentation']]['battle'].get('trait_effects', {})
            self.assertTrue(set(effects) <= {str(binding['id']) for binding in definition['traits']})
        # The shipped Jiang Wei performances pack colors as 0xRRGGBB values.
        shipped = registry['presentations']['jiangwei']['battle']['trait_effects']
        self.assertEqual(shipped['15']['weapon_recolor']['element_palettes'], {
            'ice': [0xff9224, 0xffdb6d, 0xffffb6], 'earth': [0x496dff, 0x92b6ff, 0xdbffff],
            'thunder': [0xffff49, 0xffff92, 0xffffdb], 'wind': [0x49db49, 0x6dff6d, 0xffffdb],
            'fire': [0xdbb624, 0xdbdb49, 0xffdb92]})
        self.assertEqual(shipped['15']['overlay_burst']['palette'], [0xffff92, 0xffffff])
        self.assertEqual(shipped['16']['target_flash']['color'], 0xffffff)

        documents = base_documents()
        base_files = {k: v for k, v in files.items()
                      if not k.startswith(('characters/', 'character_packages.json', 'npcs/world-motion.json',
                                           'assets/battle/trait_status_icons'))}

        def run_with_performance(char_key, trait_id, performance):
            edited = read_source(SOURCE, f'characters/{char_key}.json')
            binding = next((row for row in edited['traits'] if row['id'] == trait_id), None)
            if binding is None:
                # Swap a bound trait for one this character does not own; two bindings is the limit.
                edited['traits'][0] = {'id': trait_id, 'min_level': 1, 'performance': performance}
            else:
                binding['performance'] = performance
            def fake_read(root, name):
                return edited if name == f'characters/{char_key}.json' else read_source(root, name)
            with patch('character_packages.read_source', side_effect=fake_read):
                return compile_packages(SOURCE, copy.deepcopy(documents), base_files)

        white, gold = [255, 255, 255], [255, 219, 0]
        # Zhang Fei (trait 6): colors are RGB triples in the source and packed words in the registry.
        additions, _ = run_with_performance('zhangfei', 6, {
            'charge_ring': {'pause_frames': 6, 'color': gold, 'radius_start': 14, 'radius_end': 4},
            'spark_burst': {'delay_frames': 9, 'duration_frames': 8, 'frames': [22, 23], 'crop_rect': [0, 0, 32, 32],
                            'colors': [white, gold], 'kill_colors': [white, [0, 36, 109]]},
            'dual_popup': {'delay_frames': 9, 'offset_x': 6, 'offset_y': -12},
        })
        compiled = json.loads(additions['character_packages.json'])
        zhangfei = compiled['presentations']['zhangfei']['battle']['trait_effects']['6']
        self.assertEqual(zhangfei['charge_ring']['color'], 0xffdb00)
        self.assertEqual(zhangfei['spark_burst']['source_frames'], [22, 23])
        self.assertEqual(zhangfei['spark_burst']['normal_palette'], [0xffffff, 0xffdb00])

        # Jiang Wei (trait 15): frames are named and element palettes are keyed by element name.
        additions_jw, _ = run_with_performance('jiangwei', 15, {
            'weapon_recolor': {'crop_rect': [40, 14, 7, 36], 'colors': {'fire': [[73, 109, 109], [255, 219, 0]]}},
            'overlay_burst': {'kind': 'impact_tint', 'duration_frames': 8, 'colors': [[255, 219, 0]], 'frames': ['impact-01', 'impact-02']},
        })
        jiangwei = json.loads(additions_jw['character_packages.json'])['presentations']['jiangwei']['battle']['trait_effects']['15']
        self.assertEqual(jiangwei['weapon_recolor']['element_palettes'], {'fire': [0x496d6d, 0xffdb00]})
        self.assertTrue(all(isinstance(fid, int) for fid in jiangwei['overlay_burst']['frames']))

        # A definition may bind any defined non-boss trait; unknown and boss-only traits are rejected.
        invalid_cases = (
            ('liubei', 999, {'silent': True}, 'unknown battle trait 999'),
            ('zhangfei', 6, {'combo_clip': {'frames': [[9999, 4]], 'signals': []}}, 'unknown battle frame ID'),
            ('zhangfei', 6, {'combo_clip': {'frames': [[22, 0]], 'signals': []}}, 'expected integer in 1..255'),
            ('zhangfei', 6, {'spark_burst': {'delay_frames': 9, 'duration_frames': 8, 'frames': [22], 'crop_rect': [0, 0, 0, 10],
                                             'colors': [white], 'kill_colors': [white]}}, 'crop size'),
            ('zhangfei', 6, {'charge_ring': {'pause_frames': 6, 'color': [256, 2, 3], 'radius_start': 14, 'radius_end': 4}},
             'outside 0..255'),
            ('kongming', 8, {'status_icon': {'icon': 'unknown'}}, 'unknown status icon'),
            ('zhaoyun', 10, {'guard_leap': {'windup_frame': 20, 'approach_frames': [34], 'guard_frame': 41,
                                            'counter_frames': [[20, 3]], 'retreat_frames': [30], 'durations_by_distance': [14, 18, 22],
                                            'show_notice': True}}, 'invalid fields'),
            ('machao', 13, {'dash': {'frames': 7, 'step_x': 4, 'afterimage': {'layers': 2, 'lag_frames': 2, 'alphas': [180, 120],
                                                                               'fade_frames': 6, 'tint_rgb': [255, 255]}}},
             'tint_rgb'),
        )
        for char_key, trait_id, payload, message in invalid_cases:
            with self.subTest(message=message):
                with self.assertRaisesRegex(ValueError, message):
                    run_with_performance(char_key, trait_id, payload)


if __name__=='__main__':unittest.main()
