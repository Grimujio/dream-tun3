"""Shared source actor contracts for the two authoring entry families."""
import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from event_operations import EventOperations


class ActorContractTests(unittest.TestCase):
    def test_layout_references_cannot_be_forged_or_cast(self):
        count = 0
        for table in ('scene_actors', 'actors'):
            source = {'package': table, 'characters': {'英雄': 1}, 'npcs': {'向导': 2},
                      'items': {}, 'state': {}, 'maps': {'营地': {'map': 262, 'visual': 262}},
                      'npc_placements': {'原位': {'map': '营地', 'npc': '向导',
                                                'conversation': '问候', 'position': [2, 3, 8]}},
                      'conversations': {'问候': {'segments': [{'text': '维领命。'}], 'finish': 'end'}},
                      table: {'地图': {'placement': '原位'}, '临时': {'npc': '向导'}}}
            control = EventOperations(source, {})
            self.assertEqual(control.actor_refs['地图']['lifetime'], 'layout')
            self.assertEqual(control.actor_refs['地图']['reference'], {'kind': 'npc', 'id': 2})
            bad_sources = []
            for row in ({'placement': '不存在'}, {'npc': '向导', 'lifetime': 'layout'},
                        {'placement': '原位', 'reference': {'kind': 'npc', 'id': 3}}):
                bad = copy.deepcopy(source)
                bad[table]['地图'] = row
                bad_sources.append(bad)
            bad = copy.deepcopy(source)
            bad['npc_placements']['原位']['npc'] = '未知'
            bad_sources.append(bad)
            bad = copy.deepcopy(source)
            bad[table]['重复'] = {'placement': '原位'}
            bad_sources.append(bad)
            for bad in bad_sources:
                with self.subTest(table=table, declaration=bad[table]), self.assertRaises(ValueError):
                    EventOperations(bad, {})
                count += 1
            for actor in ({'actor': '地图', 'position': [64, 96, 8]},
                          {'actor': '临时', 'position': [64, 96, 8], 'lifetime': 'layout'}):
                with self.subTest(table=table, cast=actor), self.assertRaises(ValueError):
                    EventOperations(source, {}).compile('事件', {'name': '出场', 'op': 'cast', 'actors': [actor]},
                                                       'probe', 'end', lambda event, target: target, {})
                count += 1
        self.assertEqual(count, 14)


if __name__ == '__main__':
    unittest.main()
