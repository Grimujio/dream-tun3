"""Mainline story publication metadata is compiled from direct declarations."""
import copy,json,unittest
from pathlib import Path
import story_compiler_tool_tests as _stories
from mainline_programs import compile_programs,assemble_story_graph,compile_mainline_programs
from story_compiler import runtime_story_document

class MainlineProgramTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _stories.NamedStoryTests.setUpClass();cls.authored=_stories.NamedStoryTests.authored;cls.graph=_stories.NamedStoryTests.graph
    def test_outputs_preserve_program_identity_and_actor_instances(self):
        glyphs={}
        outputs,rows,programs=compile_programs(self.authored,self.graph,glyphs)
        self.assertTrue(glyphs)
        self.assertEqual(set(rows[0]), {'program','story_file'})
        self.assertEqual(rows[0]['program'],'jiangwei');self.assertEqual(programs[0]['identity'],8)
        self.assertEqual(json.loads(outputs['jiangwei_story.json']),runtime_story_document(programs[0]))
        self.assertEqual(len(programs[0]['scene_actions']),23);self.assertEqual(len(programs[0]['dialogues']),5)
        self.assertNotIn('actor_names',self.authored['programs'][0])
    def test_scene_actions_are_owned_by_event_instructions_once(self):
        outputs,_,programs=compile_programs(self.authored,self.graph,{})
        assembled=assemble_story_graph(self.graph,programs)
        self.assertFalse(any('scene_actions' in node for node in self.graph['nodes'].values()))
        declarations=[row for node in assembled['nodes'].values() for row in node.get('scene_actions',[])]
        self.assertEqual(len(declarations),23)
        self.assertTrue(all('anchor' not in row and 'target' not in row and row['program']=='jiangwei' for row in declarations))
        self.assertNotIn('scene_actions',json.loads(outputs['jiangwei_story.json']))
        self.assertNotIn('hooks',json.loads(outputs['jiangwei_story.json']))
        with self.assertRaisesRegex(ValueError,'already assembled'):assemble_story_graph(assembled,programs)
        bad=copy.deepcopy(programs);bad[0]['scene_actions'][0]['target']='missing'
        with self.assertRaises(ValueError):assemble_story_graph(self.graph,bad)

    def test_production_driver_separates_additions_and_graph_replacement(self):
        encode=lambda value:json.dumps(value,ensure_ascii=False).encode('utf-8')
        files={'original_events.json':encode(self.graph),
               'character_packages.json':encode({'characters':[{'id':identity} for identity in set(self.authored['characters'].values())]})}
        before=dict(files)
        additions,replacements=compile_mainline_programs(Path(__file__).resolve().parents[1]/'editable_assets',files,{})
        self.assertEqual(files,before)
        self.assertEqual(set(replacements),{'original_events.json'})
        self.assertNotIn('original_events.json',additions)
        graph=json.loads(replacements['original_events.json'])
        self.assertEqual(sum(len(node.get('scene_actions',[])) for node in graph['nodes'].values()),23)
        document=json.loads(additions['jiangwei_story.json'])
        self.assertEqual(document['schema'],4);self.assertNotIn('scene_actions',document);self.assertNotIn('hooks',document)

    def test_output_collision_and_old_binding_metadata_rejected(self):
        for key, value in (('story_output','STORY_PROGRAMS.JSON'), ('font_output','jiangwei_font.json')):
            authored=copy.deepcopy(self.authored);authored['programs'][0][key]=value
            with self.subTest(field=key),self.assertRaises(ValueError):compile_programs(authored,self.graph,{})
        authored=copy.deepcopy(self.authored);authored['programs'][0]['actor_names']={}
        with self.assertRaises(ValueError):compile_programs(authored,self.graph,{})

if __name__=='__main__':unittest.main()
