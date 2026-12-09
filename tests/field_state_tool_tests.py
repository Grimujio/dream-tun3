"""Named field declaration validation, without runtime resources or publication."""
import copy
import json
from pathlib import Path
import sys
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from map_catalog import load
from resource_codecs import validate_field
from story_chapters import load_chapters

class FieldDeclarations(unittest.TestCase):
    def setUp(self):
        self.catalog=load(ROOT/'editable_assets')
        self.source=json.loads((ROOT/'editable_assets/documents/json/field.json').read_text(encoding='utf-8'))
    def validate(self,document=None):
        validate_field(copy.deepcopy(self.source if document is None else document),self.catalog)
    def test_current_declarations_preserve_order_and_have_unique_names(self):
        self.validate()
        self.assertEqual(sum(len(scene['objects']) for scene in self.source['maps'].values()),701)
        self.assertTrue(all('name' in actor for scene in self.source['maps'].values() for actor in scene['objects']))
        source=load_chapters(ROOT/'editable_assets').entry
        self.assertNotIn('field_object_counts',source['world'])
    def test_population_is_not_limited_to_old_capacity(self):
        scene=next(scene for scene in self.source['maps'].values() if scene['objects'])
        template=copy.deepcopy(scene['objects'][0])
        scene['objects']=[{**template,'name':'actor-'+str(i)} for i in range(80)]
        self.validate()
    def test_native_behavior_facing_and_walking_are_validated(self):
        scene=next(scene for scene in self.source['maps'].values() if scene['objects'])
        actor=scene['objects'][0]
        for field,value in (('behavior',0),('behavior','unknown'),('facing',255),('facing','up'),('walking',1)):
            source=copy.deepcopy(self.source)
            source['maps'][next(key for key,value in self.source['maps'].items() if value is scene)]['objects'][0][field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ValueError):self.validate(source)
        actor.update(behavior='stationary',walking=True)
        with self.assertRaises(ValueError):self.validate()
        actor.update(behavior='chase',walking=True)
        self.validate()
        actor['mode']=0
        with self.assertRaises(ValueError):self.validate()
    def test_wave_quarter_rejects_missing_angles_and_invalid_values(self):
        for quarter in ([],[0]*90,[0]*92,[True]*91,[-1]*91,[10001]*91):
            source=copy.deepcopy(self.source);source['field_sine_quarter']=quarter
            with self.subTest(quarter=quarter[:2]),self.assertRaises(ValueError):self.validate(source)
    def test_duplicates_bad_references_and_positional_records_rejected(self):
        baseline=copy.deepcopy(self.source)
        for change in ('duplicate','empty_kind','bad_bank','no_name','positional'):
            self.source=copy.deepcopy(baseline)
            scene=next(scene for scene in self.source['maps'].values() if scene['objects'])
            if change=='duplicate':scene['objects'].append(copy.deepcopy(scene['objects'][0]))
            elif change=='empty_kind':scene['objects'][0]['id']=0
            elif change=='bad_bank':scene['objects'][0]['bank']=3
            elif change=='no_name':scene['objects'][0].pop('name')
            else:scene['objects'][0]=[1,255,32,32,0,0]
            with self.subTest(change=change),self.assertRaises(ValueError):self.validate()

if __name__=='__main__':unittest.main()
