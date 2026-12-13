"""Value boundaries in the shared compiler used by both event entry families."""
import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from editable_assets import WORLD_MAX_SIDE_CELLS
from event_operations import EventOperations
from event_resources import battle_argument


class SharedOperationBoundaries(unittest.TestCase):
    def test_battles_require_named_typed_declarations(self):
        for old in (0, 1, 65535, 256, True):
            with self.subTest(old=old), self.assertRaises(ValueError):
                battle_argument(old)
        self.assertEqual(battle_argument({'kind': 1}), 1)
        self.assertIsNone(battle_argument({'encounter': True}))
        source=self.source('actors')
        source['battles']={'对战':{'kind':1},'遭遇':{'encounter':True}}
        self.assertEqual(self.compile(source,{'op':'battle','battle':'对战'})['value'],1)
        self.assertNotIn('value',self.compile(source,{'op':'battle','battle':'遭遇'}))
        for row in ({'op':'battle','argument':0}, {'op':'battle','argument':{'kind':1}},
                    {'op':'battle','battle':'对战','argument':0}):
            with self.subTest(row=row),self.assertRaises(ValueError):self.compile(source,row)
    def test_pixel_geometry_preserves_signed_coordinates(self):
        source=self.source('actors')
        cast=self.compile(source,{'op':'cast','actors':[{'actor':'临时','at':[-32,-64],'facing':'north'}]})
        self.assertEqual(cast['operations'][0]['position'],[-32,-64,0])
        move=self.compile(source,{'op':'move','space':'pixel','paths':[{'actor':'临时','at':[-4,-32],'facing':'east'}]})
        self.assertEqual(move['targets'][0]['position'],[-4,-32,12])
        state=self.compile(source,{'op':'actor_state','actors':[{'actor':'临时','position':[-64,-96]}]})
        self.assertEqual(state['targets'][0]['position'],[-64,-96])
        grid=self.compile(source,{'op':'move','space':'grid','paths':[{'actor':'临时','at':[-1,-2],'facing':'north'}]})
        self.assertEqual(grid['targets'][0]['position'],[-1,-2,0])
        with self.assertRaises(ValueError):self.compile(source,{'op':'move','space':'grid','paths':[{'actor':'临时','at':[-32769,0],'facing':'north'}]})
    def test_named_scene_batches_are_not_limited_by_party_capacity(self):
        for table in ('scene_actors','actors'):
            source=self.source(table);names=['crowd-'+str(n) for n in range(40)]
            source[table].update({name:{'npc':'向导'} for name in names})
            nodes=[self.compile(source,{'op':'cast','actors':[{'actor':name,'at':[0,0],'facing':'north'} for name in names]})]
            for effect in ('pulse','cycle','drift'):
                nodes.append(self.compile(source,{'op':'actor_reaction','actors':names,'effect':effect}))
            nodes.append(self.compile(source,{'op':'actor_state','actors':[{'actor':name,'facing':'north'} for name in names]}))
            nodes.append(self.compile(source,{'op':'move','paths':[{'actor':name,'at':[0,0],'facing':'north'} for name in names]}))
            nodes.append(self.compile(source,{'op':'release_actors','actors':names}))
            for node in nodes:self.assertEqual(len(node.get('targets',node.get('operations',[]))),40)
    @staticmethod
    def source(table):
        return {'package': table, 'characters': {'英雄': 1}, 'npcs': {'向导': 2, '大图': 12},
                'maps': {}, 'items': {}, 'state': {},
                'npc_placements': {'原位': {'npc': '向导'}},
                table: {'地图': {'placement': '原位'}, '临时': {'character': '英雄'},
                        '高号': {'npc': '大图'}}}

    @staticmethod
    def compile(source, row):
        return EventOperations(source, {}).compile('流程', dict(name='边界', **row),
                                                   'probe', 'end', lambda event, target: target, {})

    def test_camera_and_actor_bad_values(self):
        bad = []
        for position in ([0], [0, 0, 0], [-1, 0], [WORLD_MAX_SIDE_CELLS, 0], [0, True]):
            bad.append({'op': 'pan_camera', 'position': position})
        for speed in (True, -1, 3, 5, None):
            bad.append({'op': 'pan_camera', 'position': [0, 0], 'speed': speed})
        for asynchronous in (0, 1, None, 'yes'):
            bad.append({'op': 'pan_camera', 'position': [0, 0], 'asynchronous': asynchronous})
        for policy in (0,True,None,'replace'):
            bad.append({'op':'pan_camera','position':[0,0],'policy':policy})
        for edits in ([], [{'actor': 'missing', 'facing': 'north'}], [{'actor': '临时'}],
                      [{'actor': '临时', 'facing': 'north'}] * 2,
                      [{'actor': '临时', 'facing': 'north'}] * 9,
                      [{'actor': '临时', 'at': [0]}],
                      [{'actor': '临时', 'at': [-1048577, 0]}],
                      [{'actor': '临时', 'at': [1048577, 0]}],
                      [{'actor': '临时', 'facing': True}], [{'actor': '临时', 'facing': 'nowhere'}],
                      [{'actor': '临时', 'facing': 'north', 'frame': 4}],
                      [{'actor': '高号', 'pose': 'special'}],
                      [{'actor': '临时', 'facing': 'north', 'extra': 1}]):
            bad.append({'op': 'actor_state', 'actors': edits})
        for actors in ([], ['missing'], ['临时', '临时'], ['临时'] * 9):
            bad.append({'op': 'actor_reaction', 'actors': actors, 'effect': 'pulse'})
            bad.append({'op': 'release_actors', 'actors': actors})
        for effect in (-1, 0, 1, 2, 3, True, None, "unknown"):
            bad.append({'op': 'actor_reaction', 'actors': ['地图'], 'effect': effect})
        bad.append({'op': 'release_actors', 'actors': ['地图']})
        for table in ('scene_actors', 'actors'):
            source = self.source(table)
            for row in bad:
                before = copy.deepcopy(source)
                with self.subTest(table=table, row=row), self.assertRaises(ValueError):
                    self.compile(source, row)
                self.assertEqual(source, before)
            for speed in (0, 1, 2, 4):
                node = self.compile(source, {'op': 'pan_camera', 'position': [0, WORLD_MAX_SIDE_CELLS - 1],
                                             'speed': speed, 'asynchronous': True})
                self.assertEqual(node['speed'], speed)
                self.assertEqual(node['policy'],'start')
            node=self.compile(source,{'op':'pan_camera','position':[1,1],'policy':'retarget'})
            self.assertEqual(node['policy'],'retarget')
            for effect in ("pulse", "cycle", "drift"):
                node = self.compile(source, {'op': 'actor_reaction', 'actors': ['地图', '临时'], 'effect': effect})
                self.assertEqual(len(node['targets']), 2)

    def test_npc_jump_domain_uses_declared_sprite_frames(self):
        for table in ('scene_actors', 'actors'):
            with tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                (root / 'actors/world_jumps').mkdir(parents=True)
                (root / 'actors/world_jumps/manifest.json').write_text(json.dumps({
                    'schema': 1,
                    'entries': [{'name': 'source/world/jumps/actor_07.atlas'}],
                }), encoding='utf-8')
                for identity in (1, 7, 8, 49):
                    source = self.source(table)
                    source['npcs']['大图'] = identity
                    source['npc_placements']['高位'] = {'npc': '大图', 'when': False}
                    source[table]['高号'] = {'placement': '高位'}
                    row = {'op': 'actor_state', 'actors': [{'actor': '高号', 'pose': 'special'}]}
                    compile_with_root = lambda: EventOperations(
                        source, {}, source_root=root).compile(
                            '流程', dict(name='边界', **row), 'probe', 'end',
                            lambda event, target: target, {})
                    if identity == 7:
                        self.assertEqual(compile_with_root()['targets'][0]['pose'], 16)
                    else:
                        with self.subTest(table=table, identity=identity), \
                                self.assertRaisesRegex(ValueError, 'NPC jump pose'):
                            compile_with_root()

    def test_named_scene_objects_are_dynamic_and_reject_old_indices(self):
        from event_resources import validate_resources,validate_scene_objects
        from map_catalog import MapCatalog,MapRecord,SceneRecord
        catalog=MapCatalog(
            {'测试/营地':MapRecord('测试/营地',1,1)},
            {'测试/营地/主场景':SceneRecord('测试/营地/主场景','测试/营地',0,False)})
        definitions={'schema':4,'effect_frames':{'screen_overlay':{'first':63,'count':4},
                                                  'scene_sequence':{'first':76,'count':9},
                                                  'falling':{'first':93,'count':5}},
                     'banks':[{'name':'营地','frames':[1],'maps':['测试/营地']}],'screen_commands':[],
                     'objects':[{'name':'object-'+str(i),'map':'测试/营地','x':i,'y':32,'frame':1} for i in range(80)]}
        documents={'decorations.json':definitions}
        source={'resources':{'scene_objects':{'last':'object-79'}},
                'world':{'start':{'visible_objects':['object-79']}}}
        validate_resources(source,documents)
        node=self.compile({**self.source('actors'),**source},
                          {'op':'scene_object','object':'last','visible':True})
        self.assertEqual(node['object'],'object-79');self.assertNotIn('value',node)
        duplicate=copy.deepcopy(definitions);duplicate['objects'].append(copy.deepcopy(duplicate['objects'][0]))
        with self.assertRaisesRegex(ValueError,'Duplicate scene object'):validate_scene_objects(duplicate,catalog=catalog)
        for reference in (0,True,{'group':0,'index':0},'missing'):
            draft=copy.deepcopy(source);draft['resources']['scene_objects']['last']=reference
            with self.subTest(reference=reference),self.assertRaises(ValueError):
                validate_resources(draft,documents)
        for visible in ([False],['missing'],['object-79','object-79']):
            draft=copy.deepcopy(source);draft['world']['start']['visible_objects']=visible
            with self.subTest(visible=visible),self.assertRaises(ValueError):
                validate_resources(draft,documents)

    def test_named_counter_conditions_reject_ambiguous_or_unknown_state(self):
        from event_operations import compile_condition
        source={**self.source('actors'),'state':{'visits':0}}
        row=self.compile(source,{'op':'increment_variable','state':'visits','value':1})
        self.assertEqual(row['key'],'actors/visits');self.assertEqual(row['value'],1)
        condition=compile_condition(source,'actors',{'state':{'name':'visits','at_least':3}})
        self.assertEqual(condition,{'state':{'name':'actors/visits','at_least':3}})
        for value in ({'name':'missing','at_least':3},{'name':'visits'},
                      {'name':'visits','equals':0,'at_least':3},{'name':'visits','at_least':True}):
            with self.subTest(value=value),self.assertRaises(ValueError):compile_condition(source,'actors',{'state':value})

    def test_wave_modes_are_named_without_runtime_bit_masks(self):
        for mode in ('off','grow','shrink'):
            node=self.compile(self.source('actors'),{'op':'field_wave','mode':mode})
            self.assertEqual(node['mode'],mode);self.assertNotIn('value',node)
        with self.assertRaises(ValueError):self.compile(self.source('actors'),{'op':'field_wave','value':3})

    def test_effect_and_scenery_bad_values(self):
        bad = []
        for value in (None, True, 0, 2, 'invalid'):
            bad.append({'op': 'field_wave', 'mode': value})
        for op in ('palette_pulse', 'screen_overlay', 'scene_sequence'):
            for value in (None, 0, 1, 'yes'):
                row = {'op': op, 'enabled': value}
                if op == 'scene_sequence':
                    row['phase'] = 0
                bad.append(row)
        for phase in (None, True, -1, 31):
            bad.append({'op': 'scene_sequence', 'enabled': True, 'phase': phase})
        for scope in ('', 'unknown', 0, None):
            bad.append({'op': 'fade_settings', 'scope': scope, 'interval': 1})
        for interval in (0, 3, 257, True):
            bad.append({'op': 'fade_settings', 'scope': 'all', 'interval': interval})
        for visible in (None, 0, 1, 'yes'):
            bad.append({'op': 'scene_object', 'object': 'missing', 'visible': visible})
        bad.append({'op': 'scene_object', 'object': 'missing', 'visible': True})
        for table in ('scene_actors', 'actors'):
            source = self.source(table)
            for row in bad:
                before = copy.deepcopy(source)
                with self.subTest(table=table, row=row), self.assertRaises(ValueError):
                    self.compile(source, row)
                self.assertEqual(source, before)


if __name__ == '__main__':
    unittest.main()
