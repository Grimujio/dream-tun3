"""Guard the 幽州篇公孙府 mansion: the lord seat belongs to 公孙瓒 alone.

The mansion hall declares a lord seat at the head of the room. A second actor
placed on that seat (a 留守校尉 soldier) took the seat away from 公孙瓒 and
fooled the 战后 branch of 讨董·进入公孙府 whenever the player only advanced
the 徐州 story. These tests pin the mansion layout, the 战后 condition and the
mansion entry branches against that regression.
"""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

ASSETS = ROOT / 'editable_assets'
MANSION_INSTANCE = 'indoor.gongsun_mansion'
MANSION_MAP = '北平城/公孙府'
LORD = '公孙瓒'


def _read(relative):
    return json.loads((ASSETS / relative).read_text(encoding='utf-8'))


class GongsunMansionLayoutTests(unittest.TestCase):
    def setUp(self):
        self.prototypes = _read('buildings/prototypes.json')['prototypes']
        self.instances = _read('buildings/instances.json')['instances']
        self.instance = next(row for row in self.instances
                             if row['id'] == MANSION_INSTANCE)
        self.slots = self.prototypes[self.instance['prototype']]['npc_slots']

    def _npc_cells(self):
        origin = self.instance['origin']
        cells = {}
        for npc in self.instance['npcs']:
            offset = self.slots[npc['slot']]['offset']
            cells[npc['name']] = (origin[0] + offset[0], origin[1] + offset[1])
        return cells

    def test_mansion_has_no_soldier_on_the_lord_seat(self):
        cells = self._npc_cells()
        self.assertNotIn('留守校尉', cells)
        lord_cell = cells[LORD]
        for npc_name, cell in cells.items():
            if npc_name != LORD:
                self.assertNotEqual(cell, lord_cell, f'{npc_name} shares the lord seat')

    def test_mansion_npcs_never_share_a_cell(self):
        cells = list(self._npc_cells().values())
        self.assertEqual(len(cells), len(set(cells)))

    def test_mansion_slots_are_all_claimed(self):
        claimed = {npc['slot'] for npc in self.instance['npcs']}
        self.assertEqual(claimed, set(self.slots))


class GongsunMansionStoryTests(unittest.TestCase):
    def setUp(self):
        self.chapter = _read('story/chapters/taodong.json')
        self.conditions = self.chapter['conditions']
        self.entry = _read('story/chapters/taodong/进入公孙府.json')['events']['讨董·进入公孙府']
        self.meeting_doc = _read('story/chapters/taodong/公孙府会面.json')
        self.meeting = self.meeting_doc['events']['讨董·公孙府会面']
        self.dialogues = _read('story/npc_dialogues.json')

    def test_after_war_condition_ignores_the_xuzhou_story(self):
        after_war = self.conditions['讨董·战后']
        self.assertNotIn('讨董·徐州曹操剧情已推进', after_war.get('any', []))
        self.assertNotIn('徐州受命讨袁术后大殿开放', json.dumps(after_war, ensure_ascii=False))
        self.assertNotIn('讨董·徐州曹操剧情已推进', self.conditions)

    def test_mansion_presence_conditions_cover_invite_leave_and_return(self):
        self.assertEqual(self.conditions['讨董·公孙已离府'],
                         {'flag': '讨董进程·已出征'})
        self.assertEqual(self.conditions['讨董·公孙已凯旋'],
                         {'flag': '讨董进程·董卓已除'})
        self.assertIn('讨董·公孙在府', self.conditions)

    def test_mansion_entry_only_shows_declared_npcs(self):
        instances = _read('buildings/instances.json')['instances']
        mansion = next(row for row in instances if row['id'] == MANSION_INSTANCE)
        declared = {npc['name'] for npc in mansion['npcs']}
        visible_lists = [row['visible'] for row in self.entry['steps']
                         if row.get('op') == 'set_npc_visibility']
        self.assertTrue(visible_lists)
        for visible in visible_lists:
            for npc_name in visible:
                self.assertIn(npc_name, declared)

    def test_mansion_entry_gates_on_the_lord_presence(self):
        branches = [row for row in self.entry['steps'] if row.get('op') == 'condition']
        self.assertTrue(branches)
        self.assertEqual(branches[0]['when'], '讨董·公孙在府')
        visible_by_branch = {}
        current = None
        for row in self.entry['steps']:
            if 'name' in row:
                current = row['name']
            if row.get('op') == 'set_npc_visibility':
                visible_by_branch.setdefault(current, []).append(row['visible'])
        self.assertIn(LORD, visible_by_branch['在府入府'][0])
        self.assertNotIn(LORD, visible_by_branch['出征入府'][0])

    def test_retired_guard_dialogue_is_removed(self):
        self.assertNotIn('交谈_讨董留守校尉', self.dialogues)
        instances = _read('buildings/instances.json')['instances']
        for row in instances:
            for npc in row.get('npcs', []):
                self.assertNotEqual(npc['conversation'], '交谈_讨董留守校尉')

    def test_lord_greeting_answers_the_returning_hero(self):
        names = {row.get('name') for row in self.meeting['steps']}
        self.assertIn('凯旋问候', names)
        self.assertIn('讨董对白·公孙府已凯旋', self.meeting_doc['dialogues'])


if __name__ == '__main__':
    unittest.main()
