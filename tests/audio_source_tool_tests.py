"""Audio source compilation accepts generic PCM WAV music tracks."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from resource_codecs import compiled_scores


def wav_tone():
    samples = b''.join(struct.pack('<h', 8000 if index // 20 % 2 else -8000) for index in range(400))
    return (b'RIFF' + struct.pack('<I', 36 + len(samples)) + b'WAVEfmt ' +
            struct.pack('<IHHIIHH', 16, 1, 1, 44100, 88200, 2, 16) +
            b'data' + struct.pack('<I', len(samples)) + samples)


class AudioSourceTests(unittest.TestCase):
    def test_wav_track_compiles_without_fm_score(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'scores'
            source.mkdir()
            manifest = {'schema': 2, 'frame_rate': 60, 'fm_clock': 7670454,
                        'tracks': [{'command': 32000, 'format': 'wav', 'file': 'tone.wav', 'loop': False}]}
            (source / 'manifest.json').write_text(json.dumps(manifest), encoding='utf-8')
            tone = wav_tone()
            (source / 'tone.wav').write_bytes(tone)
            outputs = dict(compiled_scores(source))
            self.assertEqual(outputs['assets/audio/tone.wav'], tone)
            self.assertEqual(outputs['assets/audio/manifest.json']['tracks'], manifest['tracks'])

    def test_invalid_wav_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'scores'
            source.mkdir()
            manifest = {'schema': 2, 'frame_rate': 60, 'fm_clock': 7670454,
                        'tracks': [{'command': 32000, 'format': 'wav', 'file': 'tone.wav'}]}
            (source / 'manifest.json').write_text(json.dumps(manifest), encoding='utf-8')
            (source / 'tone.wav').write_bytes(b'not a wave file')
            with self.assertRaisesRegex(ValueError, 'invalid WAV'):
                list(compiled_scores(source))


if __name__ == '__main__':
    unittest.main()
