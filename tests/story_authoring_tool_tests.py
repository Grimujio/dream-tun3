"""Exercise authored and compiled story inspection with small independent fixtures."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
from audit_event_reachability import audit
from resource_pipeline import compress_resource


def write_json(root, name, document, compressed=False):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    data = json.dumps(document, ensure_ascii=False).encode('utf-8')
    path.write_bytes(compress_resource(data) if compressed else data)


class StoryAuthoringTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.source = Path(directory.name)
        self.script = 'story/chapters/gate/arrival.json'
        self.event = {
            'tiles': [{'map': '河畔/城门', 'on': 'step', 'at': [7, 12]}],
            'steps': [
                {'op': 'choice', 'dialogue': [{'text': '要敲门吗？'}], 'no': [], 'yes': [
                    {'op': 'branch_facing', 'targets': {
                        'north': [
                            {'op': 'dialogue', 'dialogue': '守卫答话'},
                            {'op': 'dialogue', 'dialogue': {
                                'segments': [{'end_action': 'close', 'text': '内联：月下回音。'}]}},
                        ],
                        'south': [], 'east': [], 'west': [],
                    }},
                ]},
                {'op': 'end'},
            ],
        }
        write_json(self.source, 'story/campaign.json', {
            'schema': 5, 'entry_namespace': '主线', 'chapters': ['story/chapters/gate.json'],
            'npc_scenes': 'story/npc_scenes.json', 'npc_dialogues': 'story/npc_dialogues.json',
            'bindings': 'story/bindings.json', 'map_progress': 'story/map_progress.json',
        })
        write_json(self.source, 'story/chapters/gate.json', {
            'schema': 3, 'chapter': 'gate', 'package': '主线', 'scripts': ['arrival.json'],
            'dialogues': {'守卫答话': [{'text': '共享：月下回音。'}]},
        })
        write_json(self.source, self.script, {'events': {'抵达城门': self.event}})
        write_json(self.source, 'story/bindings.json', {'schema': 2, 'flags': {'有通行证': '通行证持久键'}})
        write_json(self.source, 'story/map_progress.json', {'schema': 3, 'maps': {'河畔/城门': [
            {'x': 7, 'y': 12, 'when': {'flag': '有通行证'}, 'passage': 'open',
             'trigger': {'on': 'step', 'target': '主线/抵达城门'}},
            {'x': 8, 'y': 12, 'when': {'flag': '有通行证'}, 'passage': 'open', 'trigger': None},
        ]}})

    def invoke(self, *args):
        return subprocess.check_output(
            [sys.executable, str(TOOLS / 'story_authoring.py'), *args, '--source', str(self.source)],
            encoding='utf-8',
        )

    def test_search_reads_inline_and_shared_dialogue_inside_nested_branches(self):
        result = self.invoke('search', '--contains', '月下回音')
        self.assertIn(f'主线/抵达城门 [gate · {self.script}]', result)
        self.assertIn('steps[0].yes[0].targets.north[0].dialogue/守卫答话 (story/chapters/gate.json)', result)
        self.assertIn('共享：月下回音。', result)
        self.assertIn('steps[0].yes[0].targets.north[1].dialogue[0]', result)
        self.assertIn('内联：月下回音。', result)

    def test_search_reports_source_tiles_and_progress_rules(self):
        self.assertIn('tiles[0]', self.invoke('search', '--contains', '[7,12]'))
        result = self.invoke('search', '--contains', '有通行证')
        self.assertIn('story/map_progress.json/maps/河畔/城门[0]', result)
        self.assertIn('story/map_progress.json/maps/河畔/城门[1]', result)
        self.assertIn('flag 有通行证 [story/bindings.json]', result)

    def test_show_preserves_authored_structure_and_source_bytes(self):
        path = self.source / self.script
        before = path.read_bytes()
        result = json.loads(self.invoke('show', '--event', '主线/抵达城门'))
        self.assertEqual(result, {'event': '主线/抵达城门', 'chapter': 'gate',
                                  'source': self.script, 'definition': self.event})
        self.assertEqual(path.read_bytes(), before)


class EventReachabilityTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.content = Path(directory.name)
        self.graph = {
            'schema': 7,
            'start': {'map': 1, 'node': '主线/城门'},
            'map_regions': {'1': 1},
            'system_battle': '主线/城门/@1',
            'campaign': {'state': {}, 'triggers': []},
            'nodes': {
                '主线/城门': {'op': 'actor_reaction', 'targets': [{'actor': '守卫'}], 'next': '主线/城门/@1'},
                '主线/城门/@1': {'op': 'battle', 'next': '主线/城门/战后',
                                'outcomes': {'victory': '主线/城门/$choice', 'defeat': '主线/败退'}},
                '主线/城门/$choice': {'op': 'branch_choice', 'yes': '主线/城门/$commit', 'no': '主线/城门/战后'},
                '主线/城门/$commit': {'op': 'commit_scene', 'next': '主线/城门/战后'},
                '主线/城门/战后': {'op': 'end'},
                '主线/败退': {'op': 'end'},
            },
        }
        write_json(self.content, 'map_progress.json', {'maps': {}})
        write_json(self.content, 'map_triggers.json', {'scenes': {}})
        write_json(self.content, 'npc_dialogues.json', {'schema': 3, 'groups': {}}, compressed=True)
        write_json(self.content, 'buildings.json', {'instances': []})

    def test_mermaid_groups_anon_and_labeled_steps_keeps_branch_meanings(self):
        write_json(self.content, 'events.json', self.graph, compressed=True)
        diagram_path = self.content / 'event.mmd'
        report = audit(self.content, diagram_path, '城门')
        self.assertTrue(report['passed'], report)
        self.assertEqual(report['reachable_nodes'], 6)
        self.assertEqual(report['events'], 2)
        self.assertEqual(report['reachable_events'], 2)
        self.assertEqual(report['unreachable_events'], [])
        diagram = diagram_path.read_text(encoding='utf-8')
        self.assertEqual(diagram.count('["主线/城门"]'), 1)
        self.assertEqual(diagram.count('["主线/败退"]'), 1)
        for label in ('battle victory (@1 → $choice)', 'battle defeat (@1 → entry)',
                      'choice yes ($choice → $commit)', 'choice no ($choice → 战后)'):
            self.assertIn(label, diagram)
        self.assertNotIn('["主线/城门/@1"]', diagram)

    def test_unlinked_branch_and_external_entry_are_reported(self):
        self.graph['nodes']['主线/城门/@1']['outcomes']['defeat'] = '主线/坏链/战后'
        write_json(self.content, 'events.json', self.graph)
        write_json(self.content, 'map_triggers.json', {
            'scenes': {'城门场景': {'23': {'target': '主线/缺失入口'}}},
        })
        report = audit(self.content)
        self.assertFalse(report['passed'])
        self.assertEqual(report['unlinked_edges'], [
            {'source': '主线/城门/@1', 'branch': 'battle defeat', 'target': '主线/坏链/战后'},
        ])
        self.assertEqual(report['unlinked_external_entries'], {'主线/缺失入口': ['map:城门场景:23']})

    def test_real_entrances_reach_named_steps_and_unused_events_are_reported(self):
        self.graph['system_battle'] = '主线/遇敌'
        self.graph['campaign']['triggers'] = [{'entry': '主线/活动'}]
        self.graph['nodes'].update((f'主线/{name}', {'op': 'end'}) for name in
                                   ('遇敌', '活动', '楼内', '地图', '进度', '交谈/应答', '未接入'))
        write_json(self.content, 'events.json', self.graph)
        write_json(self.content, 'map_triggers.json', {
            'scenes': {'城门场景': {'23': {'target': '主线/地图'}}},
        })
        write_json(self.content, 'map_progress.json', {
            'maps': {'1': [{'cell': 4, 'trigger': {'target': '主线/进度'}}]},
        })
        write_json(self.content, 'npc_dialogues.json', {'schema': 3, 'groups': {
            '守卫答话': {'profiles': {'普通': {'continuation': {'next': {'regions': {'1': '主线/交谈/应答'}}}}}},
        }})
        write_json(self.content, 'buildings.json', {
            'instances': [{'id': '城门', 'parts': [{'name': '入口', 'target': '主线/楼内'}]}],
        })
        diagram_path = self.content / 'all.mmd'
        report = audit(self.content, diagram_path)
        self.assertTrue(report['passed'], report)
        self.assertEqual(report['reachable_nodes'], 12)
        self.assertEqual(report['reachable_events'], 8)
        self.assertEqual(report['unreachable_events'], ['主线/未接入'])
        self.assertEqual(report['npc_continuation_nodes'], ['主线/交谈/应答'])
        diagram = diagram_path.read_text(encoding='utf-8')
        for entrance in ('new-game', 'system-battle', 'map', 'progress', 'npc-continuation', 'building', 'campaign-trigger'):
            self.assertIn(f'(["{entrance}"])', diagram)
        self.assertIn('["主线/未接入"]', diagram)
        self.assertIn('classDef unreachable ', diagram)

    def test_dangling_start_and_invalid_nodes_in_detached_events_still_fail(self):
        self.graph['start']['node'] = '主线/缺失开场'
        self.graph['nodes']['主线/拼写错误'] = {'op': 'no_such_action'}
        self.graph['nodes']['主线/断开的动作'] = {'op': 'wait', 'next': '主线/缺失步骤'}
        write_json(self.content, 'events.json', self.graph)
        report = audit(self.content)
        self.assertFalse(report['passed'])
        self.assertEqual(report['unlinked_external_entries'], {'主线/缺失开场': ['new-game']})
        self.assertEqual(report['unhandled_operation_names'], ['no_such_action'])
        self.assertEqual(report['unlinked_edges'], [
            {'source': '主线/断开的动作', 'branch': 'next', 'target': '主线/缺失步骤'},
        ])


if __name__ == '__main__':
    unittest.main()
