import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT,build
from event_rewards import encode_reward,validate_rewards
from event_reward_fixture import sources,compile_fixture


class EventRewardTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.root=ROOT/'editable_assets';cls.files=build(cls.root)
    def test_original_rewards_no_longer_depend_on_compatibility_symbol_table(self):
        main,bindings,_=sources(self.root,self.files)
        self.assertNotIn('rewards',bindings['symbols'])
        original=json.loads(self.files['original_events.json'])['nodes']
        for event,definition in main['events'].items():
            for row in definition['steps']:
                if row['op'] not in ('treasure','select_party_tactic'):continue
                node=original[bindings['nodes']['主线/'+event+'/'+row['name']]['id']]
                self.assertEqual(node['value'],encode_reward(main['rewards'][row['reward']]))
    def test_mainline_and_task_can_both_author_each_reward_without_binding_changes(self):
        source=sources(self.root,self.files);main,bindings,modules=source
        previous=copy.deepcopy(bindings)
        rows=[{'name':key,'op':'reward','reward':key} for key in modules[0]['rewards']]
        main['events']['四种奖励']={'steps':copy.deepcopy(rows)}
        modules[0]['events']['四种奖励']={'steps':copy.deepcopy(rows)}
        result=compile_fixture(self.root,self.files,source)
        for row in rows:
            first=result['nodes']['主线/四种奖励/'+row['name']]
            second=result['campaign']['nodes']['奖励任务/四种奖励/'+row['name']]
            self.assertEqual(first['value'],second['value']);self.assertFalse(first['from_backup'])
        self.assertEqual(bindings,previous)
    def test_invalid_resource_references_and_packed_author_values_are_rejected(self):
        inventory=json.loads(self.files['original_inventory.json'])
        for row in ({'kind':'cash','id':len(inventory['cash_rewards'])},{'kind':'key','id':10},
                    {'kind':'tactic','id':len(inventory['tactic_names'])},{'kind':'item','id':4096},{'kind':'item','id':369},
                    {'kind':'unknown','id':1},{'kind':'item','id':True},{'value':0x1001}):
            with self.subTest(row=row),self.assertRaises(ValueError):validate_rewards({'rewards':{'坏奖励':row}},inventory)
    def test_unknown_reward_and_invalid_remembered_formation_rejected(self):
        source=sources(self.root,self.files);source[0]['events']['奖励入口']['steps'][0]['reward']='不存在'
        with self.assertRaisesRegex(ValueError,'Unknown reward'):compile_fixture(self.root,self.files,source)
        source=sources(self.root,self.files);source[0]['events']['奖励入口']['steps'][0]['formation']='remembered'
        with self.assertRaisesRegex(ValueError,'must be tactics'):compile_fixture(self.root,self.files,source)
