"""Direct plaintext dialogue compilation and callback preservation."""
import sys
import json
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from mainline_text import compile_dialogue, compile_segment
from combat_compiler import compile_skills
from glyph_text import panel_glyphs


class MainlineTextTests(unittest.TestCase):
    def test_long_skill_name_and_wrapped_description_preserve_every_glyph(self):
        root = Path(__file__).resolve().parents[1]
        raw = json.loads((root / 'editable_assets/skills/skills.json').read_text(encoding='utf-8'))
        skill = next(row for row in raw['skills'] if row['id'] == 14)
        skill['name'] = '高阶夺魂计'
        skill['description'] = '吸取敌方体力并恢复自身，保留全部文字。\n第二行继续说明效果。' * 4
        work = root / 'build/tmp'
        work.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=work) as folder:
            source = Path(folder)
            (source / 'skills').mkdir()
            (source / 'skills/skills.json').write_text(json.dumps(raw, ensure_ascii=False), encoding='utf-8')
            documents = {'font_glyphs.json': {'glyphs': {}}}
            compile_skills(source, documents)
        compiled = next(row for row in documents['skills.json']['skills'] if row['id'] == 14)
        self.assertEqual(compiled['name_glyphs'], list(map(ord, skill['name'])))
        self.assertEqual(compiled['description_glyphs'], list(map(ord, skill['description'])))
        bank = documents['font_glyphs.json']['glyphs']
        self.assertNotIn(str(ord('\n')), bank)
        self.assertTrue(all(str(ord(ch)) in bank for ch in skill['name']))

    def test_panel_text_rejects_unavailable_glyphs_and_unhandled_controls(self):
        for value in ('甲\t乙', '甲\n乙', '\U0010ffff'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                panel_glyphs(value, {}, 'fixture/name')

    def test_conditional_dialogue_validates_mode_and_reference_during_compile(self):
        origin = {'package': 'fixture', 'characters': {'hero': 8}}
        profile = {'segments': [{'text': '甲', 'end_action': 'close'}]}
        variant = {'when': {'in_party': 'hero'}, 'mode': 'insert', 'before': 0, 'turns': [{'text': '乙'}]}
        for invalid, message in (
            ({**variant, 'mode': 'unknown'}, 'conditional dialogue replacement'),
            ({**variant, 'when': {'in_party': 'missing'}}, 'Unknown condition character'),
            ({**variant, 'when': {'owned': 250}}, 'Unsupported campaign condition'),
            ({**variant, 'turns': [{'text': '乙', 'speaker': 'missing'}]}, 'speaker does not match'),
            ({**variant, 'turns': [{'text': '乙', 'end_event': 78}]}, 'fields'),
        ):
            with self.subTest(message=message), self.assertRaisesRegex(ValueError, message):
                compile_dialogue({**profile, 'variants': [invalid]}, origin, {}, 'fixture/dialogue')

    def test_replacement_closes_and_insert_cannot_follow_the_terminal_turn(self):
        profile = {'segments': [{'text': '甲', 'end_action': 'close'}]}
        variant = {'when': True, 'mode': 'replace', 'before': 0, 'turns': [{'text': '乙'}, {'text': '丙'}]}
        origin = {'characters': {}, 'package': 'fixture'}
        result = compile_dialogue({**profile, 'variants': [variant]}, origin, {}, 'gate')
        self.assertEqual([s['end_action'] for s in result['variants'][0]['segments']], ['next', 'close'])
        with self.assertRaisesRegex(ValueError, 'insert before'):
            compile_dialogue({**profile, 'variants': [dict(variant, mode='insert', before=1)]}, origin, {}, 'gate')

    def test_numeric_dialogue_callbacks_are_not_a_second_entrance(self):
        for segment in ({'end_action': 'event'}, {'end_action': 'close', 'event': 48}):
            with self.subTest(segment=segment), self.assertRaises(ValueError):
                compile_dialogue({'segments': [dict(segment, text='甲')]}, {}, {}, 'fixture')

    def test_plaintext_preserves_callback_and_metadata(self):
        original = {'end_action': 'choice', 'speaker': '维', 'tokens': [{'type': 'newline'}]}
        bank = {}
        result = compile_segment({'text': '维领命。'}, original, bank)
        self.assertEqual(result['end_action'], 'choice')
        self.assertEqual(result['speaker'], '维')
        self.assertEqual([token['value'] for token in result['tokens']],
                         [ord(char) for char in '维领命。'])
        self.assertEqual(original['tokens'], [{'type': 'newline'}])
        self.assertEqual(set(bank), {str(ord(char)) for char in '维领命。'})

    def test_controls_and_newline_have_direct_tokens(self):
        result = compile_segment({'text': '甲[[ink]][[speed=7]]\n乙'}, {'end_action': 'close'}, {})
        self.assertEqual(result['tokens'][1:4], [
            {'type': 'ink_toggle'}, {'type': 'speed', 'value': 7}, {'type': 'newline'}])

    def test_bad_plaintext_and_controls_are_rejected(self):
        for value in ('[[speed=256]]', '[[missing]]', '[[ink', '\U0010ffff'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                compile_segment({'text': value}, {'end_action': 'close'}, {})

    def test_failed_segment_does_not_publish_partial_glyphs(self):
        bank = {}
        with self.assertRaises(ValueError):
            compile_segment({'text': '甲[[invalid]]'}, {'end_action': 'close'}, bank)
        self.assertEqual(bank, {})


if __name__ == '__main__':
    unittest.main()
