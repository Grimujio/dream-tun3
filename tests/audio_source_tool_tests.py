"""Editable music pack: declarations, WAVs and their loop points."""
import io
import json
import sys
import tempfile
import unittest
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from music_assets import compile_music, validate_music, validate_music_wav
from sfx_tool_tests import wav_tone


def declarations(tracks=(('0000.wav', 0), ('0001.wav', 4))):
    return {'schema': 1, 'tracks': [
        {'command': index, 'loop_frame': loop, 'file': name}
        for index, (name, loop) in enumerate(tracks)]}


class MusicSourceTests(unittest.TestCase):
    def write_pack(self, source, document, tones):
        source.mkdir(parents=True)
        (source / 'music.json').write_text(json.dumps(document), encoding='utf-8')
        for name, tone in tones.items():
            (source / name).write_bytes(tone)

    def test_music_pack_compiles_byte_for_byte(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'music'
            tones = {'0000.wav': wav_tone(channels=2), '0001.wav': wav_tone(channels=2, width=1, rate=22050, frames=4000)}
            self.write_pack(source, declarations(), tones)
            compiled, document = compile_music(source)
            self.assertEqual(compiled, {f'assets/audio/{name}': tone for name, tone in tones.items()})
            self.assertEqual(document, declarations())

    def test_invalid_wav_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'music'
            self.write_pack(source, declarations(), {'0000.wav': b'not a wave file', '0001.wav': wav_tone()})
            with self.assertRaisesRegex(ValueError, r'0000\.wav: invalid WAV file'):
                compile_music(source)

    def test_loop_frame_outside_the_file_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'music'
            self.write_pack(source, declarations((('0000.wav', 10),)), {'0000.wav': wav_tone()})
            with self.assertRaisesRegex(ValueError, r'0000\.wav: loop frame 10 is outside its 400 frames'):
                compile_music(source)
        # The bound is the file's own sample rate: 10 frames of a 22050 Hz file are 3675 samples.
        validate_music_wav(wav_tone(rate=22050, frames=4000), 10, 'tone.wav')
        with self.assertRaisesRegex(ValueError, 'outside'):
            validate_music_wav(wav_tone(rate=22050, frames=4000), 11, 'tone.wav')

    def test_unreferenced_wav_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'music'
            self.write_pack(source, declarations((('0000.wav', 0),)),
                            {'0000.wav': wav_tone(), 'extra.wav': wav_tone()})
            with self.assertRaisesRegex(ValueError, r"unreferenced WAV files \['extra.wav'\]"):
                compile_music(source)

    def test_declaration_errors_name_their_location(self):
        cases = (
            ('schema', lambda doc: doc.update(schema=2), 'music.json: expected schema 1'),
            ('fields', lambda doc: doc['tracks'][0].pop('loop_frame'), 'tracks/0: expected command, loop_frame and file only'),
            ('command', lambda doc: doc['tracks'][1].update(command=0), 'tracks/1/command: invalid or duplicate music ID'),
            ('command range', lambda doc: doc['tracks'][0].update(command=40000), 'tracks/0/command: invalid or duplicate'),
            ('loop', lambda doc: doc['tracks'][0].update(loop_frame=-1), 'tracks/0/loop_frame: expected a frame index'),
            ('path', lambda doc: doc['tracks'][0].update(file='assets/music/0000.wav'), 'tracks/0/file: expected a unique'),
            ('suffix', lambda doc: doc['tracks'][0].update(file='assets/audio/0000.ogg'), 'tracks/0/file: expected a unique'),
            ('file duplicate', lambda doc: doc['tracks'][1].update(file='assets/audio/0000.wav'), 'tracks/1/file: expected a unique'),
        )
        for label, change, pattern in cases:
            with self.subTest(label=label):
                doc = declarations()
                change(doc)
                with self.assertRaisesRegex(ValueError, pattern):
                    validate_music(doc)
        with self.assertRaisesRegex(ValueError, 'nonempty tracks list'):
            validate_music({'schema': 1, 'tracks': []})

    def test_current_pack_is_stereo_44k_with_inside_loop_frames(self):
        source = Path(__file__).resolve().parents[1] / 'editable_assets/music'
        document = json.loads((source / 'music.json').read_text(encoding='utf-8'))
        tracks = validate_music(document)
        self.assertEqual([track['command'] for track in tracks], [*range(16), 19])
        for track in tracks:
            with wave.open(str(source / Path(track['file']).name), 'rb') as stream:
                self.assertEqual((stream.getnchannels(), stream.getsampwidth(), stream.getframerate()),
                                 (2, 2, 44100), track['file'])
                self.assertEqual(stream.getnframes() % 735, 0, track['file'])
                self.assertGreater(stream.getnframes(), track['loop_frame'] * 735, track['file'])
            validate_music_wav((source / Path(track['file']).name).read_bytes(), track['loop_frame'], track['file'])


if __name__ == '__main__':
    unittest.main()
