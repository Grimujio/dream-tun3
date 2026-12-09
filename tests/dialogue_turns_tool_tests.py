"""An explicit speaker must match the name written into its text."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from dialogue_turns import speaker_fields


class SpeakerIdentityTests(unittest.TestCase):
    def test_speaker_without_a_matching_prefix_is_rejected(self):
        with self.assertRaises(ValueError):
            speaker_fields({'text': '维领命。', 'speaker': '维'})

    def test_speaker_is_carried_semantically(self):
        self.assertEqual(speaker_fields({'text': '维领命。'}), {})
        self.assertEqual(speaker_fields({'text': '维领命。', 'speaker': None}), {})
        self.assertEqual(speaker_fields({'text': '维：领命。', 'speaker': '维'}), {'speaker': '维'})


if __name__ == '__main__':
    unittest.main()
