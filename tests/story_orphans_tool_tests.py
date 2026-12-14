"""Guard the mainline compiler against events that no entry and no reference reaches."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

from character_packages import read_source  # noqa: E402  (path setup must precede the import)
from story_chapters import load_chapters  # noqa: E402
from story_orphans import orphan_events, orphan_sources, reject_orphan_events, referenced_events  # noqa: E402

ASSETS = ROOT / 'editable_assets'


class _Project:
    """Minimal stand-in for the chapter project the compiler passes in."""

    def __init__(self, namespaces):
        self.namespaces = namespaces

    def location(self, package, table, key):
        return f'{package}/{table}/{key}'


def _namespace(events):
    return {'package': '主线', 'events': events, 'dialogues': {}, 'characters': {},
            'triggers': [], 'blocks': {}}


class OrphanEndEventTests(unittest.TestCase):
    def test_detects_an_event_without_entry_and_reference(self):
        project = _Project({'主线': _namespace({
            '府门·无操作': {'steps': [{'op': 'end'}]},
        })})
        self.assertEqual(orphan_events(project, []), [('主线', '府门·无操作')])

    def test_keeps_events_with_an_entry_or_a_reference(self):
        project = _Project({'主线': _namespace({
            '府门·有入口': {'tiles': [{'map': '城/主街', 'on': 'bump', 'at': [1, 2]}],
                            'steps': [{'op': 'end'}]},
            '府门·被引用': {'steps': [{'op': 'end'}]},
            '府门·有动作': {'steps': [{'op': 'message', 'text': '玄德到了'},
                                      {'op': 'end'}]},
        })})
        sources = [{'jump': {'event': '府门·被引用'}}]
        self.assertEqual(orphan_events(project, sources), [])

    def test_package_qualified_references_count(self):
        events = {'府门·被引用': {'steps': [{'op': 'end'}]}}
        self.assertEqual(referenced_events('主线', set(events), ['主线/府门·被引用']), {'府门·被引用'})
        self.assertEqual(referenced_events('主线', set(events), ['主线/府门·被引用/入口']), {'府门·被引用'})
        self.assertEqual(referenced_events('主线', set(events), ['支线/府门·被引用']), set())
        self.assertEqual(referenced_events('主线', set(events), ['主线/府门·被引用/入口/多余']), set())
        self.assertEqual(referenced_events('主线', set(events), ['城/主街']), set())

    def test_reject_reports_the_declaring_file(self):
        project = _Project({'主线': _namespace({
            '府门·无操作': {'steps': [{'op': 'end'}]},
        })})
        with self.assertRaisesRegex(ValueError, r'主线/events/府门·无操作: orphaned end event'):
            reject_orphan_events(project, [])

    def test_published_story_has_no_orphaned_end_event(self):
        project = load_chapters(ASSETS)
        sources = orphan_sources(
            project,
            read_source(ASSETS, 'story/npc_dialogues.json'),
            read_source(ASSETS, 'story/map_progress.json'),
            read_source(ASSETS, 'buildings/instances.json'),
        )
        self.assertEqual(orphan_events(project, sources), [])


if __name__ == '__main__':
    unittest.main()
