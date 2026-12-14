import copy,io,json,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import resource_build as builder
import resource_codecs as codecs
from dialogue_tokens import compile_tokens
from event_contract import COMPILED_STORY_SCHEMA
from resource_pipeline import read_json,write_json
from resource_build_fixture import full_build
from sfx_tool_tests import wav_tone


class CompleteResourceTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.source=builder.ROOT/'editable_assets'
  cls.files=full_build(cls.source)

 def test_source_resources_are_complete_and_text_uses_unicode(self):
  self.assertIn('font_glyphs.json',self.files)
  self.assertIn('events.json',self.files)
  self.assertIn('assets/scenes/0000_0000/scene.ttsc',self.files)
  font=json.loads(self.files['font_glyphs.json'])
  self.assertEqual(font['schema'],1)
  from unicode_font import rows_for
  for key,rows in font['glyphs'].items():self.assertEqual(rows,rows_for(chr(int(key))))

 def test_playable_build_includes_jiangwei_without_runtime_reads(self):
  files=self.files
  for name in ('title.png','title_start.png','title_continue.png','opening.gif'):
   self.assertEqual(files['assets/interface/'+name],(self.source/'opening'/name).read_bytes())
  for name in ('characters/jiangwei/definition.json','characters/jiangwei/world.rgba','characters/jiangwei/battle.rgba','characters/jiangwei/ui.json'):self.assertIn(name,files)
  for identity in ('32','33','34'):
   descriptor=json.loads(files[f'npcs/{identity}/world.json'])
   self.assertEqual((descriptor['schema'],descriptor['format']),(1,'rgba8'))
   self.assertNotIn('bindings',descriptor)
   self.assertEqual(set(descriptor['frames']),{str(frame) for frame in range(16)})
   self.assertEqual(len(files[descriptor['pixels']]),16*32*32*4)
   self.assertNotIn(f'npcs/{identity}/world.roles',files)
  self.assertNotIn('assets/shared_party_palette.json',files)
  events=json.loads(files['events.json'])
  self.assertEqual(events['schema'],COMPILED_STORY_SCHEMA)
  self.assertEqual(sum(len(node.get('participants',[])) for node in events['nodes'].values()),25)
  self.assertEqual(sum(len(profile.get('variants',[])) for profile in events['dialogues'].values()),4)
  self.assertTrue({'jiangwei_font.json','jiangwei_story.json','story_campaign.json','story_programs.json'}.isdisjoint(files))
  from unicode_font import validate_text_glyphs
  glyphs=json.loads(files['font_glyphs.json'])['glyphs']
  validate_text_glyphs(events,glyphs,'events.json')
  with self.assertRaisesRegex(ValueError,'events.json/dialogues/.*font_glyphs.json'):
   validate_text_glyphs(events['dialogues'],{},'events.json/dialogues')

 def test_jiangwei_dialogue_variants_use_standard_insert_structure(self):
  events=json.loads(self.files['events.json'])
  dialogues=events['dialogues']
  counsel=dialogues['主线/dialogues/天水城会见·孔明问策']
  self.assertNotIn('variants',counsel)
  self.assertEqual([row['end_action'] for row in counsel['segments']],['next','next','close'])
  challenge=dialogues['主线/dialogues/天水城会见·姜维挑战']
  self.assertNotIn('variants',challenge)
  self.assertEqual([row['end_action'] for row in challenge['segments']],['close'])
  for name in ('异变后议事·识破阵势','循环通道救援后议事·辨明方向'):
   profile=dialogues['主线/dialogues/'+name]
   self.assertTrue(profile['variants'])
   for variant in profile['variants']:
    self.assertEqual(variant['mode'],'insert')
    self.assertLess(variant['before'],len(profile['segments']))

 def test_combat_and_items_use_unified_schemas(self):
  self.assertNotIn('combat.json',self.files)
  self.assertNotIn('campaign.json',self.files)
  rules=json.loads(self.files['combat_rules.json'])
  self.assertEqual(rules['schema'],3)
  self.assertEqual(rules['effect_chance']['base_percent'],50)
  enemies=json.loads(self.files['enemies.json'])
  self.assertEqual(enemies['schema'],1)
  self.assertEqual(len(enemies['enemies']),142)
  self.assertNotIn('ai_group',enemies['enemies'][0])
  self.assertEqual(sum(enemies['enemies'][0]['ai'].values()),100)
  encounters=json.loads(self.files['encounters.json'])
  self.assertEqual(encounters['schema'],2)
  self.assertEqual(len(encounters['encounters']),80)
  ngplus=json.loads(self.files['ngplus.json'])
  self.assertEqual(ngplus['schema'],3)
  expected={row['id'] for row in enemies['enemies'] if row['category']!='story_special'}
  self.assertEqual(len(ngplus['enemies']),4*len(enemies['enemies']))
  for playthrough in range(2,6):
   self.assertEqual({row['id'] for row in ngplus['enemies'] if row['playthrough']==playthrough},
                    {row['id'] for row in enemies['enemies']})
  items={row['id']:row for row in json.loads(self.files['items.json'])['items']}
  self.assertIn('hit_rate',items[49])
  self.assertIn('critical_rate',items[49])
  skills={row['id']:row for row in json.loads(self.files['skills.json'])['skills']}
  self.assertEqual(skills[1]['category'],'field_heal')
  self.assertEqual(len(skills[1]['name_glyphs']),4)

 def test_missing_reference_rejected_with_location(self):
  files=dict(self.files);del files['assets/credits/sprites.rgba']
  with self.assertRaisesRegex(ValueError,'missing'):builder.validate_static_content(files)

 def test_static_boundary_rejects_duplicate_keys_and_fields(self):
  files=dict(self.files);files['duplicate.json']=b'{"schema":1,"schema":1}'
  with self.assertRaisesRegex(ValueError,"duplicate.json:.*duplicate JSON key 'schema'"):
   builder.validate_static_content(files)
  del files['duplicate.json']
  registry=json.loads(files['character_packages.json'])
  valid_registry=copy.deepcopy(registry)
  definition_name=registry['characters'][0]['definition_file']
  definition=json.loads(files[definition_name]);definition['growth']['stats']['hp']['width_after_15']=0
  files[definition_name]=builder.encode_json(definition)
  with self.assertRaisesRegex(ValueError,'Invalid growth parameter'):builder.validate_static_content(files)
  files[definition_name]=self.files[definition_name]
  registry['characters'][1]['id']=registry['characters'][0]['id']
  files['character_packages.json']=builder.encode_json(registry)
  with self.assertRaisesRegex(ValueError,'Duplicate character id'):builder.validate_static_content(files)
  base=copy.deepcopy(valid_registry)
  cases=(
   ('duplicate actor',{'world_actor_id':base['characters'][0]['world_actor_id']},'Duplicate character world_actor_id'),
   ('field bound',{'battle_actor_id':0x1_0000_0000},'Invalid character definition field'),
   ('unknown presentation',{'presentation':'missing'},'Missing character presentation'),
   ('unknown definition',{'definition_file':'missing.json'},'Missing character definition reference'),
   ('missing format',None,'Missing unified character definition'),
  )
  for label,change,pattern in cases:
   with self.subTest(label=label):
    changed=copy.deepcopy(base);row=changed['characters'][-1]
    if change is None:row.pop('definition_format')
    else:row.update(change)
    invalid=dict(files);invalid['character_packages.json']=builder.encode_json(changed)
    with self.assertRaisesRegex(ValueError,pattern):builder.validate_static_content(invalid)
  changed=copy.deepcopy(base);name=changed['characters'][-1]['definition_file']
  definition=json.loads(files[name]);definition['actor_id']=41
  invalid=dict(files);invalid['character_packages.json']=builder.encode_json(base);invalid[name]=builder.encode_json(definition)
  with self.assertRaisesRegex(ValueError,'Invalid native character definition'):builder.validate_static_content(invalid)

 def test_current_shop_catalogs_preserve_source_order(self):
  source=json.loads((self.source/'items/shops.json').read_bytes())
  current=json.loads(self.files['shops.json'])
  self.assertEqual(current['shops'],source['shops'])

 def test_world_sprite_places_resolve_in_the_live_palette_table(self):
  # The world and credits tables hold palette rows 0..63 flat and again in the 256..319 window. A place
  # outside both is drawn as a fixed color and stops following palette fades and highlights.
  for name in ('assets/scenery/sprites','assets/field/sprites','assets/overlays/sprites','assets/reactions/sprites',
               'assets/treasure/sprites','assets/credits/sprites'):
   doc=json.loads(self.files[name+'.json']);pixels=self.files[doc['pixels']];roles=self.files[doc['bindings']]
   places={((roles[at*2]<<8)|roles[at*2+1]) for at in range(len(pixels)//4) if pixels[at*4+3]}
   self.assertTrue(places,name)
   self.assertFalse([place for place in places if 64<=place<256],name)

 def test_graphics_manifests_publish_whole_image_sprite_frames(self):
  # The MD 32x32 piece tables are gone: a sprite frame is one whole-image part, so a frame
  # publishes exactly the pixels of its PNG and keeps the over-sprite flag of its manifest.
  from PIL import Image
  banks=(('assets/battle/enemy_sprites','graphics/enemies/manifest.json','enemies','graphics/enemies'),
         ('assets/battle/effect_sprites','graphics/battle_effects/manifest.json','groups','graphics/battle_effects'),
         ('assets/scenery/sprites','graphics/scenery/manifest.json','banks','graphics/scenery'))
  for bank,manifest_name,key,folder in banks:
   document=json.loads((self.source/manifest_name).read_bytes())
   frames={}
   if key=='groups':
    for group,entries in document[key].items():
     for frame,entry in entries.items():
      name=f'presentation/digit_{frame}' if group=='presentation_digits' else f'{group}/{frame}'
      frames[name]=(entry,f'{folder}/{entry["file"]}')
   elif key=='banks':
    for name,entries in document[key].items():
     for frame,entry in entries['frames'].items():frames[name+'/'+frame]=(entry,f'{folder}/{name}/{entry["file"]}')
   else:
    for name,entry in document[key].items():frames[name]=(entry,f'{folder}/{entry["file"]}')
   descriptor=json.loads(self.files[bank+'.json'])
   self.assertEqual(set(descriptor['frames']),set(frames),bank)
   for name,(entry,image_name) in frames.items():
    self.assertNotIn('pieces',entry,name)
    allowed={'file','x','y','priority'}
    if key=='enemies':allowed.add('display_height')
    self.assertTrue(set(entry)<=allowed,name)
    with Image.open(self.source/image_name) as image:size=image.size
    parts=descriptor['frames'][name]['parts']
    self.assertEqual(len(parts),1,name)
    self.assertEqual((parts[0]['width'],parts[0]['height']),size,name)
    self.assertEqual(parts[0]['priority'],bool(entry.get('priority',False)),name)
    self.assertEqual(parts[0].get('display_height'),entry.get('display_height'),name)
    if 'display_height' in entry:
     self.assertIs(type(entry['display_height']),int,name)
     self.assertTrue(1<=entry['display_height']<=size[1],name)
    if 'x' in entry:self.assertEqual((parts[0]['x'],parts[0]['y']),(entry['x'],entry['y']),name)

 def test_audio_requires_current_schema(self):
  for name in ('pcm.json','psg.json','assets/audio/manifest.json','assets/audio/pcm-parameters.json'):
   for changes in ({'schema':1},):
    files=dict(self.files);doc=json.loads(files[name]);doc.update(changes);files[name]=builder.encode_json(doc)
    with self.subTest(name=name,changes=changes),self.assertRaisesRegex(ValueError,'audio resource schema'):
     builder.validate_static_content(files)

 def test_pcm_parameter_reference_is_required(self):
  files=dict(self.files);del files['assets/audio/pcm-parameters.json']
  with self.assertRaisesRegex(ValueError,'missing'):builder.validate_static_content(files)

 def test_pcm_parameter_tracks_and_writes_are_validated(self):
  name='assets/audio/pcm-parameters.json';original=json.loads(self.files[name])
  for change in ('range','order','duplicate','missing'):
   files=dict(self.files);doc=copy.deepcopy(original)
   if change=='range':doc['tracks'][0]['writes'][0][1]=5
   elif change=='order':doc['tracks'][0]['writes'][1][0]=-1
   elif change=='duplicate':doc['tracks'].append(doc['tracks'][0])
   else:doc['tracks'].pop()
   files[name]=json.dumps(doc).encode()
   with self.subTest(change=change),self.assertRaisesRegex(ValueError,'pcm_parameters'):builder.validate_static_content(files)

 def test_unicode_edit_compiles_with_no_manual_glyph_identity(self):
  self.assertEqual(compile_tokens('新',{}),[{'type':'authored_glyph','value':ord('新')}])
  with self.assertRaisesRegex(ValueError,'unsupported Unicode'):compile_tokens('\U0010ffff',{})

 def test_psg_bad_reference_rejected(self):
  doc=json.loads(self.files['psg.json']);doc['commands'][0]={'operation':'psg','voice':0,'priority':0,'program':121}
  with self.assertRaisesRegex(ValueError,'reference'):codecs.validate_psg(doc,len(json.loads(self.files['pcm.json'])['samples']))

 def test_audio_catalogs_grow_and_shrink_with_declared_references(self):
  assets=dict(self.files)
  psg=json.loads(assets['psg.json'])
  pcm=json.loads(assets['pcm.json'])
  sfx=json.loads(assets['sfx.json'])
  last=pcm['samples'].pop()
  program=len(psg['programs'])
  psg['programs'].append({'instructions':[{'op':'write','first':5,'second':3},{'op':'end'}]})
  psg['commands'].append({'operation':'psg','voice':0,'priority':1,'program':program})
  sfx['sounds'].append({'id':len(sfx['sounds']),'signal':None,'usage':'新增测试命令','file':'assets/sfx/added.wav'})
  assets['psg.json']=builder.encode_json(psg)
  assets['pcm.json']=builder.encode_json(pcm)
  assets['sfx.json']=builder.encode_json(sfx)
  assets['assets/sfx/added.wav']=wav_tone()
  builder.validate_static_content(assets)
  psg['commands'][-1]={'operation':'pcm','code':last['id'],'parameter':0}
  assets['psg.json']=builder.encode_json(psg)
  with self.assertRaisesRegex(ValueError,r'psg.json/commands/\d+/code: unknown PCM sample reference'):
   builder.validate_static_content(assets)

 def test_transactional_install_and_rollback(self):
  with tempfile.TemporaryDirectory() as folder:
   root=Path(folder);build=root/'build';target=root/'content';target.mkdir();(target/'old.txt').write_text('keep')
   source=root/'source';source.mkdir();(source/'sample.txt').write_text('input')
   manifest=builder.write_build({'sample.json':b'{}'},build,source);write_json(build/'build-manifest.json',manifest)
   receipt=builder.install(build,target);self.assertEqual((target/'sample.json').read_bytes(),b'{}');self.assertFalse((target/'old.txt').exists())
   withdrawn=builder.rollback(receipt);self.assertEqual((target/'old.txt').read_text(),'keep');self.assertEqual((withdrawn/'sample.json').read_bytes(),b'{}')

 def test_corrupted_build_never_replaces_target(self):
  with tempfile.TemporaryDirectory() as folder:
   root=Path(folder);build=root/'build';target=root/'content';target.mkdir();(target/'old.txt').write_text('keep')
   source=root/'source';source.mkdir();(source/'sample.txt').write_text('input')
   manifest=builder.write_build({'sample.json':b'{}'},build,source);write_json(build/'build-manifest.json',manifest);(build/'sample.json').write_bytes(b'bad')
   with self.assertRaisesRegex(ValueError,'modified'):builder.install(build,target)
   self.assertEqual((target/'old.txt').read_text(),'keep')


if __name__=='__main__':unittest.main()
