"""Complete remaining source codecs. Normal compilation reads editable sources only."""
import copy
import csv
import io
import json
import struct
from resource_pipeline import safe, read_json, decode_cell, encode_cell
from editable_assets import pack_tiles, open_indices, compile_scene


def sprite_decode(data):
    x,y,preserved,attribute=struct.unpack('>hhHH',data)
    return {'x':x,'y':y,'preserved_word':preserved,'attribute':decode_cell(attribute)}


def sprite_encode(doc):
    return struct.pack('>hhHH',doc['x'],doc['y'],doc['preserved_word'],encode_cell(doc['attribute']))


def remaining_entries(source):
    return read_json(source/'manifest.json')['entries']


def compiled_remaining(source):
    for e in remaining_entries(source):
        p=safe(source,e['source']);codec=e['codec']
        if codec=='scene':
            for filename,data in compile_scene(p).items():yield e['name']+'/'+filename,data
            continue
        if codec=='packed4bpp':
            count,columns=e['tiles'],e['columns'];data=pack_tiles(open_indices(p,(columns*8,((count+columns-1)//columns)*8)),count,columns)
        elif codec=='sprite8':data=sprite_encode(read_json(p))
        elif codec in ('overlay','reaction'):
            d=read_json(p);count,columns=d['tile_count'],d['columns']
            data=pack_tiles(open_indices(safe(source,d['tiles']),(columns*8,((count+columns-1)//columns)*8)),count,columns)
            if codec=='overlay':
                if count!=7 or d['layout_width']!=4 or len(d['layout']) not in (4,5) or any(len(row)!=4 for row in d['layout']):raise ValueError(f'{p}: invalid overlay geometry')
                data+=b''.join(struct.pack('>H',encode_cell(c)) for row in d['layout'] for c in row)
            else:
                if d['magic']!='RCT2' or count!=36 or len(d['sprites'])!=7:raise ValueError(f'{p}: invalid reaction geometry')
                data=b'RCT2'+data
                for s in d['sprites']:
                    if s['width'] not in (8,16,24,32) or s['height'] not in (8,16,24,32) or s['reserved_size_bits']&15:raise ValueError(f'{p}: invalid sprite dimensions')
                    size=s['reserved_size_bits']|((s['width']//8-1)<<2)|(s['height']//8-1)
                    data+=struct.pack('>HhBBHh',s['count_minus_one'],s['y'],size,s['link'],encode_cell(s['attribute']),s['x'])
        else:raise ValueError(f'{p}: unsupported codec {codec}')
        yield e['name'],data


def validate_field(document):
    from story_schema import fields,name,number
    if type(document.get('schema')) is not int or document['schema']!=3 or 'source_rom_sha256' in document:
        raise ValueError('Unsupported named field schema')
    quarter=document['field_sine_quarter']
    if not isinstance(quarter,list) or len(quarter)!=91:raise ValueError('Invalid field wave quarter cycle')
    for value in quarter:number(value,10000)
    definitions=document['definitions'];banks=document['frame_bases']
    for map_id,scene in document['maps'].items():
        if not map_id.isdigit() or str(int(map_id))!=map_id:raise ValueError('Invalid field map identity')
        number(int(map_id),65535);fields(scene,('objects','graphics'))
        if not isinstance(scene['objects'],list) or not isinstance(scene['graphics'],list):raise ValueError('Invalid field scene lists')
        seen=set()
        for actor in scene['objects']:
            fields(actor,('name','id','facing','walking','x','y','behavior','bank'));identity=name(actor['name'])
            if identity in seen:raise ValueError('Duplicate field object: '+identity)
            seen.add(identity)
            number(actor['id'],len(definitions),1);number(actor['bank'],len(banks)-1)
            if actor['facing'] not in ('north','south','west','east'):raise ValueError('Unknown field facing')
            if actor['behavior'] not in ('wander','chase','stationary'):raise ValueError('Unknown field behavior')
            if type(actor['walking']) is not bool:raise ValueError('Field walking state must be boolean')
            if actor['behavior']=='stationary' and actor['walking']:raise ValueError('Stationary field object cannot walk')
            for key in ('x','y'):number(actor[key],65535)
        for graphic in scene['graphics']:
            fields(graphic,('id','destination_tile'));number(graphic['id'],65535);number(graphic['destination_tile'],368)


def decode_combat_equipment(document):
    if document['schema'] != 1:
        raise ValueError('Unknown editable combat schema')
    equipment = document['equipment']
    weapons = document.pop('weapon_attack_rows')
    spells = document.pop('skill_equipment_rows')
    half_elements = document.pop('accessory_element_resistance')
    if equipment.keys() != weapons.keys() or equipment.keys() != spells.keys():
        raise ValueError('original_combat.json: equipment, weapon and skill selectors must match')
    compiled = {}
    for identity, row in equipment.items():
        weapon, spell = weapons[identity], spells[identity]
        intelligence = spell['intelligence']
        if type(intelligence) is not int or not 0 <= intelligence <= 255:
            raise ValueError(f'original_combat.json/skill_equipment_rows/{identity}/intelligence: expected encoded byte')
        accessory = int(identity) - 337
        entry = {
            'attack': weapon['attack'],
            'defense': row['defense'],
            'intelligence': intelligence if intelligence <= 127 else intelligence - 256,
            'speed': row['speed'],
            'hit_group': weapon['hit_group'],
            'critical_group': weapon['critical_group'],
            'element': row['type'],
            'weapon_element': weapon['type'],
            'spell_element': spell['type'],
            'half_element': half_elements[accessory] if 0 <= accessory < len(half_elements) else 0,
        }
        for field in ('bonus', 'passive'):
            if field in row:
                entry[field] = row[field]
        compiled[identity] = entry
    document['equipment'] = compiled
    document['schema'] = 3


def document_declarations(source):
    from unicode_font import register
    documents={};glyphs={}
    def character(char, location):
        return register(char,glyphs,location)
    for name in read_json(source/'manifest.json')['documents']:
        doc=read_json(safe(source,'json/'+name))
        from text_sources import hydrate_text
        doc=hydrate_text(doc,source.parent,glyphs)
        if name=='original_battle_art.json':
            notices=doc['presentation']['critical_notices']
            if set(notices)!={'party','enemy'} or any(not isinstance(text,str) or len(text)!=4 for text in notices.values()):
                raise ValueError(f'{name}/critical_notices: expected four characters for each side')
            for side,text in notices.items():
                notices[side]=[character(char,name+'/critical_notices/'+side) for char in text]
            for key,rows in doc['presentation']['result_fonts'].items():
                for row in (rows if key!='level_names' else [p for n in rows for p in n]):
                    row[0]=character(row[0],name+'/result_fonts/'+key)
            for effect in doc['skill_effects'].values():
                for row in effect.get('panel_fonts',[]):row[0]=character(row[0],name+'/panel_fonts')
                if 'elements' in effect:effect['elements']=[character(c,name+'/elements') for c in effect['elements']]
        elif name=='original_combat.json':
            decode_combat_equipment(doc)
        elif name=='original_field.json':
            validate_field(doc)
        elif name=='original_decorations.json':
            from event_resources import validate_scene_objects
            validate_scene_objects(doc)
        elif name=='original_interface.json':
            commands=doc['battle']['command_fonts']
            for i in range(0,len(commands),5):
                for j in (0,2):commands[i+j]=character(commands[i+j],name+'/command_fonts')
        documents[name]=doc
    documents['font_glyphs.json']={'schema':1,'glyphs':glyphs}
    yield from documents.items()


def compiled_documents(source):
    for name, doc in document_declarations(source):
        if name == 'original_interface.json':
            digits = doc['battle']['list_digits']
            count, columns = digits['tiles'], digits['columns']
            size = (columns * 8, ((count + columns - 1) // columns) * 8)
            image = open_indices(safe(source, digits['tile_source']), size)
            doc['battle']['list_digits'] = pack_tiles(image, count, columns).hex()
        yield name, doc


def validate_psg(doc, sample_count):
    from pcm_assets import validate_pcm_code

    def bounded(value, low, high, location):
        if type(value) is not int or not low <= value <= high:
            raise ValueError(f'{location}: invalid PSG reference or operand {value!r}')

    if doc.get('schema') != 2 or 'source_rom_sha256' in doc:
        raise ValueError('original_psg.json: invalid audio resource schema')
    commands, programs = doc['commands'], doc['programs']
    if not isinstance(commands, list) or not 1 <= len(commands) <= 32768 or not isinstance(programs, list) or not programs:
        raise ValueError('original_psg.json: expected nonempty command and program tables')
    for index, command in enumerate(commands):
        location = f'original_psg.json/commands/{index}'
        if command['operation'] == 'psg':
            bounded(command['voice'], 0, 2, location+'/voice')
            bounded(command['priority'], 0, 15, location+'/priority')
            bounded(command['program'], 0, len(programs)-1, location+'/program')
        elif command['operation'] == 'pcm':
            validate_pcm_code(command['code'], sample_count, location+'/code')
            bounded(command['parameter'], 0, 4, location+'/parameter')
        else:
            raise ValueError(f'{location}: unknown operation')
    for index, program in enumerate(programs):
        instructions = program['instructions']
        location = f'original_psg.json/programs/{index}/instructions'
        if not isinstance(instructions, list) or not instructions or instructions[-1]['op'] != 'end':
            raise ValueError(f'{location}: unterminated program')
        budget = 0
        for position, instruction in enumerate(instructions):
            at = f'{location}/{position}'
            op = instruction['op']
            budget += 1
            if budget > 1024:
                raise ValueError(f'{at}: instruction budget exceeded before yielding')
            if op in ('write', 'rest', 'end'):
                budget = 0
            if op == 'end' and position != len(instructions)-1:
                raise ValueError(f'{at}: unreachable instructions after end')
            if op == 'volume':
                bounded(instruction['value'], 0, 15, at+'/value')
            elif op == 'sound':
                bounded(instruction['command'], 0, len(commands)-1, at+'/command')
            elif op == 'write':
                bounded(instruction['first'], 0, 126, at+'/first')
                bounded(instruction['second'], 0, 255, at+'/second')
            elif op not in ('end', 'rest'):
                raise ValueError(f'{at}: unknown PSG operation')


def compiled_scores(source):
    manifest=read_json(source/'manifest.json')
    if manifest.get('schema')!=2 or 'source_rom_sha256' in manifest:raise ValueError('Invalid audio manifest schema')
    parameters = read_json(source.parent / 'documents/json/assets/audio' / manifest['pcm_parameters'])
    parameter_writes = {track['command']: track['writes'] for track in parameters['tracks']}
    for t in manifest['tracks']:
        d=read_json(safe(source,t['file']))
        if d['schema']!=2 or 'source_rom_sha256' in d or not 2<=d['frames']<=18001 or not 0<=d['loop_frame']<d['frames']-1:raise ValueError(f'{t["file"]}: invalid loop/duration')
        for source_field,target_field,header in [('fm_sequence','register_writes',['frame','port','register','value']),('pcm_sequence','pcm_requests',['frame','sample_code','attenuation'])]:
            with safe(source,d[target_field]['sequence_source']).open(newline='',encoding='utf-8') as f:
                reader=csv.reader(f)
                if next(reader,None)!=header:raise ValueError(f'{t["file"]}: invalid {source_field} columns')
                rows=[list(map(int,row)) for row in reader]
            prev=0
            for i,row in enumerate(rows):
                if len(row)!=len(header) or not prev<=row[0]<d['frames']:raise ValueError(f'{t["file"]}/{target_field}/{i}: invalid frame order')
                prev=row[0]
                if target_field=='register_writes':
                    if not 0<=row[1]<=1 or not all(0<=x<=255 for x in row[2:]):raise ValueError('Invalid FM register data')
                elif not 0<=row[1]<=255 or (row[1] and not row[1]&127) or not 0<=row[2]<=4:raise ValueError('Invalid sequenced PCM request')
            d[target_field]=rows
        if len(d['register_writes'])>200000:raise ValueError('FM write budget exceeded')
        fm = d['register_writes']
        pcm = d['pcm_requests']
        if fm[:3] != [[0, 0, 0x26, 255], [0, 0, 0x27, 0x2f], [0, 0, 0x2b, 128]]:
            raise ValueError(f'{t["file"]}: invalid captured FM initialization')
        if pcm[:2] != [[0, 0, 0], [0, 1, 0]]:
            raise ValueError(f'{t["file"]}: invalid captured PCM selection')
        ticks = sorted({frame for frame, port, register, _ in fm if frame and port == 0 and register == 0x27})
        loop_tick = next((index for index, frame in enumerate(ticks) if frame > d['loop_frame']), None)
        if loop_tick is None:
            raise ValueError(f'{t["file"]}: missing timer updates at loop boundary')
        d.update(schema=3, cold_fm=[row[1:] for row in fm[:3]], register_writes=fm[3:],
                 selection_pcm=pcm[1][1], pcm_requests=pcm[2:], tick_frames=ticks, loop_tick=loop_tick,
                 parameter_start=int(parameter_writes[t['command']][:1] == [[0, 0]]))
        t['frames']=d['frames'];t['loop_frame']=d['loop_frame'];t['writes']=len(d['register_writes'])
        yield 'assets/audio/'+t['file'],d
    yield 'assets/audio/manifest.json',manifest
