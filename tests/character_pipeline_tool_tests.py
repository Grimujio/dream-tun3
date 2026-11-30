"""RGBA authoring accepts full-color PNGs, independent of the original tile codecs."""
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
from character_runtime import authored, compose_flare, UNBOUND
from resource_build import check_content
from resource_pipeline import open_indices, pack_tiles


class CharacterPipelineTests(unittest.TestCase):
    def test_character_manifest_requires_package_owned_assets_and_png_frame_manifest(self):
        source = Path(__file__).resolve().parents[1] / 'editable_assets'
        manifest = read_source(source, 'characters/packages.json')
        legacy = {**manifest, 'schema': 2, 'presentations': {}}
        missing_frames = copy.deepcopy(manifest)
        character = next(package for package in missing_frames['packages'] if package['key'] == 'jiangwei')
        del character['assets']['native_frames']
        for declaration, message in ((legacy, 'schema 3'), (missing_frames, 'jiangwei: PNG assets require native_frames')):
            with self.subTest(message=message):
                def read_manifest(root, name):
                    return declaration if name == 'characters/packages.json' else read_source(root, name)
                with patch('character_packages.read_source', side_effect=read_manifest):
                    with self.assertRaisesRegex(ValueError, message):
                        compile_packages(source, {}, {})

    def test_missing_name_background_fails_check_and_compilation(self):
        source = Path(__file__).resolve().parents[1] / 'editable_assets'
        path = 'characters/packages.json'
        manifest = read_source(source, path)
        character = next(package for package in manifest['packages'] if package['key'] == 'jiangwei')
        del character['resources']['ui']['battle_name_background']

        def read_without_background(root, name):
            return manifest if name == path else read_source(root, name)

        with patch('character_packages.read_source', side_effect=read_without_background):
            with self.assertRaisesRegex(ValueError, 'jiangwei/ui/battle_name_background'):
                check_content(source)
            with self.assertRaisesRegex(ValueError, 'jiangwei/ui/battle_name_background'):
                compile_packages(source, {}, {})

    def test_original_flare_frames_include_visible_shared_art(self):
        source = Path(__file__).resolve().parents[1] / 'editable_assets'
        art = json.loads((source / 'documents/json/original_battle_art.json').read_text(encoding='utf-8'))
        bank = art['banks'][art['skill_effects']['85']['tiles']]['file']
        image = open_indices(source / 'graphics/battle/effect-185402-00.png', (128, 56))
        files = {bank: pack_tiles(image, art['banks'][art['skill_effects']['85']['tiles']]['bytes'] // 32, 16)}
        for directory in sorted((source / 'characters/raster').iterdir()):
            with self.subTest(character=directory.name):
                descriptor = json.loads((directory / 'battle.json').read_text(encoding='utf-8'))
                source_pixels = (directory / 'battle.rgba').read_bytes()
                source_roles = (directory / 'battle.roles').read_bytes()
                pixels, roles = compose_flare(descriptor, source_pixels, source_roles, art, files)
                first_frame = descriptor['frames'][str(descriptor['clips']['flare']['frames'][0][0])]
                flame = first_frame['parts'][0]
                begin = flame['offset']
                end = begin + flame['width'] * flame['height']
                visible = [index for index in range(begin, end) if pixels[index * 4 + 3]]
                self.assertTrue(visible)
                self.assertTrue(all(305 <= int.from_bytes(roles[i * 2:i * 2 + 2], 'big') <= 319 for i in visible))
                self.assertEqual(pixels[:begin * 4], source_pixels[:begin * 4])
                self.assertEqual(len(pixels), len(source_pixels))

    def test_full_rgba_world_battle_and_alpha_survive_compilation(self):
        root=Path(__file__).resolve().parents[1]
        manifest=json.loads((root/'editable_assets/characters/packages.json').read_text(encoding='utf-8'))
        spec=copy.deepcopy(next(p['assets'] for p in manifest['packages'] if p['key']=='jiangwei'))
        selected=(root/'editable_assets'/spec['source']).resolve()
        shared=json.loads((root/'editable_assets/documents/json/original_battle_art.json').read_text(encoding='utf-8'))['party_palette']
        with tempfile.TemporaryDirectory(prefix='rgba-source-') as directory:
            source=Path(directory)/'selected';shutil.copytree(selected,source)
            world=Image.open(source/'world/frames/pose-00.png').convert('RGBA')
            for i in range(40):world.putpixel((i%32,i//32),(17+i,98,203,128))
            world.save(source/'world/frames/pose-00.png')
            native=json.loads((source/spec['native_frames']).read_text(encoding='utf-8'))
            frame=(source/spec['native_frames']).parent/native['frames']['idle']['file']
            image=Image.open(frame).convert('RGBA');image.putpixel((40,20),(17,98,203,128));image.save(frame)
            native['frames']['idle']['sha256']=hashlib.sha256(frame.read_bytes()).hexdigest()
            (source/spec['native_frames']).write_text(json.dumps(native),encoding='utf-8')
            prefix='characters/jiangwei'
            files,_=authored(source,spec,list(shared),prefix)
            descriptor=json.loads(files[prefix+'/world.json']);part=descriptor['frames']['0']['parts'][0]
            self.assertEqual(files[descriptor['pixels']][part['offset']*4:part['offset']*4+4],bytes((17,98,203,128)))
            self.assertEqual(int.from_bytes(files[descriptor['bindings']][:2],'big'),UNBOUND)
            descriptor=json.loads(files[prefix+'/battle.json']);part=descriptor['frames'][str(spec['frame_base'])]['parts'][0]
            offset=(part['offset']+20*96+40)*4
            self.assertEqual(files[descriptor['pixels']][offset:offset+4],bytes((17,98,203,128)))
            self.assertEqual(set(descriptor['clips'])-{'attack_sound'},set(json.loads((source/'battle/manifest.json').read_text(encoding='utf-8'))['actions'])-set(spec['exclude_actions']))

    def test_trait_effects_validation_and_status_icons_compilation(self):
        from resource_build import build
        source = Path(__file__).resolve().parents[1] / 'editable_assets'
        files = build(source)
        registry = json.loads(files['character_packages.json'])
        self.assertEqual(registry.get('status_icons'), 'assets/battle/trait_status_icons.json')
        icon_desc = json.loads(files['assets/battle/trait_status_icons.json'])
        self.assertEqual(set(icon_desc['frames']), {'feng', 'po'})
        for key in ('feng', 'po'):
            self.assertEqual(icon_desc['frames'][key]['parts'][0]['height'], 18)

        manifest = read_source(source, 'characters/packages.json')
        documents = {
            'battle_traits.json': json.loads((source / 'documents/json/battle_traits.json').read_text(encoding='utf-8')),
            'items.json': json.loads((source / 'items/items.json').read_text(encoding='utf-8')),
            'skills.json': json.loads((source / 'skills/skills.json').read_text(encoding='utf-8')),
            'original_battle_art.json': json.loads((source / 'documents/json/original_battle_art.json').read_text(encoding='utf-8')),
            'original_field.json': json.loads((source / 'documents/json/original_field.json').read_text(encoding='utf-8')),
            'original_interface.json': json.loads((source / 'documents/json/original_interface.json').read_text(encoding='utf-8')),
        }

        base_files = {k: v for k, v in files.items()
                      if not k.startswith(('characters/', 'character_packages.json',
                                           'assets/battle/trait_status_icons', 'assets/shared_party_palette.json'))}

        def run_with_trait_effects(char_key, trait_effects):
            edited = copy.deepcopy(manifest)
            pkg = next(p for p in edited['packages'] if p['key'] == char_key)
            pkg['resources']['battle']['trait_effects'] = trait_effects
            def fake_read(root, name):
                return edited if name == 'characters/packages.json' else read_source(root, name)
            with patch('character_packages.read_source', side_effect=fake_read):
                return compile_packages(source, copy.deepcopy(documents), base_files)

        # Valid config on Zhang Fei (trait 6) and Jiang Wei (trait 15 with frame name resolution)
        additions, _ = run_with_trait_effects('zhangfei', {
            '6': {
                'charge_ring': {'pause_frames': 6, 'color': 0x6ae, 'radius_start': 14, 'radius_end': 4},
                'spark_burst': {
                    'delay_frames': 9, 'duration_frames': 8,
                    'source_frames': [22, 23], 'crop_rect': [0, 0, 32, 32],
                    'normal_palette': [0xeee, 0xe84], 'kill_palette': [0xeee, 0x0ce],
                },
                'dual_popup': {'delay_frames': 9, 'offset_x': 6, 'offset_y': -12},
            }
        })
        compiled_reg = json.loads(additions['character_packages.json'])
        self.assertIn('6', compiled_reg['presentations']['original:3']['battle']['trait_effects'])

        additions_jw, _ = run_with_trait_effects('jiangwei', {
            '15': {
                'weapon_recolor': {'crop_rect': [40, 14, 7, 36], 'element_palettes': {'1': [0x24e, 0x4ae]}},
                'overlay_burst': {'kind': 'impact_tint', 'duration_frames': 8, 'palette': [0x4ae], 'frames': ['impact-01', 'impact-02']},
            }
        })
        jw_vfx = json.loads(additions_jw['character_packages.json'])['presentations']['jiangwei']['battle']['trait_effects']['15']
        self.assertTrue(all(isinstance(fid, int) for fid in jw_vfx['overlay_burst']['frames']))

        invalid_cases = (
            ('liubei', {'999': {'silent': True}}, 'unknown trait ID'),
            ('liubei', {'3': {'silent': True}}, 'not bound to character'),
            ('zhangfei', {'6': {'combo_clip': {'frames': [[9999, 4]], 'signals': []}}}, 'unknown battle frame ID'),
            ('zhangfei', {'6': {'combo_clip': {'frames': [[22, 0]], 'signals': []}}}, 'expected integer in 1..255'),
            ('zhangfei', {'6': {'spark_burst': {
                'delay_frames': 9, 'duration_frames': 8, 'source_frames': [22],
                'crop_rect': [0, 0, 0, 10], 'normal_palette': [0xeee], 'kill_palette': [0xeee]
            }}}, 'crop size'),
            ('zhangfei', {'6': {'charge_ring': {'pause_frames': 6, 'color': 0xfff, 'radius_start': 14, 'radius_end': 4}}}, '12-bit MD palette word'),
            ('kongming', {'8': {'status_icon': {'icon': 'unknown'}}}, 'unknown status icon'),
        )
        for char_key, payload, msg in invalid_cases:
            with self.subTest(msg=msg):
                with self.assertRaisesRegex(ValueError, msg):
                    run_with_trait_effects(char_key, payload)


if __name__=='__main__':unittest.main()
