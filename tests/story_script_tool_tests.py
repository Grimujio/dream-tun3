"""Behavioral checks for the authoring format, independent of the shipped story."""
import copy
import json
from pathlib import Path
import sys
from types import SimpleNamespace
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))

from campaign_compiler import compile_namespace
from event_linker import EventLinker
from event_symbols import EventSymbols
from mainline_graph import validate_operands
from story_chapters import load_bindings
from story_chapters import load_chapters
from story_script import END


class StoryScriptTests(unittest.TestCase):
    def compile(self, steps, blocks=None):
        namespace = {'package': '序章', 'events': {'入城': {'steps': steps}},
                     'characters': {}, 'dialogues': {}, 'blocks': blocks or {},
                     'battles': {'守关': {'kind': 7}}, 'items': {'令牌': 8}}
        original = copy.deepcopy(namespace)
        linker = EventLinker([namespace])
        graph = {'nodes': {}, 'dialogues': {}}
        project = SimpleNamespace(location=lambda *args: 'gate.json')
        compile_namespace(None, project, namespace, graph, {},
                          lambda event, value: linker.target('序章', event, value),
                          party_capacity=4, progress_flags={'门已开': 'stable.gate'})
        self.assertEqual(original, namespace)
        return graph

    def test_branch_tails_and_empty_nested_arms_rejoin_outside_both_branches(self):
        graph = self.compile([
            {'op': 'condition', 'when': {'flag': '门已开'},
             'yes': [{'op': 'battle', 'battle': '守关', 'victory': [],
                      'defeat': [{'op': 'wait', 'ticks': 5}]}],
             'no': [{'op': 'grant_item', 'item': '令牌', 'success': [],
                     'failure': [{'op': 'dialogue', 'dialogue': [{'text': '满'}]}]}]},
            {'op': 'wait', 'ticks': 42}, {'op': 'end'}])
        nodes = graph['nodes']
        branch = nodes['序章/入城']
        self.assertEqual(branch['when'], {'flag': 'stable.gate'})
        battle = nodes[branch['yes']]['outcomes']
        item = nodes[branch['no']]
        join = battle['victory']
        self.assertEqual(nodes[join]['value'], 42)
        self.assertEqual(item['success'], join)
        self.assertEqual(nodes[battle['defeat']]['next'], join)
        self.assertEqual(nodes[item['failure']]['next'], join)
        self.assertIn(nodes[item['failure']]['dialogue'], graph['dialogues'])

    def test_choice_calls_parameterized_block_then_resumes(self):
        blocks = {'歇息': [{'op': 'wait', 'ticks': {'param': '时长'}}]}
        graph = self.compile([
            {'op': 'choice', 'dialogue': [{'text': '住店？'}],
             'yes': [{'use': '歇息', 'with': {'时长': 3}}],
             'no': [{'name': '离店', 'op': 'end'}]},
            {'op': 'wait', 'ticks': 9}], blocks)
        nodes = graph['nodes']
        offer = nodes['序章/入城']
        response = nodes[offer['next']]
        self.assertTrue(offer['choice'])
        self.assertEqual(response['no'], '序章/入城/离店')
        self.assertEqual(nodes[response['no']]['op'], 'end')
        self.assertEqual(nodes[response['yes']]['value'], 3)
        self.assertEqual(nodes[nodes[response['yes']]['next']]['value'], 9)

    def test_internal_addresses_and_placeholder_labels_are_not_source_references(self):
        symbols = EventSymbols('序章', {'入城': {'steps': [{'op': 'fade_out'}, {'op': 'fade_in'}]}})
        self.assertEqual(symbols.target('入城', END), '序章/入城/$end')
        for ref in ('@0', '@1', '$end', '$choice', '不存在'):
            for value in (ref, {'event': '入城', 'step': ref}):
                with self.subTest(value=value), self.assertRaisesRegex(ValueError, 'Unknown event step'):
                    symbols.target('入城', value)
        for label in ('步骤000', '步骤二', '对白003', '某事·其三', '@1', '$end', ' '):
            with self.subTest(label=label), self.assertRaises(ValueError):
                self.compile([{'name': label, 'op': 'end'}])
        with self.assertRaisesRegex(ValueError, 'duplicate label.*重试'):
            self.compile([{'op': 'condition', 'when': True,
                           'yes': [{'op': 'end', 'name': '重试'}],
                           'no': [{'op': 'end', 'name': '重试'}]}])

    def test_public_entries_and_callbacks_do_not_depend_on_offsets(self):
        steps = [{'op': 'fade_in'}, {'op': 'end', 'name': '拒绝住宿'}]
        for _ in range(2):
            linker = EventLinker([{'package': '序章', 'events': {'驿馆': {'steps': steps}}}])
            for ref in ('序章/驿馆', '序章/驿馆/拒绝住宿'):
                self.assertEqual(linker.reference(ref), ref)
            for ref in ('序章/驿馆/@0', '序章/驿馆/$end', '序章/驿馆/步骤010', '序章/驿馆/不存在'):
                with self.subTest(ref=ref), self.assertRaises(ValueError):
                    linker.reference(ref)
            steps.insert(0, {'op': 'wait', 'ticks': 3})

    def test_reusable_blocks_validate_arguments_and_reject_control_flow(self):
        block = {'停顿': [{'op': 'wait', 'ticks': {'param': '时长'}}]}
        for args in ({}, {'时长': 1, '秒': 1}, {'时长': '一天'}):
            with self.subTest(args=args), self.assertRaises(ValueError):
                self.compile([{'use': '停顿', 'with': args}], block)
        for action in ({'use': '循环'}, {'op': 'jump', 'target': '外部'}, {'op': 'end'}):
            with self.subTest(action=action), self.assertRaises(ValueError):
                self.compile([{'use': '循环'}], {'循环': [action]})

    def test_counted_branches_cover_zero_through_all_flags(self):
        node = {'op': 'branch_flag_count', 'flags': ['左', '右'], 'sound': 1}
        validate_operands(dict(node, targets={'0': '关门', '1': '提示', '2': '开门'}), '门')
        for bad in ({'1': '提示'}, {'0': '关门', '1': '提示', '3': '开门'}):
            with self.assertRaisesRegex(ValueError, 'every flag count'):
                validate_operands(dict(node, targets=bad), '门')

    def test_large_events_do_not_acquire_a_4096_action_source_limit(self):
        steps = [{'op': 'wait', 'ticks': 1}] * 4097
        symbols = EventSymbols('长篇', {'行进': {'steps': steps}})
        self.assertEqual(len(symbols.steps['行进']), len(steps))

    def test_cross_file_diagnostics_and_persistent_identity_collisions(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)

            def write(path, doc):
                target = root / path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(json.dumps(doc), encoding='utf-8')

            flags = 'story/bindings.json'
            write(flags, {'schema': 2, 'flags': {'首次拜访': 'visit', '再访': 'visit'}})
            with self.assertRaisesRegex(ValueError, 'duplicate persistent'):
                load_bindings(root, flags)
            write(flags, {'schema': 2, 'flags': {'首次拜访': 'visit'}})
            chapter = 'story/chapters/town.json'
            write('story/campaign.json', {'schema': 5, 'entry_namespace': '序章',
                                         'chapters': [chapter], 'bindings': flags, 'npc_scenes': 'unused',
                                         'npc_dialogues': 'unused', 'map_progress': 'unused'})
            index = {'schema': 3, 'chapter': 'town', 'package': '序章'}
            write(chapter, dict(index, scripts=['../outside.json']))
            with self.assertRaisesRegex(ValueError, 'canonical'):
                load_chapters(root)
            write(chapter, dict(index, scripts=['gate.json', 'inn.json']))
            for file in ('gate', 'inn'):
                write(f'story/chapters/town/{file}.json', {'events': {'到访': {'steps': [{'op': 'end'}]}}})
            with self.assertRaisesRegex(ValueError, 'inn.json.*duplicate.*gate.json'):
                load_chapters(root)


if __name__ == '__main__':
    unittest.main()
