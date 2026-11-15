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
from character_runtime import authored, UNBOUND


class CharacterPipelineTests(unittest.TestCase):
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
