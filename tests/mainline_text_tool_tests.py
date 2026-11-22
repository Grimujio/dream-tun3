"""Direct plaintext dialogue compilation and callback preservation."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from mainline_text import compile_dialogue, compile_segment


class MainlineTextTests(unittest.TestCase):
    def test_conditional_dialogue_validates_mode_and_reference_during_compile(self):
        origin = {'package': 'fixture', 'characters': {'hero': 8}}
        profile = {'segments': [{'text': '甲', 'end_event': 0}]}
        variant = {'when': {'in_party': 'hero'}, 'mode': 'insert', 'before': 0, 'turns': [{'text': '乙'}]}
        for invalid, message in (
            ({**variant, 'mode': 'unknown'}, 'conditional dialogue replacement'),
            ({**variant, 'when': {'in_party': 'missing'}}, 'Unknown condition character'),
            ({**variant, 'when': {'owned': 250}}, 'Unsupported campaign condition'),
            ({**variant, 'turns': [{'text': '乙', 'speaker': 'missing'}]}, 'Unknown dialogue speaker'),
            ({**variant, 'turns': [{'text': '乙', 'end_event': 78}]}, 'fields'),
        ):
            with self.subTest(message=message), self.assertRaisesRegex(ValueError, message):
                compile_dialogue({**profile, 'variants': [invalid]}, origin, None, {}, 'fixture/dialogue')

    def test_plaintext_preserves_callback_and_metadata(self):
        original = {'end_event': 78, 'speaker_id': 4, 'tokens': [{'type': 'newline'}]}
        bank = {}
        result = compile_segment({'text': '维领命。'}, original, bank)
        self.assertEqual(result['end_event'], 78)
        self.assertEqual(result['speaker_id'], 4)
        self.assertEqual([token['value'] for token in result['tokens']],
                         [0x10000 + ord(char) for char in '维领命。'])
        self.assertEqual(original['tokens'], [{'type': 'newline'}])
        self.assertEqual(set(bank), {str(0x10000 + ord(char)) for char in '维领命。'})

    def test_controls_and_newline_have_direct_tokens(self):
        result = compile_segment({'text': '甲[[ink]][[speed=7]]\n乙'}, {'end_event': 0}, {})
        self.assertEqual(result['tokens'][1:4], [
            {'type': 'ink_toggle'}, {'type': 'speed', 'value': 7}, {'type': 'newline'}])

    def test_bad_plaintext_and_controls_are_rejected(self):
        for value in ('[[speed=256]]', '[[missing]]', '[[ink', '\U0010ffff'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                compile_segment({'text': value}, {'end_event': 0}, {})

    def test_failed_segment_does_not_publish_partial_glyphs(self):
        bank = {}
        with self.assertRaises(ValueError):
            compile_segment({'text': '甲[[invalid]]'}, {'end_event': 0}, bank)
        self.assertEqual(bank, {})


if __name__ == '__main__':
    unittest.main()
