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
from character_runtime import authored, UNBOUND
from combat_compiler import validate_traits
from palette import pack_words
from resource_build import check_content

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'editable_assets'
MANIFEST = 'characters/packages.json'


def base_documents():
    names = ('battle_traits.json', 'original_interface.json', 'original_field.json', 'original_battle_art.json')
    documents = {name: json.loads((SOURCE / 'documents/json' / name).read_text(encoding='utf-8')) for name in names}
    documents['items.json'] = json.loads((SOURCE / 'items/items.json').read_text(encoding='utf-8'))
    documents['skills.json'] = json.loads((SOURCE / 'skills/skills.json').read_text(encoding='utf-8'))
    return documents


class CharacterPipelineTests(unittest.TestCase):
    def test_character_manifest_requires_package_owned_assets_and_png_frame_manifest(self):
        manifest = read_source(SOURCE, MANIFEST)
        legacy = {**manifest, 'schema': 3, 'presentations': {}}
        missing_frames = copy.deepcopy(manifest)
        character = next(package for package in missing_frames['packages'] if package['key'] == 'jiangwei')
        del character['assets']['native_frames']
        stray_gameplay = copy.deepcopy(manifest)
        stray_gameplay['packages'][0]['resources'] = {'battle': {'hit_kind': 0}}
        for declaration, message in ((legacy, 'schema 4'), (missing_frames, 'jiangwei: PNG assets require native_frames'),
                                     (stray_gameplay, 'invalid character package fields')):
            with self.subTest(message=message):
                def read_manifest(root, name):
                    return declaration if name == MANIFEST else read_source(root, name)
                with patch('character_packages.read_source', side_effect=read_manifest):
                    with self.assertRaisesRegex(ValueError, message):
                        compile_packages(SOURCE, base_documents(), {})

    def test_manifest_is_an_art_manifest_and_definitions_own_the_rules(self):
        manifest = read_source(SOURCE, MANIFEST)
        self.assertEqual(manifest['schema'], 4)
        for package in manifest['packages']:
            self.assertTrue({'key', 'id', 'world_actor_id', 'battle_actor_id', 'definition'} <= set(package))
            self.assertFalse({'resources', 'presentation', 'trait_effects'} & set(package))
            if 'assets' in package:
                self.assertEqual(set(package['battle']), {'hit_kind', 'finish_attack_clip'})
                self.assertEqual(set(package['ui']), {'glyph_tiles', 'battle_name_background', 'shop_spacing', 'record_spacing'})
            definition = read_source(SOURCE, package['definition'])
            self.assertEqual(definition['schema'], 3)
            self.assertNotRegex(json.dumps(definition), r'parameters_by_stat|base_level_1|name_resource|notifications|show_notice|palette_words')
            self.assertEqual(set(definition['growth']), {'shape', 'middle_level', 'tail_start_level', 'tail_width', 'stats'})
            self.assertEqual(set(definition['growth']['stats']), {'hp', 'mp', 'strength', 'defense', 'intelligence', 'speed'})
            self.assertTrue(all(type(binding['id']) is int and 'min_level' in binding for binding in definition['traits']))
            self.assertTrue(all(len(tactic) == 2 for tactic in definition['initial']['tactics']))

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
        for directory in sorted((SOURCE / 'characters/raster').iterdir()):
            with self.subTest(character=directory.name):
                descriptor = json.loads((directory / 'battle.json').read_text(encoding='utf-8'))
                pixels = (directory / 'battle.rgba').read_bytes()
                roles = (directory / 'battle.roles').read_bytes()
                first_frame = descriptor['frames'][str(descriptor['clips']['flare']['frames'][0][0])]
                flame = first_frame['parts'][0]
                begin = flame['offset']
                end = begin + flame['width'] * flame['height']
                visible = [index for index in range(begin, end) if pixels[index * 4 + 3]]
                self.assertTrue(visible)
                self.assertTrue(all(305 <= int.from_bytes(roles[i * 2:i * 2 + 2], 'big') <= 319 for i in visible))

    def test_full_rgba_world_battle_and_alpha_survive_compilation(self):
        manifest = read_source(SOURCE, MANIFEST)
        spec = copy.deepcopy(next(p['assets'] for p in manifest['packages'] if p['key'] == 'jiangwei'))
        selected = (SOURCE / spec['source']).resolve()
        shared = json.loads((SOURCE / 'documents/json/original_battle_art.json').read_text(encoding='utf-8'))['party_palette']
        # The authored palette travels as RGB; the compiler packs it into the runtime palette words,
        # which must stay the words the game has always shown for Jiang Wei.
        self.assertEqual(spec['palette'][0], [0, 0, 0])
        self.assertEqual(pack_words(spec['palette'], 'palette'), [
            0, 0, 546, 582, 1164, 2254, 3310, 32, 96, 166, 2054, 1026, 10, 650, 3822, 550,
            1568, 2146, 3238, 654, 2766, 74, 2056])
        with tempfile.TemporaryDirectory(prefix='rgba-source-') as directory:
            source = Path(directory) / 'selected'; shutil.copytree(selected, source)
            world = Image.open(source / 'world/frames/pose-00.png').convert('RGBA')
            for i in range(40): world.putpixel((i % 32, i // 32), (17 + i, 98, 203, 128))
            world.save(source / 'world/frames/pose-00.png')
            native = json.loads((source / spec['native_frames']).read_text(encoding='utf-8'))
            frame = (source / spec['native_frames']).parent / native['frames']['idle']['file']
            image = Image.open(frame).convert('RGBA'); image.putpixel((40, 20), (17, 98, 203, 128)); image.save(frame)
            native['frames']['idle']['sha256'] = hashlib.sha256(frame.read_bytes()).hexdigest()
            (source / spec['native_frames']).write_text(json.dumps(native), encoding='utf-8')
            prefix = 'characters/jiangwei'
            files, _ = authored(source, spec, pack_words(spec['palette'], 'palette'), list(shared), prefix)
            descriptor = json.loads(files[prefix + '/world.json']); part = descriptor['frames']['0']['parts'][0]
            self.assertEqual(files[descriptor['pixels']][part['offset'] * 4:part['offset'] * 4 + 4], bytes((17, 98, 203, 128)))
            self.assertEqual(int.from_bytes(files[descriptor['bindings']][:2], 'big'), UNBOUND)
            descriptor = json.loads(files[prefix + '/battle.json']); part = descriptor['frames'][str(spec['frame_base'])]['parts'][0]
            offset = (part['offset'] + 20 * 96 + 40) * 4
            self.assertEqual(files[descriptor['pixels']][offset:offset + 4], bytes((17, 98, 203, 128)))
            self.assertEqual(set(descriptor['clips']) - {'attack_sound'}, set(json.loads((source / 'battle/manifest.json').read_text(encoding='utf-8'))['actions']) - set(spec['exclude_actions']))

    def test_trait_performances_follow_their_character_definition(self):
        from resource_build import build
        files = build(SOURCE)
        registry = json.loads(files['character_packages.json'])
        self.assertEqual(registry.get('status_icons'), 'assets/battle/trait_status_icons.json')
        icon_desc = json.loads(files['assets/battle/trait_status_icons.json'])
        self.assertEqual(set(icon_desc['frames']), {'feng', 'po'})
        for key in ('feng', 'po'):
            self.assertEqual(icon_desc['frames'][key]['parts'][0]['height'], 18)
        # Every performance key is a trait bound in the same definition file.
        for entry in registry['characters']:
            definition = json.loads(files[entry['definition_file']])
            effects = registry['presentations'][entry['presentation']]['battle'].get('trait_effects', {})
            self.assertTrue(set(effects) <= {str(binding['id']) for binding in definition['traits']})
        # The shipped Jiang Wei performances pack to the palette words the game has always used.
        shipped = registry['presentations']['jiangwei']['battle']['trait_effects']
        self.assertEqual(shipped['15']['weapon_recolor']['element_palettes'], {
            'ice': [654, 1742, 2798], 'earth': [3684, 3752, 3820], 'thunder': [1262, 2286, 3310],
            'wind': [1220, 1766, 3310], 'fire': [684, 1228, 2254]})
        self.assertEqual(shipped['15']['overlay_burst']['palette'], [2286, 3822])
        self.assertEqual(shipped['16']['target_flash']['color'], 3822)

        documents = base_documents()
        base_files = {k: v for k, v in files.items()
                      if not k.startswith(('characters/', 'character_packages.json',
                                           'assets/battle/trait_status_icons', 'assets/shared_party_palette.json'))}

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
        self.assertEqual(zhangfei['charge_ring']['color'], 0xce)
        self.assertEqual(zhangfei['spark_burst']['source_frames'], [22, 23])
        self.assertEqual(zhangfei['spark_burst']['normal_palette'], [0xeee, 0xce])

        # Jiang Wei (trait 15): frames are named and element palettes are keyed by element name.
        additions_jw, _ = run_with_performance('jiangwei', 15, {
            'weapon_recolor': {'crop_rect': [40, 14, 7, 36], 'colors': {'fire': [[73, 109, 109], [255, 219, 0]]}},
            'overlay_burst': {'kind': 'impact_tint', 'duration_frames': 8, 'colors': [[255, 219, 0]], 'frames': ['impact-01', 'impact-02']},
        })
        jiangwei = json.loads(additions_jw['character_packages.json'])['presentations']['jiangwei']['battle']['trait_effects']['15']
        self.assertEqual(jiangwei['weapon_recolor']['element_palettes'], {'fire': [0x664, 0xce]})
        self.assertTrue(all(isinstance(fid, int) for fid in jiangwei['overlay_burst']['frames']))

        # A definition may bind any defined non-boss trait; unknown and boss-only traits are rejected.
        invalid_cases = (
            ('liubei', 999, {'silent': True}, 'unknown battle trait 999'),
            ('zhangfei', 6, {'combo_clip': {'frames': [[9999, 4]], 'signals': []}}, 'unknown battle frame ID'),
            ('zhangfei', 6, {'combo_clip': {'frames': [[22, 0]], 'signals': []}}, 'expected integer in 1..255'),
            ('zhangfei', 6, {'spark_burst': {'delay_frames': 9, 'duration_frames': 8, 'frames': [22], 'crop_rect': [0, 0, 0, 10],
                                             'colors': [white], 'kill_colors': [white]}}, 'crop size'),
            ('zhangfei', 6, {'charge_ring': {'pause_frames': 6, 'color': [1, 2, 3], 'radius_start': 14, 'radius_end': 4}},
             'not one of'),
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
