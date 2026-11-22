"""Current named NPC authoring and source scenario compilation, all in memory."""
import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from character_packages import encode
from resource_build import ROOT
from source_fixture_project import prepare_fixture_declarations
from npc_conversation_fixture import sources,compile_fixture

class NpcConversationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root=ROOT/'editable_assets';files,cls.documents=prepare_fixture_declarations(cls.root)
        cls.files={**files,**{name:encode(doc) for name,doc in cls.documents.items()}}
        manifest=json.loads((cls.root/'characters/packages.json').read_text(encoding='utf-8'))
        cls.files['character_packages.json']=encode({'characters':[{'id':row['id']} for row in manifest['packages']]})
        cls.cases={mode:compile_fixture(cls.root,cls.files,cls.documents,mode) for mode in ('choice','next','end')}
    def test_named_scene_dialogue_and_entry_use_no_old_catalog_bindings(self):
        case=self.cases['choice'];resources=case['resources'];graph=resources['original_events.json']
        npc=next(actor for scene in resources['npc_scenes.json']['maps'].values() for actor in scene['actors'] if actor['name']==case['npc'])
        self.assertEqual(npc['conversation'],case['group'])
        group=resources['npc_dialogues.json']['groups'][case['group']]
        profile=group['profiles'][case['stage']]
        self.assertEqual(profile['continuation'],{'yes':'问话任务/接受/补药','no':'问话任务/拒绝/登记'})
        start=graph['start'];self.assertEqual(graph['entries'][str(start['map']//256)][str(start['event'])],'主线/问话开场/结束')
        self.assertNotIn('roots',graph);self.assertNotIn('root',case)
        self.assertNotIn('reference_catalog.json',resources)
        self.assertEqual(sum(len(node.get('participants',[])) for node in graph['nodes'].values()),23)
    def test_all_continuation_modes_and_segments_compile(self):
        for mode,case in self.cases.items():
            profile=case['resources']['npc_dialogues.json']['groups'][case['group']]['profiles'][case['stage']]
            self.assertEqual(len(profile['segments']),2);self.assertEqual(profile['segments'][0]['end_event'],255)
            self.assertEqual(profile['segments'][-1]['end_event'],78 if mode=='choice' else 0)
            if mode=='end':self.assertNotIn('continuation',profile)
            elif mode=='next':self.assertEqual(profile['continuation'],{'next':'问话任务/接受/补药'})
    def test_service_cases_keep_named_shop_and_fee_restore_actions(self):
        resources=self.cases['choice']['resources'];graph=resources['original_events.json']
        self.assertEqual(graph['nodes']['主线/夹具住宿/休息'],{'op':'inn_restore','value':10,'next':'主线/夹具住宿/结束'})
        self.assertEqual(graph['nodes']['主线/夹具商店/购物']['op'],'shop')
        group=resources['npc_dialogues.json']['groups']['夹具住宿']['profiles']['服务']
        self.assertEqual(group['continuation'],{'yes':'主线/夹具住宿/休息','no':'主线/夹具拒绝住宿/结束'})
    def test_unknown_target_group_and_duplicate_identity_are_rejected(self):
        for mutation in ('target','group','duplicate'):
            declaration=sources(self.root,self.files)
            if mutation=='target':declaration['npc_dialogues']['groups'][declaration['group']]['stages'][0]['finish']['yes']['event']='missing'
            else:
                scene=next(scene for scene in declaration['npc_scenes']['maps'].values() if any(actor['name']==declaration['npc'] for actor in scene['actors']))
                actor=next(actor for actor in scene['actors'] if actor['name']==declaration['npc'])
                if mutation=='group':actor['conversation']='missing'
                else:scene['actors'].append(copy.deepcopy(actor))
            with self.subTest(mutation=mutation),self.assertRaises(ValueError):compile_fixture(self.root,self.files,self.documents,declarations=declaration)

if __name__=='__main__':unittest.main()
