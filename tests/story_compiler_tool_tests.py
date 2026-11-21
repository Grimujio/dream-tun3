"""Direct named story declarations against the current editable event namespace."""
import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import mainline_compiler_tool_tests as _mainline
from unicode_font import register
from story_compiler import compile_program,validate_composition


def probe_source(source,authored):
    draft=copy.deepcopy(source);namespace=copy.deepcopy(authored)
    draft.update(program='probe',order=200,after=['jiangwei'],conditions={'combined':{'all':[{'in_party':'guest'},{'in_party':'姜维'}]}},actors={'guest':{'character':'guest'}})
    scene=copy.deepcopy(draft['scenes'][0]);scene['when']='combined'
    scene['cast']=scene['cast'][:1];scene['cast'][0]['actor']='guest'
    scene['moves']=scene['moves'][:1];scene['moves'][0]['actor']='guest';scene['dialogues']=[]
    edit=copy.deepcopy(next(edit for row in draft['scenes'] for edit in row['dialogues'] if edit['mode']=='insert'))
    edit.update(at='guest_dialogue',mode='insert',turns=[{'speaker':'guest','text':'维领命。'}])
    draft['scenes']=[scene,{'name':'guest_scene','when':'combined','cast':[],'moves':[],'dialogues':[edit]}]
    namespace['characters']['guest']=42
    return draft,namespace


class NamedStoryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _mainline.MainlineCompilerTests.setUpClass()
        base=_mainline.MainlineCompilerTests
        cls.authored=base.source;cls.graph=base.baseline
        cls.source=cls.authored['programs'][0]['source']
        cls.program=compile_program(cls.source,cls.authored,cls.graph,8,{})
        draft,namespace=probe_source(cls.source,cls.authored)
        cls.probe=compile_program(draft,namespace,cls.graph,42,{})
    def compile(self,source=None,authored=None,graph=None):
        return compile_program(source or self.source,authored or self.authored,graph or self.graph,8,{})
    def test_approved_scenes_paths_speakers_and_text_remain_declared(self):
        self.assertEqual(len(self.source['scenes']),9)
        self.assertEqual(sum(len(scene['moves']) for scene in self.source['scenes']),14)
        self.assertEqual(sum(len(edit['turns']) for scene in self.source['scenes'] for edit in scene['dialogues']),17)
        edits=[edit for scene in self.source['scenes'] for edit in scene['dialogues']]
        for source,compiled in zip(edits,self.program['dialogues']):
            for turn,segment in zip(source['turns'],compiled['segments']):
                self.assertEqual(segment.get('speaker_id',0),self.authored['characters'].get(turn.get('speaker'),0))
                glyphs=[token['value'] for token in segment['tokens'] if token['type']=='authored_glyph']
                self.assertEqual(glyphs,[register(char) for char in turn['text'] if char!='\n'])
        self.assertNotIn('bindings',json.dumps(self.program))
        self.assertEqual(self.program['scene_actions'][0]['operations'][0]['actor'],'story.character.8')
    def test_direct_target_changes_need_no_secondary_mapping(self):
        source=copy.deepcopy(self.source);authored=copy.deepcopy(self.authored);cast=source['scenes'][0]['cast'][0]
        target=cast['target'];row=copy.deepcopy(next(row for row in authored['events'][target['event']]['steps'] if row['name']==target['step']))
        row['name']='place';row.pop('next',None);authored['events']['new_scene']={'steps':[row]}
        cast['target']={'event':'new_scene','step':'place'}
        graph=_mainline.MainlineCompilerTests.compile_source(authored)
        result=self.compile(source,authored,graph)
        self.assertEqual(result['scene_actions'][0]['target'],self.authored['package']+'/'+cast['target']['event']+'/'+cast['target']['step'])
    def test_invalid_target_operation_unknown_step_and_old_schema_rejected(self):
        source=copy.deepcopy(self.source);source['scenes'][0]['cast'][0]['target']['step']='missing'
        with self.assertRaises(ValueError):self.compile(source)
        source=copy.deepcopy(self.source);source['scenes'][0]['cast'][0]['target']=source['scenes'][0]['moves'][0]['target']
        with self.assertRaisesRegex(ValueError,'operation mismatch'):self.compile(source)
        source=copy.deepcopy(self.source);source['schema']=1
        with self.assertRaisesRegex(ValueError,'schema'):self.compile(source)
        with self.assertRaisesRegex(ValueError,'namespace'):self.compile(authored={'schema':1,'characters':{},'nodes':{},'dialogues':{}})
    def test_bad_instance_identity_and_unknown_movement_rejected(self):
        source=copy.deepcopy(self.source);source['actors']['姜维']['instance']=''
        with self.assertRaises(ValueError):self.compile(source)
        source=copy.deepcopy(self.source);source['scenes'][0]['moves'][0]['actor']='missing'
        with self.assertRaisesRegex(ValueError,'not declared'):self.compile(source)
    def test_named_conditions_and_program_composition(self):
        ordered=validate_composition([self.probe,self.program],character_ids=set(range(1,9))|{42})
        self.assertEqual([row['program'] for row in ordered],['jiangwei','probe'])
        source=copy.deepcopy(self.source);source['conditions']['已招募']={'active':'姜维'}
        self.assertEqual(self.compile(source)['scene_actions'][0]['when'],{'active':8})
        with self.assertRaisesRegex(ValueError,'Unknown story character'):validate_composition([self.program,self.probe],character_ids=set(range(1,9)))
        source=copy.deepcopy(self.source);source['conditions']['已招募']='已招募'
        with self.assertRaisesRegex(ValueError,'cycle'):self.compile(source)
    def test_callbacks_and_duplicate_targets_rejected(self):
        graph=copy.deepcopy(self.graph);identity=self.program['dialogues'][0]['dialogue']
        graph['dialogues'][identity]['segments'][-1]['end_event']=78
        with self.assertRaisesRegex(ValueError,'callback'):self.compile(graph=graph)
        probe=copy.deepcopy(self.probe);probe['scene_actions'][0]['operations'][0]['actor']='story.character.8'
        with self.assertRaisesRegex(ValueError,'Conflicting story actor hook'):validate_composition([self.program,probe])

if __name__=='__main__':unittest.main()
