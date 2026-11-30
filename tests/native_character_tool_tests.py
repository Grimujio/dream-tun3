import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT
from source_fixture_project import prepare_fixture_declarations
from character_packages import read_character_manifest,read_source,encode
from character_source import compile_character
from native_character_fixture import compile_fixture


class NativeCharacterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root=ROOT/'editable_assets';cls.files,cls.documents=prepare_fixture_declarations(cls.root)
        cls.manifest=read_character_manifest(cls.root)
        cls.source=read_source(cls.root,'characters/jiangwei.json')
        cls.files['character_packages.json']=encode({'schema':3,'experience':read_source(cls.root,'characters/experience.json'),'characters':[
            {**row,'definition_file':row['definition']['output']} for row in cls.manifest['packages']]})
    def test_all_eight_use_same_source_without_storage_or_old_source_addresses(self):
        self.assertEqual(len(self.manifest['packages']),8)
        for package in self.manifest['packages']:
            self.assertNotIn('storage_row',package);self.assertEqual(package['definition']['codec'],'v13')
            source=read_source(self.root,package['definition']['source'])
            self.assertNotRegex(json.dumps(source),r'storage_row|source_rom|source_start|growth_source|raw_record_hex|identity_byte')
            raw,_,_=compile_character(source,package,self.documents['skills.json'],self.documents['items.json'])
            self.assertEqual(raw['schema'],3)
            self.assertEqual(raw['actor_id'],package['id'])
            self.assertEqual(raw['name'],source['name'])
            self.assertFalse({'storage_row','raw_record_hex','source_rom_sha256'} & set(raw))
    def test_new_identity_uses_character_id_without_binding(self):
        package=copy.deepcopy(self.manifest['packages'][-1]);package.update(key='probe',id=42)
        raw,_,_=compile_character(self.source,package,self.documents['skills.json'],self.documents['items.json'])
        self.assertEqual(raw['actor_id'],42)
        original,_,_=compile_character(self.source,self.manifest['packages'][-1],self.documents['skills.json'],self.documents['items.json'])
        self.assertEqual(raw['growth'],original['growth'])
    def test_source_only_ninth_character_and_original_edit_compile_without_rule_patches(self):
        definition=compile_fixture(self.root,self.files,self.documents);resources=definition['resources']
        registry=resources['character_packages.json'];probe=next(row for row in registry['characters'] if row['id']==42)
        self.assertNotIn('storage_row',definition['package']);self.assertNotIn('storage_row',resources[probe['definition_file']])
        initial=read_source(self.root,'characters/liubei.json')['growth']['base_level_1']
        original=next(row for row in registry['characters'] if row['id']==1)
        self.assertEqual(resources[original['definition_file']]['growth']['base_level_1'][2],initial[2]+1)
        self.assertEqual(len(registry['characters']),9)
        self.assertEqual((probe['world_actor_id'],probe['battle_actor_id']),(42,42))
        self.assertNotIn('original_combat.json',resources)
    def test_native_source_rejects_storage_and_invalid_growth_or_skill(self):
        package=copy.deepcopy(self.manifest['packages'][-1]);package['storage_row']=7
        with self.assertRaisesRegex(ValueError,'does not accept storage_row'):compile_character(self.source,package,self.documents['skills.json'],self.documents['items.json'])
        package.pop('storage_row');source=copy.deepcopy(self.source);source['growth']['parameters_by_stat'].pop()
        with self.assertRaisesRegex(ValueError,'six values'):compile_character(source,package,self.documents['skills.json'],self.documents['items.json'])
        source=copy.deepcopy(self.source);source['initial']['tactics'][5]=84
        with self.assertRaisesRegex(ValueError,'outside capacity|Excluded skill'):compile_character(source,package,self.documents['skills.json'],self.documents['items.json'])
