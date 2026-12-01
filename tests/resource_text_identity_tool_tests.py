"""All source text has one Unicode identity, independent of old font pages."""
import copy,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from glyph_text import compile_interface_text,compile_narration,glyph_cells
from mainline_text import compile_dialogue
from unicode_font import register,rows_for

class TextIdentityTests(unittest.TestCase):
 def test_all_display_shapes_use_the_same_unicode_and_font(self):
  ids=[register(c) for c in '刘𠀀'];bank={}
  cells=glyph_cells('刘𠀀',bank,'cells')
  dialogue=compile_dialogue([{'text':'刘𠀀'}],{'characters':{}},bank,'dialogue')
  narration=copy.deepcopy({'schema':1,'messages':{'1':{'rate':15,'lines':['刘𠀀']}}});compile_narration(narration,bank)
  self.assertEqual(cells,ids)
  self.assertEqual([t['value'] for t in dialogue['segments'][0]['tokens']],ids)
  self.assertEqual([op['glyph'] for op in narration['messages']['1']['program'] if op['op']=='glyph'],ids)
  self.assertEqual(bank,{str(identity):rows_for(chr(identity-0x10000)) for identity in ids})
 def test_narration_rows_become_the_original_cell_program(self):
  lines=['　'*14+'刘备','　孔明　']
  program=compile_narration({'schema':1,'messages':{'7':{'rate':9,'lines':lines}}},{})['messages']['7']['program']
  self.assertEqual(program,[{'op':'rate','mask':9}]+[{'op':'blank'}]*14+[{'op':'glyph','glyph':register('刘')},{'op':'glyph','glyph':register('备')},{'op':'blank'},{'op':'glyph','glyph':register('孔')},{'op':'glyph','glyph':register('明')},{'op':'blank'},{'op':'end'}])
 def test_source_cannot_supply_old_ids_font_pages_or_bitmaps(self):
  for key in ('font','atoms','glyph_id','source_glyph_id','glyph_source','original_glyphs','glyph_bitmaps','stream'):
   with self.subTest(key=key),self.assertRaisesRegex(ValueError,'fields'):compile_dialogue({'segments':[{'text':'刘','end_event':0,key:{}}]},{'characters':{}},{},'d')
  for value in ({'text_source':'1.json'},[register('刘')],{'glyph_id':1},None):
   doc={'schema':1,'menu':{'labels':value},'shop':{'labels':''},'battle':{'party_names':'','enemy_names':''},'key_names':[],'skill_names':[],'prompts':[],'treasure':{'party_names':[]}}
   with self.subTest(value=value),self.assertRaisesRegex(ValueError,'menu/labels: expected text with one glyph per cell'):compile_interface_text(doc,{})
 def test_narration_rejects_short_or_oversized_rows(self):
  for lines,message in ((['　'*16,'刘','备'],'row of 16 cells'),(['　'*16]*10,'exceeds the authored layout'),([],'at least one row'),(['刘'*17],'16 cells')):
   with self.subTest(lines=lines),self.assertRaisesRegex(ValueError,message):compile_narration({'schema':1,'messages':{'1':{'rate':15,'lines':lines}}},{})
  self.assertEqual(len(compile_narration({'schema':1,'messages':{'1':{'rate':15,'lines':['　'*16]*9}}},{})['messages']['1']['program']),146)
 def test_control_layout_and_missing_character_location(self):
  segment={'text':'刘\n备','end_event':0};saved=copy.deepcopy(segment)
  self.assertEqual([t['type'] for t in compile_dialogue({'segments':[segment]},{'characters':{}},{},'d')['segments'][0]['tokens']],['authored_glyph','newline','authored_glyph'])
  self.assertEqual(segment,saved)
  with self.assertRaisesRegex(ValueError,'lines/0/0.*10FFFF'):compile_narration({'schema':1,'messages':{'1':{'rate':15,'lines':['\U0010ffff'*16]}}},{})
  with self.assertRaisesRegex(ValueError,'menu/labels/1.*10FFFF'):glyph_cells('刘\U0010ffff',{},'menu/labels')

if __name__=='__main__':unittest.main()
