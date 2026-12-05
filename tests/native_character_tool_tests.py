import copy,json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from resource_build import ROOT
from source_fixture_project import prepare_fixture_declarations
from character_packages import read_character_manifest,read_source,encode
from character_source import compile_character
from combat_compiler import validate_traits
from native_character_fixture import compile_fixture


def registry_rows(root,manifest,documents):
    rows=[]
    for package in manifest['packages']:
        row={name:package[name] for name in ('id','world_actor_id','battle_actor_id')}
        _,_,progression,excluded=compile_character(read_source(root,package['definition']),package,
            documents['skills.json'],documents['items.json'],validate_traits(documents))
        row.update(presentation=package['key'],definition_file=f"characters/{package['key']}/definition.json",
                   definition_format='character-rules-v3',special_progression=progression,excluded_skills=excluded)
        rows.append(row)
    return rows


class NativeCharacterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root=ROOT/'editable_assets';cls.files,cls.documents=prepare_fixture_declarations(cls.root)
        cls.manifest=read_character_manifest(cls.root)
        cls.source=read_source(cls.root,'characters/weiyan.json')
        cls.files['character_packages.json']=encode({'schema':3,'experience':read_source(cls.root,'characters/experience.json'),
            'characters':registry_rows(cls.root,cls.manifest,cls.documents)})
    def compile(self,source,package):
        return compile_character(source,package,self.documents['skills.json'],self.documents['items.json'],
                                 validate_traits(self.documents))
    def test_all_eight_use_one_named_definition_without_storage_or_source_addresses(self):
        self.assertEqual(len(self.manifest['packages']),9)
        for package in self.manifest['packages']:
            self.assertNotIn('storage_row',package)
            source=read_source(self.root,package['definition'])
            self.assertEqual(source['schema'],3)
            self.assertNotRegex(json.dumps(source),r'storage_row|source_rom|source_start|growth_source|raw_record_hex|identity_byte|parameters_by_stat|base_level_1|name_resource')
            self.assertEqual(set(source),{'schema','name','weapon_types','initial','growth','special_progression','excluded_skills','traits'})
            self.assertEqual(set(source['growth']['stats']),{'hp','mp','strength','defense','intelligence','speed'})
            raw,performances,_,_=self.compile(source,package)
            self.assertEqual(raw['schema'],3)
            self.assertEqual(raw['actor_id'],package['id'])
            self.assertEqual(raw['name'],source['name'])
            self.assertEqual([binding['id'] for binding in raw['traits']],[binding['id'] for binding in source['traits']])
            self.assertEqual(set(performances),{str(binding['id']) for binding in source['traits'] if 'performance' in binding})
            # Every level notice follows from the progression; none is authored twice.
            levels=[row['level'] for row in raw['special_notifications']]
            self.assertEqual(levels,sorted(set(levels)))
            self.assertTrue(all(row['level']>=source['initial']['level'] for row in raw['special_notifications']))
            self.assertFalse({'storage_row','raw_record_hex','source_rom_sha256'} & set(raw))
    def test_growth_and_tactics_are_named_not_positional(self):
        raw,_,_,_=self.compile(self.source,self.manifest['packages'][-1])
        strength=self.source['growth']['stats']['strength']
        self.assertEqual(raw['growth']['stats']['strength'],strength)
        slots=[0]*30
        for entry in self.source['initial']['tactics']:slots[entry['slot']]=entry['skill']
        self.assertEqual(list(raw['initial']['tactic_slots']),slots)
        liubei=read_source(self.root,'characters/liubei.json')
        compiled,_,_,_=self.compile(liubei,self.manifest['packages'][0])
        # Liu Bei keeps 计策 17 in the ninth menu slot; the source lists only the filled slots.
        self.assertEqual(compiled['initial']['tactic_slots'][8],17)
        self.assertEqual([entry['slot'] for entry in liubei['initial']['tactics']],[0,1,8])
        self.assertEqual([row['level'] for row in compiled['special_notifications']],[1,26])
    def test_new_identity_uses_character_id_without_binding(self):
        package=copy.deepcopy(self.manifest['packages'][-1]);package.update(key='probe',id=42)
        raw,_,_,_=self.compile(self.source,package)
        self.assertEqual(raw['actor_id'],42)
        original,_,_,_=self.compile(self.source,self.manifest['packages'][-1])
        self.assertEqual(raw['growth'],original['growth'])
    def test_source_only_ninth_character_and_original_edit_compile_without_rule_patches(self):
        definition=compile_fixture(self.root,self.files,self.documents);resources=definition['resources']
        registry=resources['character_packages.json'];probe=next(row for row in registry['characters'] if row['id']==42)
        self.assertNotIn('storage_row',definition['package']);self.assertNotIn('storage_row',resources[probe['definition_file']])
        strength=read_source(self.root,'characters/liubei.json')['growth']['stats']['strength']['level_1']
        original=next(row for row in registry['characters'] if row['id']==1)
        self.assertEqual(resources[original['definition_file']]['growth']['stats']['strength']['level_1'],strength+1)
        self.assertEqual(len(registry['characters']),len(self.manifest['packages'])+1)
        self.assertEqual((probe['world_actor_id'],probe['battle_actor_id']),(42,42))
        self.assertNotIn('original_combat.json',resources)
    def test_source_rejects_storage_invalid_growth_tactics_and_traits(self):
        package=copy.deepcopy(self.manifest['packages'][-1]);package['storage_row']=7
        with self.assertRaisesRegex(ValueError,'does not accept storage_row'):self.compile(self.source,package)
        package.pop('storage_row')
        source=copy.deepcopy(self.source);source['growth']['stats'].pop('mp')
        with self.assertRaisesRegex(ValueError,'one curve for each'):self.compile(source,package)
        source=copy.deepcopy(self.source);source['growth']['stats']['hp']['width_after_15']=0
        with self.assertRaisesRegex(ValueError,'Invalid growth parameter'):self.compile(source,package)
        source=copy.deepcopy(self.source);source['growth']['tail_start_level']=30
        with self.assertRaises(ValueError):self.compile(source,package)
        source=copy.deepcopy(read_source(self.root,'characters/jiangwei.json'));source['initial']['tactics'].append({'slot':5,'skill':84})
        with self.assertRaisesRegex(ValueError,'Excluded skill'):self.compile(source,package)
        source=copy.deepcopy(read_source(self.root,'characters/jiangwei.json'));source['initial']['tactics'].append({'slot':4,'skill':3})
        with self.assertRaisesRegex(ValueError,'assigned twice'):self.compile(source,package)
        source=copy.deepcopy(read_source(self.root,'characters/jiangwei.json'));source['initial']['tactics'][0]['skill']=999
        with self.assertRaisesRegex(ValueError,'unknown skill ID'):self.compile(source,package)
        boss_only=next(row['id'] for row in self.documents['battle_traits.json']['traits'] if not row['effects'])
        for traits in ([5], [{'id': 999, 'min_level': 1}], [{'id': 15, 'min_level': 0}], [{'id': 15}, {'id': 16, 'min_level': 1}],
                       [{'id': 15, 'min_level': 1}, {'id': 15, 'min_level': 2}], [{'id': boss_only, 'min_level': 1}],
                       [{'id': 15, 'min_level': 1}, {'id': 16, 'min_level': 1}, {'id': 1, 'min_level': 1}]):
            with self.subTest(traits=traits), self.assertRaises(ValueError):
                self.compile({**copy.deepcopy(self.source), 'traits': traits}, package)

if __name__=='__main__':unittest.main()
