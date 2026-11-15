"""Shared authoring compiler matrices; runtime coverage is in named_actor_regression."""
import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from event_operations import EventOperations


class NamedAnimationCompilerTests(unittest.TestCase):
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
                for speed in (1, 2, 4):
                    variants = [None, {}, {'freeze_grid': True}] if space == 'grid' else [
                        None, {}, {'disabled': ['hero']}, {'alternate': ['npc']},
                        {'disabled': ['hero'], 'alternate': ['hero']}]
                    for animation in variants:
                        with self.subTest(mainline=mainline, space=space, speed=speed, animation=animation):
                            row = {'name': 'move', 'op': 'move', 'space': space, 'speed': speed,
                                   'paths': [{'actor': 'hero', 'position': [0, 4, 8]},
                                             {'actor': 'npc', 'position': [0, 3, 0]}]}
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
            {'speed': 0}, {'speed': 3}, {'speed': True}, {'speed': '2'},
        ]
        for mainline in (False, True):
            for mutation in mutations:
                with self.subTest(mainline=mainline, mutation=mutation), self.assertRaises(ValueError):
                    row = {'name': 'move', 'op': 'move', 'space': 'pixel', 'speed': 2,
                           'paths': [{'actor': 'hero', 'position': [0, 4, 8]},
                                     {'actor': 'npc', 'position': [0, 3, 0]}]}
                    row.update(mutation)
                    self.compile(row, mainline)
