"""One compilation batch for runtime fixtures, without building assets or a game."""
import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT
from source_fixture_project import prepare_fixture_declarations
from character_packages import encode,read_source
from character_source import compile_character
from combat_compiler import validate_traits
from event_contract import COMPILED_STORY_SCHEMA
from runtime_source_fixtures import compile_runtime_fixtures
from unicode_font import register


class RuntimeSourceFixtures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root=ROOT/'editable_assets';raw,documents=prepare_fixture_declarations(root)
        files={**raw,**{name:encode(value) for name,value in documents.items()}}
        rows=[]
        for package in read_source(root,'characters/packages.json')['packages']:
            definition,_,progression,excluded=compile_character(read_source(root,package['definition']),package,documents['skills.json'],documents['items.json'],validate_traits(documents))
            rows.append({'id':package['id'],'world_actor_id':package['world_actor_id'],'battle_actor_id':package['battle_actor_id'],
                'presentation':package['key'],'definition_file':f"characters/{package['key']}/definition.json",
                'definition_format':'character-rules-v3','special_progression':progression,'excluded_skills':excluded})
            files[rows[-1]['definition_file']]=encode(definition)
        files['character_packages.json']=encode({'schema':3,'experience':read_source(root,'characters/experience.json'),'characters':rows})
        before=dict(files)
        cls.products=compile_runtime_fixtures(root,files,documents)
        if files!=before:raise AssertionError('Fixture compiler changed candidate inputs')

    def test_campaign_ensemble_and_probe_use_complete_current_resources(self):
        campaign=self.products['campaign.json']['resources']['original_events.json']
        self.assertIn('补给任务/领取补给/检查',campaign['nodes'])
        ensemble=self.products['ensemble.json']['resources']
        guest=next(row for row in ensemble['character_packages.json']['characters'] if row['id']==42)
        self.assertEqual((guest['world_actor_id'],guest['battle_actor_id']),(42,42))
        self.assertEqual(ensemble[guest['definition_file']]['actor_id'],42)
        probe=self.products['story-probe/definition.json']['resources']
        self.assertEqual(probe['original_events.json']['schema'],COMPILED_STORY_SCHEMA)
        actions=[row['operation'] for node in probe['original_events.json']['nodes'].values()
                 for row in node.get('participants',[]) if row['operation']['actor']=='fixture.conditional_guest']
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
