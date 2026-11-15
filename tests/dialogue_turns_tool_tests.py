"""An explicit character identity must not silently become narrator zero."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from dialogue_turns import speaker_fields


class SpeakerIdentityTests(unittest.TestCase):
    def test_explicit_character_zero_is_rejected(self):
        with self.assertRaises(ValueError):
            speaker_fields({'text': '维领命。', 'speaker': 'zero'}, {'zero': 0})

    def test_narrator_inheritance_and_character_are_distinct(self):
        self.assertEqual(speaker_fields({'text': '维领命。'}, {}), {})
        self.assertEqual(speaker_fields({'text': '维领命。', 'speaker': None}, {}), {'speaker_id': 0})
        self.assertEqual(speaker_fields({'text': '维领命。', 'speaker': 'hero'}, {'hero': 8}), {'speaker_id': 8})


if __name__ == '__main__':
    unittest.main()
