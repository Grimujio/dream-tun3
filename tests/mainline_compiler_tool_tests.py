"""Current authoring contracts; all compilation stays in memory."""
import copy
import json
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import resource_build as builder
from chapter_test_source import authored_story
from character_packages import read_source
from editable_assets import WORLD_MAX_SIDE_CELLS
from source_fixture_project import prepare_fixture_declarations
from resource_build_fixture import shared_cache
from mainline_graph import compile_graph
from event_operations import compile_condition,event_edges
from story_schema import FADE_SCOPES
from event_rewards import validate_rewards
from map_progress import compile_map_progress, compile_progress_flags
from story_chapters import load_chapters


class MainlineCompilerTests(unittest.TestCase):
    def test_choice_has_exactly_two_named_exits(self):
        choices = self.rows('branch_choice')
        self.assertTrue(choices)
        for event, row in choices:
            branch = self.baseline['nodes'][self.key(event, row)]
            self.assertEqual(branch['op'], 'branch_choice')
            self.assertIn('yes', branch)
            self.assertIn('no', branch)
        choices[0][1]['third'] = choices[0][1]['yes']
        with self.assertRaises(ValueError):
            self.compile()

    def test_large_campaign_counts_and_trigger_priorities(self):
        from campaign_compiler import validate_trigger_priorities
        from event_operations import compile_condition
        namespace = {'characters': {}, 'state': {'counter': 0}}
        for value in (65535, 65536, (1 << 64) - 1):
            query = {'state': {'name': 'counter', 'at_least': value}}
            self.assertEqual(compile_condition(namespace, 'main', query)['state']['at_least'], value)
        with self.assertRaises(ValueError):
            compile_condition(namespace, 'main', {'state': {'name': 'counter', 'equals': 1 << 64}})
        triggers = [dict(on='step', map=1, order=0, name=str(i), at=[i % 128, i // 128])
                    for i in range(4097)]
        validate_trigger_priorities(triggers)
        with self.assertRaisesRegex(ValueError, 'Ambiguous'):
            validate_trigger_priorities(triggers + [dict(on='step', map=1, order=0, name='all')])
        with self.assertRaisesRegex(ValueError, 'Ambiguous'):
            validate_trigger_priorities(triggers + [dict(triggers[-1], name='duplicate')])

    def test_offscreen_geometry_is_signed_in_source_and_output(self):
        negatives=0
        for event,definition in self.source['events'].items():
            for row in definition['steps']:
                if row['op'] not in ('cast','move'):continue
                for actor in row.get('actors',row.get('paths',[])):
                    if any(value<0 for value in actor['at']):
                        negatives+=1;node=self.baseline['nodes'][self.key(event,row)]
                        compiled=node.get('actors',node.get('paths',node.get('targets',node.get('operations',[]))))
                        self.assertIn(actor['at'],[target['position'][:2] for target in compiled])
        self.assertGreater(negatives,0)
    def test_camera_and_formation_actions_have_one_shared_contract(self):
        rows=self.rows('remember_formation');self.assertTrue(rows)
        self.assertFalse(self.rows('remember_party'))
        for event,row in rows:self.assertEqual(self.baseline['nodes'][self.key(event,row)]['op'],'remember_formation')
        rows=self.rows('pan_camera');self.assertTrue(rows);self.assertFalse(self.rows('pan_to'))
        for event,row in rows:
            node=self.baseline['nodes'][self.key(event,row)]
            self.assertEqual((node['x'],node['y']),tuple(row['position']))
            self.assertEqual(node['policy'],'retarget');self.assertIs(type(node['asynchronous']),bool)
    def test_reactions_require_named_effects(self):
        rows=self.rows('reaction');self.assertTrue(rows)
        for event,row in rows:self.assertEqual(self.baseline['nodes'][self.key(event,row)]['effect'],row['effect'])
        row=rows[0][1]
        for value in (0,1,2,True,'unknown'):
            row['effect']=value
            with self.subTest(effect=value),self.assertRaises(ValueError):self.compile()
    @classmethod
    def setUpClass(cls):
        from building_compiler import compile_buildings_static
        from map_catalog import load as load_map_catalog
        from npc_conversations import compile_npc_scenes
        cls.root=builder.ROOT/'editable_assets'
        cls.files,cls.documents=prepare_fixture_declarations(cls.root,shared_cache())
        cls.source=authored_story(cls.root)
        cls.catalog=load_map_catalog(cls.root)
        validate_rewards(cls.source,cls.documents['inventory.json'],cls.documents['items.json'],cls.documents['skills.json'])
        cls.npcs=compile_npc_scenes(cls.root,read_source(cls.root,'story/npc_scenes.json'))
        cls.buildings=compile_buildings_static(cls.root,dict(cls.files),cls.npcs)
        cls.dialogues=read_source(cls.root,'story/npc_dialogues.json')
        cls.progress_flags=compile_progress_flags(cls.root,'story/flags.json')
        compile_map_progress(cls.root,'story/map_progress.json',cls.progress_flags)
        cls.baseline=cls.compile_source(cls.source)

    @classmethod
    def compile_source(cls,source):
        return compile_graph(source,
                             npc_scenes=cls.npcs,npc_dialogues=cls.dialogues,
                             buildings=cls.buildings,catalog=cls.catalog,
                             progress_flags=set(cls.progress_flags['flags']),source_root=cls.root)

    def setUp(self):self.source=copy.deepcopy(type(self).source)
    def compile(self):return self.compile_source(self.source)
    def rows(self,op):
        return [(event,row) for event,definition in self.source['events'].items()
                for row in definition['steps'] if row['op']==op]
    def key(self,event,row):return self.source['package']+'/'+event+'/'+row['name']

    def test_selected_chapter_validates_published_scenes(self):
        files = dict(self.files)
        scene = 'assets/scenes/0000_0042/scene'
        self.assertIn(scene, files)
        self.assertNotIn(scene + '.ttsc', files)
        node = {'op': 'prepare_scene', 'map': 0, 'visual': 66}
        with self.assertRaisesRegex(ValueError, 'missing scene 0/66'):
            builder.validate_event_scene(node, files, 'publication fixture')

        count, path = builder.compile_story_project(self.root, files, copy.deepcopy(self.documents), 'taodong')
        self.assertGreater(count, 0)
        self.assertEqual(path, 'story/chapters/taodong.json')
        self.assertNotIn(scene, files)
        self.assertTrue(files[scene + '.ttsc'].startswith(b'TTSC'))

    def test_selected_chapter_rejects_missing_scene(self):
        files = dict(self.files)
        del files['assets/scenes/0000_0042/scene']
        with self.assertRaisesRegex(ValueError, r'taodong\.json/.+missing scene 0/66'):
            builder.compile_story_project(self.root, files, copy.deepcopy(self.documents), 'taodong')

    def test_plot_chapters_keep_public_event_and_dialogue_ids(self):
        project = load_chapters(self.root)
        for chapter, event, dialogue in (
            ('xuzhou-chezou', '徐州-主街·曹操剧情·其三', '对白047'),
            ('jiangwei', '大地图·姜维剧情', '对白255'),
        ):
            with self.subTest(chapter=chapter):
                path = f'story/chapters/{chapter}.json'
                self.assertEqual(project.location('主线', 'events', event), path)
                self.assertEqual(project.location('主线', 'dialogues', dialogue), path)
                self.assertIn(f'主线/{event}/步骤000', self.baseline['nodes'])
                self.assertIn(f'主线/dialogues/{dialogue}', self.baseline['dialogues'])

    def test_named_graph_and_roles_have_no_binding_table(self):
        graph=self.baseline
        self.assertEqual(graph['roles'],self.source['actors'])
        for node in graph['nodes'].values():
            for target in event_edges(node):self.assertIn(target,graph['nodes'])
        self.assertNotIn('source_pc',json.dumps(graph))
        self.assertNotIn('source_opcode',json.dumps(self.source))

    def test_declared_progress_flags_compile_in_conditions_and_variants(self):
        flag=self.progress_flags['flags'][0]
        compound={'all':[{'flag':flag},{'any':[{'not':{'flag':flag}},True]}]}
        self.source['events']['flag fixture']={'steps':[
            {'name':'步骤000','op':'condition','when':compound,'yes':'$end','no':'$end'}]}
        profile=next(profile for profile in self.source['dialogues'].values()
                     if isinstance(profile,dict) and profile.get('variants'))
        variant=copy.deepcopy(profile['variants'][0]);variant['when']={'flag':flag}
        profile['variants'].append(variant)
        graph=self.compile()
        row=graph['nodes'][self.source['package']+'/flag fixture/步骤000']
        self.assertEqual(row['when'],{'all':[{'flag':flag},{'any':[{'not':{'flag':flag}},True]}]})
        compiled=graph['dialogues'][self.source['package']+'/dialogues/'+next(
            alias for alias,value in self.source['dialogues'].items() if value is profile)]
        self.assertEqual(compiled['variants'][-1]['when'],{'flag':flag})

    def test_undeclared_progress_flags_are_rejected(self):
        for query in ({'flag':'未声明·讨董'},{'any':[True,{'not':{'flag':'未声明·讨董'}}]}):
            with self.subTest(query=query),self.assertRaisesRegex(ValueError,'Unknown progress flag'):
                compile_condition(self.source,self.source['package'],query,
                                  progress_flags=set(self.progress_flags['flags']))
        self.source['events']['flag fixture']={'steps':[
            {'name':'步骤000','op':'condition','when':{'flag':'未声明·讨董'},'yes':'$end','no':'$end'}]}
        with self.assertRaisesRegex(ValueError,'Unknown progress flag'):
            self.compile()

    def test_mainline_npc_references_accept_the_full_byte_range(self):
        self.source['npcs']['NPC255']=255
        self.source['scene_actors']['高编号']={'npc':'NPC255'}
        self.source['events']['npc255 fixture']={'steps':[
            {'name':'步骤000','op':'cast','actors':[{'actor':'高编号','at':[0,0],'facing':'north'}]},
            {'name':'步骤001','op':'end'}]}
        graph=self.compile()
        operation=graph['nodes'][self.source['package']+'/npc255 fixture/步骤000']['operations'][0]
        self.assertEqual(operation['reference'],{'kind':'npc','id':255})
        self.source['npcs']['NPC255']=256
        with self.assertRaises(ValueError):
            self.compile()

    def test_animation_policies_use_role_names_and_boolean_freeze(self):
        for event,row in self.rows('grid_walk_animation'):
            node=self.baseline['nodes'][self.key(event,row)]
            self.assertIs(type(node['frozen']),bool)
            self.assertEqual(node['frozen'],row['frozen'])
            self.assertNotIn('value',node)
        for event,row in self.rows('pixel_walk_animation'):
            node=self.baseline['nodes'][self.key(event,row)]
            self.assertEqual(node['disabled_roles'],row['disabled_roles'])
            self.assertTrue(set(node['disabled_roles'])<=set(self.source['actors']))
            self.assertNotIn('value',node)
        self.assertNotIn('symbols',self.source)
        self.assertNotIn('actor_masks',self.source)
        self.assertFalse(self.rows('set_animation_disabled'))

    def test_animation_policy_rejects_bad_types_duplicates_and_unknown_roles(self):
        event,original=self.rows('pixel_walk_animation')[0]
        for roles in (0,None,'hero',[False],['missing'],[self.source['actors'][0]]*2):
            with self.subTest(roles=roles):
                original['disabled_roles']=roles
                with self.assertRaises(ValueError):self.compile()
        self.source=copy.deepcopy(type(self).source)
        _,row=self.rows('grid_walk_animation')[0]
        for frozen in (0,1,None,'yes',[]):
            row['frozen']=frozen
            with self.subTest(frozen=frozen),self.assertRaises(ValueError):self.compile()

    def test_effect_declarations_reach_shared_runtime_operations(self):
        for op in ('field_wave','fade_settings','scene_sequence'):
            self.assertTrue(self.rows(op))
            for event,row in self.rows(op):
                node=self.baseline['nodes'][self.key(event,row)]
                self.assertEqual(node['op'],op)
                if op=='field_wave':self.assertEqual(node['mode'],row['mode']);self.assertNotIn('value',node)
                elif op=='fade_settings':
                    self.assertEqual(node['mask'],sum(1<<bank for bank in FADE_SCOPES[row['scope']]))
                    self.assertEqual(node['rate'],row['interval']-1)
                else:
                    self.assertEqual(node['enabled'],row['enabled']);self.assertEqual(node['phase'],row['phase'])
        for op in ('set_screen_effect','set_fade_parameters','set_palette_effect'):
            self.assertFalse(self.rows(op))
        for table in ('symbols','screen_effects','fades'):self.assertNotIn(table,self.source)

    def test_removed_numeric_actions_are_not_accepted(self):
        for op,operand in (('set_animation_disabled',{'actors_mask':'old_mask'}),
                           ('set_screen_effect',{'effect':'old_effect'}),
                           ('set_fade_parameters',{'fade':'old_fade'}),
                           ('set_palette_effect',{'effect':256})):
            self.source=copy.deepcopy(type(self).source)
            event=next(iter(self.source['events']))
            self.source['events'][event]['steps'][0]={'name':'old_action','op':op,**operand}
            with self.subTest(op=op),self.assertRaises(ValueError):self.compile()

    def test_named_objects_steps_and_progress_counter_compile(self):
        from event_resources import validate_resources
        validate_resources(self.source,self.documents)
        known={row['name'] for row in self.documents['decorations.json']['objects']}
        self.assertFalse(self.rows('toggle_scene_object'))
        self.assertFalse(self.rows('scene_overlay'))
        rows=self.rows('building_command');self.assertTrue(rows)
        for event,row in rows:
            node=self.baseline['nodes'][self.key(event,row)]
            self.assertEqual(node['op'],'building_command')
            self.assertEqual((node['building'],node['part'],node['action']),
                             (row['building'],row['part'],row['action']))
        self.assertTrue(set(self.baseline['start']['visible_objects'])<=known)
        self.assertNotIn('scenery_mask',self.baseline['start'])
        for event,row in self.rows('step_actor'):
            node=self.baseline['nodes'][self.key(event,row)]
            self.assertEqual(node['actor'],row['actor']);self.assertEqual(node['direction'],row['direction'])
        for event,row in self.rows('count_progress'):
            node=self.baseline['nodes'][self.key(event,row)]
            self.assertEqual(node['flags'],row['flags']);self.assertEqual(node['sound'],4)
        increments=self.rows('increment_variable');self.assertTrue(increments)
        for event,row in increments:
            node=self.baseline['nodes'][self.key(event,row)]
            self.assertEqual(node['key'],self.source['package']+'/'+row['state'])
            self.assertEqual(node['value'],1)
        self.assertTrue(any(node['op']=='condition' and 'at_least' in node.get('when',{}).get('state',{})
                            for node in self.baseline['nodes'].values()))

    def test_bad_named_scene_declarations_rejected(self):
        from event_resources import validate_resources
        for disabled in ([],['missing'],self.rows('branch_flag_count')[0][1]['flags']*2):
            self.source=copy.deepcopy(type(self).source)
            _,row=self.rows('branch_flag_count')[0];row['flags']=disabled
            with self.subTest(flags=disabled),self.assertRaises(ValueError):self.compile()
        self.source=copy.deepcopy(type(self).source)
        _,row=self.rows('step_actor')[0];row['direction']=1
        with self.assertRaises(ValueError):self.compile()
        self.source=copy.deepcopy(type(self).source)
        self.source['world']['start']['visible_objects']=['missing']
        with self.assertRaises(ValueError):validate_resources(self.source,self.documents)
        for identity in ('missing',{'group':0,'index':0}):
            self.source=copy.deepcopy(type(self).source)
            self.source['resources']['scene_objects']['bad']=identity
            with self.subTest(identity=identity),self.assertRaises(ValueError):validate_resources(self.source,self.documents)

    def test_runtime_has_consumer_for_each_compiled_operation(self):
        import re
        consumers=set()
        for path in ('src/story/event_actions.cpp','src/story/scene_actions.cpp','src/story/events.cpp'):
            source=(builder.ROOT/path).read_text(encoding='utf-8')
            consumers.update(re.findall(r'op\s*==\s*"([^" ]+)"',source))
            consumers.update(re.sub(r'(?<!^)(?=[A-Z])','_',name).lower()
                             for name in re.findall(r'case\s+StoryOp::([A-Za-z0-9_]+)\s*:',source))
        missing={node['op'] for node in self.baseline['nodes'].values()}-consumers
        self.assertFalse(missing)
        self.assertFalse(self.rows('set_animation_flags'))
        # This is a static dispatch inventory, not runtime branch coverage.

    def test_role_pose_range_matches_scene_model(self):
        for op in ('set_pose','cast','move'):
            for pose in (17,255):
                self.source=copy.deepcopy(type(self).source)
                _,row=self.rows(op)[0]
                if op=='set_pose':row['pose']=pose
                elif op=='cast':row['actors'][0]['facing']=pose
                else:row['paths'][0]['facing']=pose
                with self.subTest(op=op,pose=pose),self.assertRaises(ValueError):self.compile()

    def test_role_batches_reject_duplicate_targets_before_publication(self):
        for op,field in (('cast','actors'),('move','paths')):
            self.source=copy.deepcopy(type(self).source)
            _,row=self.rows(op)[0]
            row[field].append(copy.deepcopy(row[field][0]))
            with self.subTest(op=op),self.assertRaisesRegex(ValueError,'Duplicate'):
                self.compile()

    def test_scene_commands_require_complete_operands(self):
        for op,missing in (('position_actor','x'),('position_actor','y'),('walk_leader','position'),('branch_facing','targets')):
            self.source=copy.deepcopy(type(self).source)
            _,row=self.rows(op)[0];del row[missing]
            with self.subTest(op=op,missing=missing),self.assertRaises(ValueError):self.compile()

    def test_conditional_cast_rejects_bad_operands_during_compilation(self):
        for bad in ('scene_actions', 'reference_field', 'duplicate_actor', 'wrong_operation'):
            self.source=copy.deepcopy(type(self).source)
            row=next(row for event in self.source['events'].values() for row in event['steps'] if row.get('participants'))
            if bad=='scene_actions':
                row['scene_actions']=[]
            elif bad=='reference_field':
                row['participants'][0]['reference']={'kind':'npc','id':1}
            elif bad=='duplicate_actor':
                row['participants'].append(copy.deepcopy(row['participants'][0]))
            else:
                row.update(op='wait',ticks=1)
            with self.subTest(bad=bad),self.assertRaises(ValueError):self.compile()

    def test_scene_commands_reject_unexecutable_speed_coordinates_and_choices(self):
        for op,field,value in (('set_walk_speed','speed',33),('set_walk_speed','speed',256),
                               ('walk_leader','speed',33),
                               ('walk_leader','position',[WORLD_MAX_SIDE_CELLS,0]),
                               ('walk_leader','position',[0,WORLD_MAX_SIDE_CELLS]),
                               ('walk_leader','followers','unknown'),('walk_leader','await_arrival',1),
                               ('branch_facing','targets',{}),('branch_facing','targets',{'256':'$end'}),
                               ('branch_facing','targets',{'01':'$end'})):
            self.source=copy.deepcopy(type(self).source)
            _,row=self.rows(op)[0];row[field]=value
            with self.subTest(op=op,field=field,value=value),self.assertRaises(ValueError):self.compile()

    def test_scene_commands_accept_speed_three(self):
        commands = [('set_walk_speed', 'value'), ('walk_leader', 'speed')]
        expected = {}
        for operation, operand in commands:
            event, row = self.rows(operation)[0]
            row['speed'] = 3
            expected[self.key(event, row)] = operand
        nodes = self.compile()['nodes']
        for key, operand in expected.items():
            self.assertEqual(nodes[key][operand], 3)

    def test_editing_delay_changes_only_selected_operand(self):
        event,row=next((e,r) for e,r in self.rows('wait') if r['ticks']<65535)
        key=self.key(event,row);row['ticks']+=1
        graph=self.compile();expected=copy.deepcopy(self.baseline)
        expected['nodes'][key]['value']+=1
        self.assertEqual(graph,expected)

    def test_inserted_step_uses_names_and_preserves_successor(self):
        event,definition=next((e,d) for e,d in self.source['events'].items()
                              if len(d['steps'])>1 and 'next' not in d['steps'][0]
                              and d['steps'][0]['op'] not in ('end','invalid','select'))
        rows=definition['steps'];first,second=rows[:2]
        inserted={'name':'inserted_wait','op':'wait','ticks':2};rows.insert(1,inserted)
        graph=self.compile();key=self.key(event,inserted)
        self.assertEqual(graph['nodes'][self.key(event,first)]['next'],key)
        self.assertEqual(graph['nodes'][key]['next'],self.key(event,second))

    def test_unknown_step_role_and_resource_alias_rejected(self):
        row=next(iter(self.source['events'].values()))['steps'][0];row['next']='missing'
        with self.assertRaisesRegex(ValueError,'Unknown event step'):self.compile()
        self.source=copy.deepcopy(type(self).source)
        _,row=self.rows('set_pose')[0];row['actor']='missing'
        with self.assertRaisesRegex(ValueError,'Unknown mainline scene role'):self.compile()
        self.source=copy.deepcopy(type(self).source)
        _,row=self.rows('music')[0];row['track']='missing'
        with self.assertRaisesRegex(ValueError,'Unknown .*resource alias'):self.compile()

    def test_compiler_reads_only_editable_inputs(self):
        original=Path.open
        def guard(path,*args,**kwargs):
            if path.resolve().is_relative_to(builder.ROOT/'content'):
                raise AssertionError('Compiler read runtime content')
            return original(path,*args,**kwargs)
        with patch.object(Path,'open',guard):self.assertEqual(self.compile(),self.baseline)


if __name__=='__main__':unittest.main()
