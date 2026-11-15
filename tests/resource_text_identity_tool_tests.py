"""All source text has one Unicode identity, independent of old font pages."""
import copy,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import text_sources as text
from resource_pipeline import ROOT,write_json
from unicode_font import register,rows_for

class TextIdentityTests(unittest.TestCase):
 def compile(self,doc,bank=None):
  with tempfile.TemporaryDirectory() as folder:
   path=Path(folder)/'stream.json';write_json(path,doc)
   return text.compile_text_stream(path,ROOT/'editable_assets',glyphs=bank)
 def test_all_display_shapes_use_the_same_unicode_and_font(self):
  for shape in ('tokens','cells','narration'):
   bank={};doc={'schema':2,'name':'identity','shape':shape,'parts':[{'text':'刘𠀀'}]};saved=copy.deepcopy(doc)
   actual=self.compile(doc,bank);ids=[register(c) for c in '刘𠀀']
   expected=ids if shape=='cells' else [{'type':'authored_glyph','value':i} for i in ids] if shape=='tokens' else [{'op':'glyph','glyph':i} for i in ids]
   self.assertEqual(actual,expected);self.assertEqual(doc,saved)
   self.assertEqual(bank,{str(register(c)):rows_for(c) for c in '刘𠀀'})
 def test_source_cannot_supply_old_ids_font_pages_or_bitmaps(self):
  doc={'schema':2,'name':'identity','shape':'tokens','parts':[{'text':'刘'}]}
  for key in ('font','atoms','glyph_id','source_glyph_id','glyph_source','original_glyphs','glyph_bitmaps'):
   bad=copy.deepcopy(doc);bad[key]={}
   with self.assertRaises(ValueError):self.compile(bad)
  for part in ({'text':'刘','glyph_id':1},{'control':{'type':'font_page','value':0}},{'control':{'type':'glyph','code':1}}):
   bad=copy.deepcopy(doc);bad['parts']=[part]
   with self.assertRaises(ValueError):self.compile(bad)
 def test_control_layout_and_missing_character_location(self):
  doc={'schema':2,'name':'controls','shape':'tokens','parts':[{'text':'刘'},{'control':{'type':'newline'}},{'text':'备'}]}
  self.assertEqual(self.compile(doc),[{'type':'authored_glyph','value':register('刘')},{'type':'newline'},{'type':'authored_glyph','value':register('备')}])
  doc['parts'][2]['text']='\U0010ffff'
  with self.assertRaisesRegex(ValueError,'parts/2/text/0.*10FFFF'):self.compile(doc)

if __name__=='__main__':unittest.main()
