import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT,build,source_data
from unified_event_fixture import sources,compile_fixture
from event_linker import EventLinker
from event_resources import battle_argument


class UnifiedEventTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root=ROOT/'editable_assets';cls.files=build(cls.root)
        _,cls.documents=source_data(cls.root)
        inventory=json.loads(cls.files['original_inventory.json'])
        inventory['cash_rewards']=cls.documents['original_inventory.json']['cash_rewards']
        cls.documents['original_inventory.json']=inventory
    def setUp(self):
        self.declarations=sources(self.root)
        self.main=self.declarations['mainline'];self.modules=self.declarations['modules']
    def compile(self):
        resources=compile_fixture(self.root,self.files,self.documents,self.declarations)['resources']
        return {'nodes':resources['original_events.json']['nodes'],'campaign':resources['story_campaign.json']}
    def test_mainline_and_modules_use_shared_operations_and_link_both_directions(self):
        result=self.compile();nodes=result['nodes'];campaign=result['campaign']
        self.assertEqual(nodes['主线/主线扩展/检查']['when']['all'][1],{'state':{'name':'主线/入口','equals':0}})
        self.assertEqual(nodes['主线/主线扩展/任务']['next'],'接续/登记/等待')
        self.assertEqual(campaign['nodes']['接续/登记/衔接']['next'],'回访/登记/等待')
        self.assertEqual(campaign['nodes']['回访/登记/衔接']['next'],'主线/统一收尾/确认')
        self.assertEqual(nodes['主线/演练任务/开战']['value'],0)
        self.assertEqual(nodes['主线/主线扩展/选择/$choice']['targets']['1'],'主线/主线扩展/拒绝')
        self.assertEqual(nodes['主线/主线扩展/出场']['op'],'cast_actors')
    def test_final_mainline_return_uses_preserved_identity_without_raw_source_reference(self):
        result=self.compile();target=result['nodes']['主线/返回原开场/衔接']['next']
        original=json.loads(self.files['original_events.json']);self.assertIn(target,original['nodes'])
        self.assertEqual(result['campaign']['nodes']['主线/返回原开场/衔接']['next'],target)
    def test_unknown_package_step_and_duplicate_package_rejected(self):
        linker=EventLinker([self.main]+self.modules)
        with self.assertRaisesRegex(ValueError,'Unknown event package'):linker.target('主线','主线扩展',{'package':'不存在','event':'登记'})
        with self.assertRaisesRegex(ValueError,'Unknown event step'):linker.target('主线','主线扩展',{'package':'接续','event':'登记','step':'不存在'})
        with self.assertRaisesRegex(ValueError,'Duplicate event package'):EventLinker([self.main,self.main])
    def test_unknown_named_battle_and_actor_are_rejected(self):
        self.main['events']['演练任务']['steps'][2]['battle']='不存在'
        with self.assertRaisesRegex(ValueError,'Unknown battle'):self.compile()
        self.setUp()
        self.main['events']['主线扩展']['steps'][4]['paths'][0]['actor']='不存在'
        with self.assertRaisesRegex(ValueError,'Unknown movement actor'):self.compile()
    def test_authored_errors_include_source_event_and_step(self):
        def bad_move(change,error):
            self.setUp()
            row=self.main['events']['主线扩展']['steps'][4]
            change(row)
            with self.assertRaisesRegex(ValueError,'story/mainline.json: .*主线/主线扩展/并行.*'+error):
                self.compile()
        bad_move(lambda row: row.update(unexpected=True),'Story fields mismatch')
        bad_move(lambda row: row.pop('paths'),'paths')
        bad_move(lambda row: row.update(paths=True),'Invalid named movement batch')
        bad_move(lambda row: row['paths'][0].update(actor='不存在'),'Unknown movement actor')
        self.setUp()
        row=self.modules[0]['events']['登记']['steps'][2]
        row['target']['step']='不存在'
        with self.assertRaisesRegex(ValueError,'story/fixture-module-0.json: 接续/登记/衔接: Unknown event step'):
            self.compile()

    def test_existing_mainline_battle_accepts_named_outcomes(self):
        event,row=next((event,row) for event,definition in self.main['events'].items() for row in definition['steps'] if row['op']=='battle' and 'victory' not in row)
        alias=row['battle'];row.update(victory={'event':'统一收尾'},defeat={'event':'统一收尾'})
        result=self.compile();identity=self.main['package']+'/'+event+'/'+row['name']
        node=result['nodes'][identity]
        self.assertEqual(node['value'],battle_argument(self.main['battles'][alias]))
        self.assertEqual(node['outcomes']['victory'],'主线/统一收尾/确认')
    def test_battle_participants_are_rejected_and_team_order_compiles_everywhere(self):
        event,row=next((event,row) for event,definition in self.main['events'].items() for row in definition['steps']
                       if row['op']=='battle' and 'victory' not in row)
        row['participants']=list(self.main['characters'])[:2]
        with self.assertRaisesRegex(ValueError,'Story fields mismatch'):
            self.compile()
        self.setUp()
        aliases=list(self.main['characters'])[:4]
        self.main['events']['组队']={'steps':[{'name':'排序','op':'assemble_formation','members':aliases+[None]*4,'retain':[]},
                                              {'name':'结束','op':'end'}]}
        module=self.modules[0];module['characters']=copy.deepcopy(self.main['characters'])
        module['events']['组队']={'steps':[{'name':'排序','op':'assemble_formation','members':aliases+[None]*4,'retain':[]},
                                          {'name':'结束','op':'end'}]}
        result=self.compile();expected=[self.main['characters'][name] for name in aliases]+[0]*4
        self.assertEqual(result['nodes']['主线/组队/排序']['members'],expected)
        self.assertEqual(result['campaign']['nodes']['接续/组队/排序']['members'],expected)
    def test_animation_options_through_complete_mainline_and_independent_compilers(self):
        steps=[{'name':'出场','op':'cast','actors':[{'actor':'领军','position':[32,128,4]},
                                                    {'actor':'来客','position':[32,96,4]}]}]
        for space in ('grid','pixel'):
            for speed in (1,2,4):
                steps.append({'name':space+str(speed),'op':'move','space':space,'speed':speed,
                              'paths':[{'actor':'领军','position':[0,4,8]},{'actor':'来客','position':[0,3,0]}],
                              'animation':{'freeze_grid':True} if space=='grid' else
                                          {'disabled':['领军'],'alternate':['领军','来客']}})
        steps.extend([{'name':'释放','op':'release_cast'},{'name':'结束','op':'end'}])
        self.main['events']['动画矩阵']={'steps':copy.deepcopy(steps)}
        module=self.modules[0];module['characters']=copy.deepcopy(self.main['characters'])
        module['actors']=copy.deepcopy(self.main['scene_actors']);module['events']['动画矩阵']={'steps':steps}
        result=self.compile()
        for package,nodes in [('主线',result['nodes']),('接续',result['campaign']['nodes'])]:
            for space in ('grid','pixel'):
                for speed in (1,2,4):
                    node=nodes[package+'/动画矩阵/'+space+str(speed)]
                    self.assertEqual(node['speed'],speed)
                    self.assertEqual(node['animation']['freeze_grid'],space=='grid')
                    self.assertEqual(node['animation']['disabled'],[] if space=='grid' else [package+'/actors/领军'])
                    self.assertEqual(node['animation']['alternate'],[] if space=='grid' else
                                     [package+'/actors/领军',package+'/actors/来客'])


if __name__ == "__main__":
    unittest.main()
