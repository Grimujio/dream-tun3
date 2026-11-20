"""Cross-package fixture compilation through the current source contracts."""
import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT,source_data
from character_packages import encode,read_source
from event_operations import event_edges
from economy_compiler import compile_economy
import unified_event_fixture as linked
import event_reward_fixture as rewards
import npc_conversation_fixture as merchants

class SourceProjectFixtures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root=ROOT/'editable_assets';files,cls.documents=source_data(cls.root)
        cls.files={**files,**{name:encode(value) for name,value in cls.documents.items()}}
        for name,data in compile_economy(cls.root,cls.files).items():
            cls.files[name]=data
            if name in cls.documents:cls.documents[name]=json.loads(data)
        manifest=read_source(cls.root,'characters/packages.json')
        cls.files['character_packages.json']=encode({'characters':[{'id':row['id']} for row in manifest['packages']]})
    def test_mainline_and_independent_packages_link_without_entry_bindings(self):
        before=dict(self.files);fixture=linked.compile_fixture(self.root,self.files,self.documents)
        resources=fixture['resources'];graph=resources['original_events.json'];campaign=resources['story_campaign.json']
        nodes={**graph['nodes'],**campaign['nodes']}
        self.assertEqual(nodes['主线/主线扩展/任务']['next'],'接续/登记/等待')
        self.assertEqual(nodes['接续/登记/衔接']['next'],'回访/登记/等待')
        self.assertEqual(nodes['回访/登记/衔接']['next'],'主线/统一收尾/确认')
        for node in nodes.values():
            for target in event_edges(node):self.assertIn(target,nodes)
        self.assertIn('主线/循环通道相遇次数',campaign['state'])
        self.assertNotIn('roots',graph);self.assertNotIn('root',fixture);self.assertEqual(self.files,before)
    def test_rewards_are_compiled_in_the_same_resource_contract(self):
        fixture=rewards.compile_fixture(self.root,self.files,documents=self.documents)
        resources=fixture['resources'];nodes={**resources['original_events.json']['nodes'],**resources['story_campaign.json']['nodes']}
        self.assertEqual(nodes['主线/奖励入口/补给']['reward'],{'kind':'item','id':45})
        self.assertEqual(nodes['奖励任务/领取/凭证']['reward'],{'kind':'key','id':1})
        self.assertEqual(nodes['奖励任务/领取/返回']['next'],'主线/奖励收尾/完成')
        self.assertIn('npc_scenes.json',resources);self.assertIn('npc_dialogues.json',resources)
        self.assertNotIn('reference_catalog.json',resources)
    def test_invalid_merchant_references_are_reported_during_compilation(self):
        declaration=merchants.sources(self.root,self.files)
        declaration['mainline']['resources']['shops']['fixture-merchant']='missing-shelf'
        with self.assertRaisesRegex(ValueError,'fixture-merchant -> missing-shelf'):
            merchants.compile_fixture(self.root,self.files,self.documents,declarations=declaration)
        declaration['mainline']['resources']['shops']['fixture-merchant']='fixture-shelf'
        declaration['shelves']['fixture-shelf']=[65535]
        with self.assertRaisesRegex(ValueError,'shops/fixture-shelf: missing item definition 65535'):
            merchants.compile_fixture(self.root,self.files,self.documents,declarations=declaration)

    def test_unknown_cross_package_target_is_rejected_without_mutating_input(self):
        declaration=linked.sources(self.root);declaration['modules'][0]['events']['登记']['steps'][-1]['target']['event']='missing'
        original=copy.deepcopy(declaration)
        with self.assertRaises(ValueError):linked.compile_fixture(self.root,self.files,self.documents,declaration)
        self.assertEqual(declaration,original)

if __name__=='__main__':unittest.main()
