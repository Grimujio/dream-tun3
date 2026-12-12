"""Transient actor flow across authored branches and linked continuations."""

from pathlib import Path
import sys
import unittest


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from story_actor_flow import validate_actor_flow


ENTRY = '主线/入城'
CAST = '主线/入城/布置守卫'
MOVE = '主线/入城/移动守卫'
END = '主线/入城/结束'
ACTOR = '主线/actors/守卫'


def cast(next_step):
    return {'op': 'cast_actors', 'operations': [{'actor': ACTOR}], 'next': next_step}


def fixture(when):
    return {'events.json': {'schema': 7, 'start': {'node': ENTRY}, 'nodes': {
        ENTRY: {'op': 'condition', 'when': when, 'yes': CAST, 'no': MOVE, 'next': CAST},
        CAST: cast(END),
        MOVE: {'op': 'move_actors', 'targets': [{'actor': ACTOR}], 'next': END},
        END: {'op': 'end'},
    }}}


class StoryActorFlowTests(unittest.TestCase):
    def test_cast_in_sibling_branch_does_not_supply_move(self):
        for condition in (False, {'flag': '通行证持久键'}):
            with self.subTest(condition=condition):
                with self.assertRaisesRegex(ValueError, MOVE + '.*' + ACTOR):
                    validate_actor_flow(fixture(condition))

    def test_constant_condition_skips_unreachable_move(self):
        validate_actor_flow(fixture(True))

    def test_possible_cast_on_one_incoming_arm_is_allowed(self):
        documents = fixture({'flag': '通行证持久键'})
        documents['events.json']['nodes'][CAST]['next'] = MOVE
        validate_actor_flow(documents)

    def test_cross_event_handoff_preserves_potential_cast(self):
        documents = fixture(False)
        graph = documents['events.json']
        entrance = '主线/更衣室'
        graph['start']['node'] = entrance
        graph['nodes'][entrance] = cast(ENTRY)
        validate_actor_flow(documents)

    def test_layout_actor_and_custom_runtime_name_are_outside_cast_analysis(self):
        documents = fixture(False)
        nodes = documents['events.json']['nodes']
        nodes[MOVE]['targets'][0]['lifetime'] = 'layout'
        validate_actor_flow(documents)

        nodes[MOVE]['targets'] = [{'actor': 'role/守卫'}]
        nodes[CAST]['operations'] = [{'actor': 'role/守卫'}]
        validate_actor_flow(documents)

    def test_map_entrance_checks_cast_and_npc_resume_allows_inherited_actor(self):
        documents = fixture(False)
        documents['events.json']['start']['node'] = END
        documents['map_triggers.json'] = {'scenes': {'城门': {'7': {'target': ENTRY}}}}
        documents['map_progress.json'] = {'maps': {'城门': [{'trigger': None}]}}
        with self.assertRaisesRegex(ValueError, MOVE):
            validate_actor_flow(documents)

        documents['npc_dialogues.json'] = {'groups': {'守卫答话': {'profiles': {
            '普通': {'continuation': {'next': {'regions': {'1': MOVE}}}},
        }}}}
        validate_actor_flow(documents)

    def test_detached_event_has_no_synthetic_region_entrance(self):
        documents = fixture(False)
        documents['events.json']['start']['node'] = '主线/开场'
        documents['events.json']['nodes']['主线/开场'] = {'op': 'end'}
        validate_actor_flow(documents)

    def test_conditional_participant_placement_might_supply_actor(self):
        documents = fixture(False)
        documents['events.json']['nodes'][ENTRY]['participants'] = [{
            'when': {'flag': '先布置守卫持久键'},
            'operation': {'op': 'place_actor', 'actor': ACTOR},
        }]
        validate_actor_flow(documents)


if __name__ == '__main__':
    unittest.main()
