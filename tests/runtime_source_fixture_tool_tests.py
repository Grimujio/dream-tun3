"""One compilation batch for runtime fixtures, without building assets or a game."""
import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT,source_data
from character_packages import encode,read_source
from character_source import compile_character
from economy_compiler import compile_economy
from runtime_source_fixtures import compile_runtime_fixtures
from unicode_font import register


class RuntimeSourceFixtures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root=ROOT/'editable_assets';raw,documents=source_data(root)
        files={**raw,**{name:encode(value) for name,value in documents.items()}}
        economy=compile_economy(root,files)
        files.update(economy)
        for name,raw in economy.items():
            if name in documents:documents[name]=json.loads(raw)
        rows=[]
        for package in read_source(root,'characters/packages.json')['packages']:
            row=copy.deepcopy(package);row['definition_file']=row.pop('definition')['output'];rows.append(row)
            definition,_,_=compile_character(read_source(root,package['definition']['source']),package,documents['original_combat.json'])
            files[row['definition_file']]=encode(definition)
        files['character_packages.json']=encode({'schema':2,'characters':rows})
        # Simulate the already-built outputs in a real candidate bundle.
        files['story_programs.json']=b'{}'
        main=read_source(root,'story/mainline.json')
        for program in main['programs']:
            files[program['story_output']]=b'{}'
        before=dict(files)
        cls.products=compile_runtime_fixtures(root,files,documents)
        if files!=before:raise AssertionError('Fixture compiler changed candidate inputs')

    def test_campaign_ensemble_and_probe_use_complete_current_resources(self):
        campaign=self.products['campaign.json']['resources']['story_campaign.json']
        self.assertIn('补给任务/领取补给/检查',campaign['nodes'])
        ensemble=self.products['ensemble.json']['resources']
        guest=next(row for row in ensemble['character_packages.json']['characters'] if row['id']==42)
        self.assertEqual((guest['world_actor_id'],guest['battle_actor_id']),(42,42))
        self.assertEqual(ensemble[guest['definition_file']]['initial']['identity_byte'],42)
        probe=self.products['story-probe/definition.json']['resources']
        self.assertEqual(probe['story/fixture_probe.json']['schema'],4)
        self.assertNotIn('scene_actions',probe['story/fixture_probe.json'])
        actions=[action for node in probe['original_events.json']['nodes'].values() for action in node.get('scene_actions',[]) if action['program']=='probe']
        self.assertEqual(len(actions),2)
        for fixture in self.products.values():
            self.assertEqual(fixture['schema'],2);self.assertNotIn('root',fixture)
            self.assertNotIn('reference_catalog.json',fixture['resources'])
            self.assertNotIn('roots',fixture['resources']['original_events.json'])

    def test_source_text_edits_preserve_named_continuations(self):
        fixture=self.products['mainline-edit/definition.json'];resources=fixture['resources'];graph=resources['original_events.json']
        opening=graph['nodes'][fixture['opening']]
        self.assertEqual(opening['op'],'message');self.assertEqual(graph['nodes'][opening['next']]['value'],2)
        segments=[graph['dialogues'][fixture['edited_dialogue']]['segments'][0]]
        npc=fixture['edited_npc'];segments.append(resources['npc_dialogues.json']['groups'][npc['group']]['profiles'][npc['stage']]['segments'][0])
        for segment in segments:
            self.assertEqual([token['value'] for token in segment['tokens'] if token['type']=='authored_glyph'],[register(char) for char in '维领命。'])


if __name__=='__main__':unittest.main()
