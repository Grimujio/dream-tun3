"""Shared authoring compiler matrices; runtime coverage is in named_actor_regression."""
import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from event_operations import EventOperations
from event_contract import COMPILED_STORY_SCHEMA, validate_event_node
from resource_build import validate_story_graphs


class NamedAnimationCompilerTests(unittest.TestCase):
    def test_operand_shape_rejected_at_compile_boundary(self):
        move = {'op': 'move_actors', 'next': 'end', 'space': 'grid', 'speed': 2, 'targets': []}
        validate_event_node(move, 'fixture/move')
        for broken in (
            {**move, 'targets': True},
            {key: value for key, value in move.items() if key != 'speed'},
            {**move, 'unexpected': 0},
        ):
            with self.subTest(broken=broken), self.assertRaises(ValueError):
                validate_event_node(broken, 'fixture/move')

    def test_conditional_movement_requires_a_declared_cast(self):
        move = {'op': 'move_roles', 'next': 'end', 'space': 'grid', 'paths': [], 'follow_formation': True,
                'participants': [{'when': True, 'operation': {
                    'op': 'move_actor', 'actor': 'fixture/guest', 'position': [1, 0, 4]}}]}
        nodes = {'move': move, 'end': {'op': 'end'}}
        documents = {'events.json': {
            'schema': COMPILED_STORY_SCHEMA, 'nodes': nodes, 'campaign': {'triggers': []}, 'start': {'node': 'move'}, 'system_battle': 'end'}}
        with self.assertRaisesRegex(ValueError, 'conditional movement has no conditional cast for fixture/guest'):
            validate_story_graphs(documents, {})
        nodes['cast'] = {'op': 'stage_roles', 'next': 'move', 'actors': [],
                         'participants': [{'when': True, 'operation': {
                             'op': 'place_actor', 'actor': 'fixture/guest', 'position': [0, 0, 0],
                             'reference': {'kind': 'character', 'id': 8}}}]}
        validate_story_graphs(documents, {})

    def source(self, mainline):
        return {'package': 'fixture', 'characters': {'hero': 8}, 'maps': {}, 'npcs': {'sprite': 12},
                'npc_placements': {'placed': {'npc': 'sprite'}},
                'scene_actors' if mainline else 'actors': {
                    'hero': {'character': 'hero'}, 'npc': {'placement': 'placed'},
                    'bystander': {'npc': 'sprite'}}}

    def compile(self, row, mainline):
        return EventOperations(self.source(mainline), {}).compile(
            'event', row, 'fixture/event/move', 'fixture/event/end', lambda e, r: r, {})

    def test_animation_matrix_for_mainline_and_independent_shared_entry(self):
        for mainline in (False, True):
            for space in ('grid', 'pixel'):
                for speed in (1, 2, 3, 4, 32):
                    variants = [None, {}, {'freeze_grid': True}] if space == 'grid' else [
                        None, {}, {'disabled': ['hero']}, {'alternate': ['npc']},
                        {'disabled': ['hero'], 'alternate': ['hero']}]
                    for animation in variants:
                        with self.subTest(mainline=mainline, space=space, speed=speed, animation=animation):
                            row = {'name': 'move', 'op': 'move', 'space': space, 'speed': speed,
                                   'paths': [{'actor': 'hero', 'at': [0, 4], 'facing': 'west'},
                                             {'actor': 'npc', 'at': [0, 3], 'facing': 'north'}]}
                            if animation is not None:
                                row['animation'] = animation
                            before = copy.deepcopy(row)
                            node = self.compile(row, mainline)
                            self.assertEqual(row, before)
                            self.assertEqual(node['targets'][1]['actor'], 'fixture/placed')
                            self.assertEqual(node['targets'][1]['lifetime'], 'layout')
                            self.assertEqual(node['targets'][0]['actor'], 'fixture/actors/hero')
                            if animation is None:
                                self.assertNotIn('animation', node)
                            else:
                                self.assertEqual(node['animation']['freeze_grid'], animation.get('freeze_grid', False))
                                for field in ('disabled', 'alternate'):
                                    self.assertEqual(node['animation'][field], [
                                        'fixture/placed' if name == 'npc' else 'fixture/actors/' + name
                                        for name in animation.get(field, [])])

    def test_bad_animation_rejected_at_both_shared_source_entries(self):
        mutations = [
            {'animation': {'extra': True}}, {'animation': {'freeze_grid': 1}},
            {'animation': {'disabled': 'hero'}}, {'animation': {'alternate': None}},
            {'animation': {'disabled': ['hero', 'hero']}},
            {'animation': {'alternate': ['missing']}},
            {'animation': {'disabled': ['bystander']}},
            {'animation': {'disabled': ['hero'] * 9}},
            {'space': 'pixel', 'animation': {'freeze_grid': True}},
            {'space': 'grid', 'animation': {'disabled': ['hero']}},
            {'space': 'grid', 'animation': {'alternate': ['npc']}},
            {'speed': 0}, {'speed': 33}, {'speed': True}, {'speed': '2'},
        ]
        for mainline in (False, True):
            for mutation in mutations:
                with self.subTest(mainline=mainline, mutation=mutation), self.assertRaises(ValueError):
                    row = {'name': 'move', 'op': 'move', 'space': 'pixel', 'speed': 2,
                           'paths': [{'actor': 'hero', 'position': [0, 4, 8]},
                                     {'actor': 'npc', 'position': [0, 3, 0]}]}
                    row.update(mutation)
                    self.compile(row, mainline)
