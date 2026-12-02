import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT,build
from source_fixture_project import prepare_fixture_declarations
from event_rewards import encode_reward,validate_rewards
from event_reward_fixture import sources,compile_fixture


class EventRewardTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root=ROOT/'editable_assets';cls.files=build(cls.root)
        _,cls.documents=prepare_fixture_declarations(cls.root)
    def test_original_rewards_no_longer_depend_on_compatibility_symbol_table(self):
        main=sources(self.root,self.files)['mainline']
        validate_rewards(main,self.documents['original_inventory.json'],self.documents['items.json'],self.documents['skills.json'])
        original=json.loads(self.files['original_events.json'])['nodes']
        for event,definition in main['events'].items():
            for row in definition['steps']:
                if row['op'] not in ('treasure','select_party_tactic'):continue
                node=original['主线/'+event+'/'+row['name']]
                self.assertEqual(node['reward'],encode_reward(main['rewards'][row['reward']]))
    def test_mainline_and_task_can_both_author_each_reward_without_binding_changes(self):
        source=sources(self.root,self.files);main=source['mainline'];modules=source['modules']
        previous=copy.deepcopy(self.files)
        rows=[{'name':key,'op':'reward','reward':key} for key in modules[0]['rewards']]
        main['events']['四种奖励']={'steps':copy.deepcopy(rows)}
        modules[0]['events']['四种奖励']={'steps':copy.deepcopy(rows)}
        result=compile_fixture(self.root,self.files,source,self.documents)['resources']
        for row in rows:
            first=result['original_events.json']['nodes']['主线/四种奖励/'+row['name']]
            second=result['original_events.json']['nodes']['奖励任务/四种奖励/'+row['name']]
            self.assertEqual(first['reward'],second['reward']);self.assertFalse(first['from_backup'])
        self.assertEqual(self.files,previous)
    def test_invalid_resource_references_and_packed_author_values_are_rejected(self):
        inventory=self.documents['original_inventory.json']
        self.assertEqual(inventory['schema'],5)
        for row in ({'kind':'cash','amount':0},{'kind':'cash','amount':10000000},{'kind':'cash'},{'kind':'cash','id':0},{'kind':'key','id':10},
                    {'kind':'tactic','id':79},{'kind':'item','id':4096},{'kind':'item','id':65536},
                    {'kind':'unknown','id':1},{'kind':'item','id':True},{'value':0x1001}):
            with self.subTest(row=row),self.assertRaises(ValueError):validate_rewards({'rewards':{'坏奖励':row}},inventory,self.documents['items.json'],self.documents['skills.json'])
    def test_unknown_reward_and_invalid_remembered_formation_rejected(self):
        source=sources(self.root,self.files);source['mainline']['events']['奖励入口']['steps'][0]['reward']='不存在'
        with self.assertRaisesRegex(ValueError,'Unknown reward'):compile_fixture(self.root,self.files,source,self.documents)
        source=sources(self.root,self.files);source['mainline']['events']['奖励入口']['steps'][0]['formation']='remembered'
        with self.assertRaisesRegex(ValueError,'must be tactics'):compile_fixture(self.root,self.files,source,self.documents)
