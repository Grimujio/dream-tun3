"""Editable sound-effect pack: declarations, packaged WAVs and their cross-checks."""
import io
import json
import struct
import sys
import tempfile
import unittest
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import resource_build as builder
from resource_build_fixture import full_build
from sfx_assets import compile_sfx, validate_sfx, validate_wav

SIGNALS = ['enemy_attack', 'field_recovery', 'confirm', 'cursor', 'progress',
           'treasure_open', 'enemy_defeated', 'rejected', 'battle_cursor', 'falling', 'door_open']


def wav_tone(channels=1, width=2, rate=44100, frames=400):
    if width == 2:
        samples = b''.join(struct.pack('<h', 8000 if index // 20 % 2 else -8000) for index in range(frames * channels))
    else:
        samples = bytes((200 if index // 20 % 2 else 56) for index in range(frames * channels))
    return (b'RIFF' + struct.pack('<I', 36 + len(samples)) + b'WAVEfmt ' +
            struct.pack('<IHHIIHH', 16, 1, channels, rate, rate * channels * width, channels * width, width * 8) +
            b'data' + struct.pack('<I', len(samples)) + samples)


def declarations(count=2, signals=(None, 'confirm')):
    return {'schema': 1, 'signals': ['confirm'], 'sounds': [
        {'id': index, 'signal': signals[index] if index < len(signals) else None,
         'usage': f'测试音效 {index}', 'file': f'assets/sfx/sfx-{index:03d}.wav'}
        for index in range(count)]}


class SfxDeclarationTests(unittest.TestCase):
    def test_valid_declarations_pass(self):
        self.assertEqual(len(validate_sfx(declarations())), 2)

    def test_declaration_errors_name_their_location(self):
        cases = (
            ('schema', lambda doc: doc.update(schema=2), 'sfx.json: expected schema 1'),
            ('extra key', lambda doc: doc.update(note='x'), 'sfx.json: expected schema 1'),
            ('signals empty', lambda doc: doc.update(signals=[]), 'nonempty list of unique signal names'),
            ('signals duplicate', lambda doc: doc.update(signals=['confirm', 'confirm']),
             'nonempty list of unique signal names'),
            ('empty', lambda doc: doc.update(sounds=[]), 'nonempty sounds list'),
            ('fields', lambda doc: doc['sounds'][0].pop('usage'), 'sounds/0: expected id, signal, usage and file only'),
            ('id', lambda doc: doc['sounds'][1].update(id=5), 'sounds/1/id: command IDs must be 0..n-1 in order'),
            ('signal type', lambda doc: doc['sounds'][0].update(signal=7), 'sounds/0/signal: unknown or duplicate signal name'),
            ('signal unknown', lambda doc: doc['sounds'][1].update(signal='door_open'),
             'sounds/1/signal: unknown or duplicate'),
            ('signal duplicate', lambda doc: doc['sounds'][0].update(signal='confirm'),
             'sounds/1/signal: unknown or duplicate'),
            ('unnamed signal', lambda doc: doc.update(signals=['confirm', 'door_open']),
             'every signal must name exactly one sound'),
            ('usage', lambda doc: doc['sounds'][0].update(usage=''), 'sounds/0/usage: expected a nonempty usage note'),
            ('path', lambda doc: doc['sounds'][0].update(file='assets/sfx/nested/tone.wav'), 'sounds/0/file: expected an'),
            ('suffix', lambda doc: doc['sounds'][0].update(file='assets/sfx/tone.ogg'), 'sounds/0/file: expected an'),
        )
        for label, change, pattern in cases:
            with self.subTest(label=label):
                doc = declarations()
                change(doc)
                with self.assertRaisesRegex(ValueError, pattern):
                    validate_sfx(doc)

    def test_commands_may_share_one_wav(self):
        doc = declarations()
        doc['sounds'][1]['file'] = doc['sounds'][0]['file']
        self.assertEqual(len(validate_sfx(doc)), 2)
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'sfx'
            source.mkdir()
            (source / 'sfx.json').write_text(json.dumps(doc), encoding='utf-8')
            (source / 'sfx-000.wav').write_bytes(wav_tone())
            compiled, _ = compile_sfx(source)
            self.assertEqual(compiled, {'assets/sfx/sfx-000.wav': wav_tone()})

    def test_compile_publishes_declared_wavs_unchanged(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'sfx'
            source.mkdir()
            (source / 'sfx.json').write_text(json.dumps(declarations()), encoding='utf-8')
            tones = [wav_tone(), wav_tone(channels=2, width=1, rate=22050)]
            for index, tone in enumerate(tones):
                (source / f'sfx-{index:03d}.wav').write_bytes(tone)
            compiled, document = compile_sfx(source)
            self.assertEqual(compiled, {f'assets/sfx/sfx-{index:03d}.wav': tone for index, tone in enumerate(tones)})
            self.assertEqual(document, declarations())

    def test_compile_rejects_invalid_and_unreferenced_wavs(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'sfx'
            source.mkdir()
            (source / 'sfx.json').write_text(json.dumps(declarations()), encoding='utf-8')
            (source / 'sfx-000.wav').write_bytes(b'not a wave file')
            (source / 'sfx-001.wav').write_bytes(wav_tone())
            with self.assertRaisesRegex(ValueError, r'sfx-000\.wav: invalid WAV file'):
                compile_sfx(source)
            (source / 'sfx-000.wav').write_bytes(wav_tone(rate=4000))
            with self.assertRaisesRegex(ValueError, r'sfx-000\.wav: unsupported WAV encoding'):
                compile_sfx(source)
            (source / 'sfx-000.wav').write_bytes(wav_tone())
            (source / 'extra.wav').write_bytes(wav_tone())
            with self.assertRaisesRegex(ValueError, r"unreferenced WAV files \['extra.wav'\]"):
                compile_sfx(source)

    def test_wav_reader_accepts_what_the_runtime_accepts(self):
        for channels, width, rate in ((1, 2, 44100), (2, 2, 8000), (1, 1, 192000), (2, 1, 11025)):
            with self.subTest(channels=channels, width=width, rate=rate):
                validate_wav(wav_tone(channels=channels, width=width, rate=rate), 'tone.wav')
        for label, data in (('empty', wav_tone(frames=0)), ('rate', wav_tone(rate=7999)),
                            ('width', wav_tone(width=3)), ('riff', b'RIFX' + wav_tone()[4:])):
            with self.subTest(label=label):
                with self.assertRaisesRegex(ValueError, 'tone.wav'):
                    validate_wav(data, 'tone.wav')


class SfxBuildTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = builder.ROOT / 'editable_assets'
        cls.files = full_build(cls.source)

    def test_pack_names_every_signal_once(self):
        sfx = json.loads(self.files['sfx.json'])
        self.assertEqual(sfx['schema'], 1)
        self.assertEqual(sfx['signals'], SIGNALS)
        self.assertEqual([entry['signal'] for entry in sfx['sounds'] if entry['signal'] is not None], SIGNALS)
        self.assertTrue(all(entry['usage'] for entry in sfx['sounds']))
        # The original plays its chest sound when a door is entered.
        by_signal = {entry['signal']: entry for entry in sfx['sounds'] if entry['signal'] is not None}
        self.assertEqual(by_signal['door_open']['file'], by_signal['treasure_open']['file'])
        # Every declared command ID resolves to a file in the pack and to an editable WAV beside sfx.json.
        for entry in sfx['sounds']:
            self.assertEqual(self.files[entry['file']], (self.source / 'sfx' / Path(entry['file']).name).read_bytes())
        self.assertEqual(sorted(path.name for path in (self.source / 'sfx').glob('*.wav')),
                         sorted({Path(entry['file']).name for entry in sfx['sounds']}))

    def test_packaged_wavs_are_audible_standard_pcm(self):
        sfx = json.loads(self.files['sfx.json'])
        silent = []
        for entry in sfx['sounds']:
            with wave.open(io.BytesIO(self.files[entry['file']]), 'rb') as stream:
                self.assertEqual((stream.getcomptype(), stream.getsampwidth()), ('NONE', 2), entry['file'])
                self.assertEqual(stream.getframerate(), 44100, entry['file'])
                self.assertGreater(stream.getnframes(), 0, entry['file'])
                raw = stream.readframes(stream.getnframes())
            if not any(raw[at:at + 2] != b'\0\0' for at in range(0, len(raw), 2)):
                silent.append(entry['id'])
        # Silent commands are real table entries; they must say so rather than pretend to be sounds.
        self.assertTrue(all(entry['usage'].startswith('静音空命令')
                            for entry in sfx['sounds'] if entry['id'] in silent))
        self.assertLess(len(silent), len(sfx['sounds']) // 4)

    def test_static_validation_requires_the_packaged_files(self):
        sfx = json.loads(self.files['sfx.json'])
        missing = dict(self.files)
        del missing[sfx['sounds'][0]['file']]
        with self.assertRaisesRegex(ValueError, 'missing'):
            builder.validate_static_content(missing)
        broken = dict(self.files)
        broken[sfx['sounds'][0]['file']] = b'RIFF' + b'\0' * 40
        with self.assertRaisesRegex(ValueError, 'invalid WAV file'):
            builder.validate_static_content(broken)
        unnamed = dict(sfx)
        unnamed['signals'] = unnamed['signals'] + ['door_close']
        invalid = dict(self.files)
        invalid['sfx.json'] = builder.encode_json(unnamed)
        with self.assertRaisesRegex(ValueError, 'every signal must name exactly one sound'):
            builder.validate_static_content(invalid)


if __name__ == '__main__':
    unittest.main()
