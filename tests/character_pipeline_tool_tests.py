"""RGBA authoring accepts full-color PNGs, independent of the original tile codecs."""
import copy
import hashlib
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from character_runtime import authored, compose_flare, UNBOUND
from resource_pipeline import open_indices, pack_tiles


class CharacterPipelineTests(unittest.TestCase):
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
            files,_=authored(source,spec,list(shared));prefix=spec['output']
            descriptor=json.loads(files[prefix+'/world.json']);part=descriptor['frames']['0']['parts'][0]
            self.assertEqual(files[descriptor['pixels']][part['offset']*4:part['offset']*4+4],bytes((17,98,203,128)))
            self.assertEqual(int.from_bytes(files[descriptor['bindings']][:2],'big'),UNBOUND)
            descriptor=json.loads(files[prefix+'/battle.json']);part=descriptor['frames'][str(spec['frame_base'])]['parts'][0]
            offset=(part['offset']+20*96+40)*4
            self.assertEqual(files[descriptor['pixels']][offset:offset+4],bytes((17,98,203,128)))
            self.assertEqual(set(descriptor['clips'])-{'attack_sound'},set(json.loads((source/'battle/manifest.json').read_text(encoding='utf-8'))['actions'])-set(spec['exclude_actions']))


if __name__=='__main__':unittest.main()
