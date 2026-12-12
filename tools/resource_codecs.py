"""Complete remaining source codecs. Normal compilation reads editable sources only."""
import copy
import csv
import io
import json
import struct
from asset_attributes import decode_cell
from resource_pipeline import safe, read_json
from editable_assets import decode_tiles, open_indices, pack_atlas, pack_tiles, compile_scene


def remaining_entries(source):
    return read_json(source/'manifest.json')['entries']


def compiled_remaining(source):
    for e in remaining_entries(source):
        p=safe(source,e['source']);codec=e['codec']
        if codec=='indexed8':
            count,columns=e['tiles'],e['columns']
            data=pack_atlas(open_indices(p,(columns*8,((count+columns-1)//columns)*8)),count,columns)
        else:raise ValueError(f'{p}: unsupported codec {codec}')
        yield e['name'],data


def validate_field(document, catalog=None):
    from story_schema import fields,name,number
    if type(document.get('schema')) is not int or document['schema']!=4:
        raise ValueError('Unsupported field sprite schema')
    quarter=document['field_sine_quarter']
    if not isinstance(quarter,list) or len(quarter)!=91:raise ValueError('Invalid field wave quarter cycle')
    for value in quarter:number(value,10000)
    definitions=document['definitions']
    if not isinstance(definitions,list) or not definitions:raise ValueError('Missing field sprite kinds')
    facings=('north','south','west','east')
    for kind in definitions:
        fields(kind,('id','animation','step','chase_distance','terrain_limit'))
        animation=kind['animation']
        fields(animation,('frames','frame_ticks') if 'frame_ticks' in animation else ('frames',))
        if 'frame_ticks' in animation:number(animation['frame_ticks'],65535,1)
        cycles=animation['frames']
        if isinstance(cycles,dict):
            if tuple(cycles)!=facings:raise ValueError('Field pose cycles name the four facings in walking order')
        else:cycles={'cycle':cycles}
        for label,cycle in cycles.items():
            if not isinstance(cycle,list) or not cycle:raise ValueError('Empty field pose cycle: '+label)
            for pose in cycle:number(pose,11)
    compiled_maps={}
    for map_name,scene in document['maps'].items():
        if catalog is None:raise ValueError('A map catalog is required for field maps')
        map_id=catalog.map_id(map_name);fields(scene,('objects','graphics'))
        if not isinstance(scene['objects'],list) or not isinstance(scene['graphics'],list):raise ValueError('Invalid field scene lists')
        seen=set()
        for actor in scene['objects']:
            fields(actor,('name','id','facing','walking','x','y','behavior','bank'));identity=name(actor['name'])
            if identity in seen:raise ValueError('Duplicate field object: '+identity)
            seen.add(identity)
            number(actor['id'],len(definitions),1);number(actor['bank'],2)
            if actor['facing'] not in facings:raise ValueError('Unknown field facing')
            if actor['behavior'] not in ('wander','chase','stationary'):raise ValueError('Unknown field behavior')
            if type(actor['walking']) is not bool:raise ValueError('Field walking state must be boolean')
            if actor['behavior']=='stationary' and actor['walking']:raise ValueError('Stationary field object cannot walk')
            for key in ('x','y'):number(actor[key],65535)
        compiled_maps[str(map_id)]=scene
    document['maps']=compiled_maps


def validate_encounters_document(document, catalog=None):
    if not isinstance(document.get('map_encounters'), dict):
        raise ValueError('encounters.json/map_encounters: expected a map table')
    if catalog is None:
        raise ValueError('A map catalog is required for encounters')
    document['map_encounters'] = {str(catalog.map_id(name)): kind
                                  for name, kind in document['map_encounters'].items()}


def validate_inventory_document(document, catalog=None):
    treasures = document.get('treasures', {}).get('objects')
    if not isinstance(treasures, list):
        raise ValueError('inventory.json/treasures: expected objects')
    if catalog is None:
        raise ValueError('A map catalog is required for treasures')
    for treasure in treasures:
        treasure['map'] = catalog.map_id(treasure['map'])


CELL_FIELDS = {
    'root_map', 'status', 'actions', 'description', 'equipment', 'attributes', 'use_name', 'minus', 'prompts',
    'bag_map', 'candidate_map', 'status_map', 'status_left', 'skill_bank', 'skill_levels', 'status_icons',
    'key_map', 'display_map', 'record_actions', 'record_time', 'back_map', 'maps', 'list_map', 'quantity_map',
    'digit_map', 'currency', 'icons', 'compare', 'enemy_window', 'command_window', 'compact_window',
    'party_window', 'list_window', 'divider', 'popup', 'selection', 'map',
    'meter_full', 'charge_full', 'meter_empty',
}


def _cell(cell):
    decoded = cell if isinstance(cell, dict) else decode_cell(cell)
    return [decoded['tile'], decoded['palette_bank'], decoded['flip_x'], decoded['flip_y'], decoded['foreground']]


def encode_tile_words(value, key=None):
    """Replace tile declarations with explicit [tile, bank, flip_x, flip_y, foreground] cells."""
    if isinstance(value,dict):
        if set(value)=={'tile_words'}:return [_cell(sub) for sub in value['tile_words']]
        return {name:encode_tile_words(child, name) for name,child in value.items()}
    if isinstance(value,list):
        if key in CELL_FIELDS and all(type(item) is int for item in value):
            return [_cell(item) for item in value]
        return [encode_tile_words(child) for child in value]
    return value


INTERFACE_CELL_TABLES = {
    'menu': {
        'root_map': 72, 'portrait_map': 175, 'status': 21, 'actions': 36, 'description': 56,
        'equipment': 120, 'attributes': 110, 'use_name': 16, 'minus': 2, 'prompts': 100,
        'bag_map': 396, 'candidate_map': 112, 'status_map': 204, 'status_left': 136, 'skill_bank': 460,
        'skill_levels': 74, 'status_icons': 8, 'key_map': 672, 'display_map': 32, 'record_actions': 20,
        'record_time': 24, 'record_portraits': 112,
    },
    'shop': {
        'back_map': 960, 'maps': 80, 'list_map': 96, 'quantity_map': 16, 'digit_map': 20,
        'currency': 2, 'icons': 48, 'compare': 12,
    },
    'tactics': {'icons': 16, 'actions': 24},
    'battle': {
        'enemy_window': 81, 'command_window': 81, 'compact_window': 81, 'party_window': 198,
        'list_window': 198, 'divider': 9, 'meter_full': 6, 'charge_full': 6, 'meter_empty': 6, 'list_map': 168,
    },
    'treasure': {'popup': 56, 'selection': 60},
}
INTERFACE_CELL_FLAGS = ('flip_x', 'flip_y', 'foreground')
INTERFACE_CELL_FIELDS = {'tile', 'palette_bank', *INTERFACE_CELL_FLAGS}


def interface_cell(value, location):
    if not isinstance(value, dict) or 'tile' not in value or value.keys() - INTERFACE_CELL_FIELDS:
        raise ValueError(f'{location}: expected a named interface cell with a tile')
    tile = value['tile']
    if tile is not None and (type(tile) is not int or not 0 <= tile < 2048):
        raise ValueError(f'{location}/tile: expected null or an integer from 0 to 2047')
    bank = value.get('palette_bank', 0)
    if type(bank) is not int or not 0 <= bank < 4:
        raise ValueError(f'{location}/palette_bank: expected an integer from 0 to 3')
    flags = [value.get(flag, False) for flag in INTERFACE_CELL_FLAGS]
    for flag, enabled in zip(INTERFACE_CELL_FLAGS, flags):
        if type(enabled) is not bool:
            raise ValueError(f'{location}/{flag}: expected a boolean')
    return [tile, bank, *flags]


def compile_interface_cells(document):
    """Write runtime interface tuples from the named source cells."""
    for section, fields in INTERFACE_CELL_TABLES.items():
        location = f'interface.json/{section}'
        definitions = document.get(section)
        if not isinstance(definitions, dict):
            raise ValueError(f'{location}: expected an interface section')
        if section == 'tactics' and definitions.keys() != fields.keys():
            raise ValueError(f'{location}: expected icons and actions')
        if section == 'battle' and 'packed_number_tile_base' in definitions:
            raise ValueError(f'{location}/packed_number_tile_base: number tiles are allocated by the renderer')
        for field, count in fields.items():
            cells = definitions.get(field)
            path = f'{location}/{field}'
            if not isinstance(cells, list) or len(cells) != count:
                raise ValueError(f'{path}: expected {count} interface cells')
            definitions[field] = [interface_cell(cell, f'{path}/{index}') for index, cell in enumerate(cells)]


def encode_battle_clip_ends(value):
    """Publish a clip's end code as a semantic flag instead of the ROM number."""
    if isinstance(value,dict):
        if 'frames' in value and isinstance(value['frames'],list) and value['frames'] and 'terminal' in value:
            value['clear_on_stop']=value.pop('terminal')==251
        for child in value.values():encode_battle_clip_ends(child)
    elif isinstance(value,list):
        for child in value:encode_battle_clip_ends(child)


def document_declarations(source):
    from unicode_font import register
    from glyph_text import compile_interface_text, compile_narration
    from map_catalog import find as find_map_catalog
    catalog = find_map_catalog(source)
    documents={};glyphs={}
    def character(char, location):
        return register(char,glyphs,location)
    for name in read_json(source/'manifest.json')['documents']:
        doc=read_json(safe(source,'json/'+name))
        if name=='interface.json':
            from palette import pack_fields
            pack_fields(doc,{'palette'},name);compile_interface_text(doc,glyphs)
            compile_interface_cells(doc)
            doc['schema']=2
        elif name=='narration.json':compile_narration(doc,glyphs)
        if name=='battle_art.json':
            from battle_art import CODE_FRAMES, COLOR_FIELDS, validate_restore_tables
            from palette import pack_fields
            validate_restore_tables(doc)
            pack_fields(doc,COLOR_FIELDS,name)
            doc=encode_tile_words(doc)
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
            encode_battle_clip_ends(doc)
            for effect in doc['skill_effects'].values():
                frames=CODE_FRAMES.get(effect['family'])
                if frames:effect['code_frames']=list(frames)
            doc['schema']=6
        elif name=='field.json':
            validate_field(doc, catalog)
        elif name=='decorations.json':
            from event_resources import map_regions_from_source, validate_scene_objects
            validate_scene_objects(doc, map_regions_from_source(source), catalog)
        elif name=='encounters.json':
            validate_encounters_document(doc, catalog)
        elif name=='inventory.json':
            validate_inventory_document(doc, catalog)
        elif name=='credits.json':
            from palette import pack_fields
            pack_fields(doc,{'palette'},name)
        elif name=='interface.json':
            commands=doc['battle']['command_fonts']
            for i in range(0,len(commands),5):
                for j in (0,2):commands[i+j]=character(commands[i+j],name+'/command_fonts')
        documents[name]=doc
    documents['font_glyphs.json']={'schema':1,'glyphs':glyphs}
    yield from documents.items()


def compiled_documents(source):
    for name, doc in document_declarations(source):
        if name == 'interface.json':
            digits = doc['battle']['list_digits']
            count, columns = digits['tiles'], digits['columns']
            size = (columns * 8, ((count + columns - 1) // columns) * 8)
            image = open_indices(safe(source, digits['tile_source']), size)
            doc['battle']['list_digits'] = decode_tiles(pack_tiles(image, count, columns), count).hex()
        elif name == 'battle_art.json':
            digits = doc['presentation']['reward_digits']
            if not isinstance(digits, str) or len(digits) != 20 * 64 * 2:
                raise ValueError('battle_art.json/presentation/reward_digits: expected 20 indexed8 tiles')
            try:
                bytes.fromhex(digits)
            except ValueError as error:
                raise ValueError('battle_art.json/presentation/reward_digits: expected indexed8 hex') from error
            doc['presentation']['reward_digits'] = digits.lower()
        yield name, doc


def validate_psg(doc, sample_count):
    from pcm_assets import validate_pcm_code

    def bounded(value, low, high, location):
        if type(value) is not int or not low <= value <= high:
            raise ValueError(f'{location}: invalid PSG reference or operand {value!r}')

    if doc.get('schema') != 2:
        raise ValueError('psg.json: invalid audio resource schema')
    commands, programs = doc['commands'], doc['programs']
    if not isinstance(commands, list) or not 1 <= len(commands) <= 32768 or not isinstance(programs, list) or not programs:
        raise ValueError('psg.json: expected nonempty command and program tables')
    for index, command in enumerate(commands):
        location = f'psg.json/commands/{index}'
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
        location = f'psg.json/programs/{index}/instructions'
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
    if (manifest.get('schema')!=2 or set(manifest)-{'schema','frame_rate','fm_clock','pcm_parameters','tracks'}
            or not isinstance(manifest.get('tracks'),list)):raise ValueError('Invalid audio manifest schema')
    fm_tracks=[track for track in manifest['tracks'] if track.get('format','fm')=='fm']
    if fm_tracks and 'pcm_parameters' not in manifest:raise ValueError('audio/manifest.json: missing PCM parameters')
    parameter_writes={}
    if 'pcm_parameters' in manifest:
        parameters = read_json(source.parent / 'documents/json/assets/audio' / manifest['pcm_parameters'])
        parameter_writes = {track['command']: track['writes'] for track in parameters['tracks']}
    for t in manifest['tracks']:
        if t.get('format','fm')=='wav':
            if set(t)-{'command','file','format','loop'} or not isinstance(t['file'],str) or not t['file'].endswith('.wav') or 'loop' in t and type(t['loop']) is not bool:
                raise ValueError('audio/manifest.json/tracks: invalid WAV track fields')
            data=safe(source,t['file']).read_bytes()
            if data[:4]!=b'RIFF' or data[8:12]!=b'WAVE':raise ValueError(f"{t['file']}: invalid WAV file")
            yield 'assets/audio/'+t['file'],data
            continue
        if t.get('format','fm')!='fm':raise ValueError('audio/manifest.json/tracks: unknown track format')
        if set(t)-{'command','file','frames','loop_frame','format'}:raise ValueError('audio/manifest.json/tracks: invalid track fields')
        d=read_json(safe(source,t['file']))
        if (d.get('schema')!=2 or set(d)!={'schema','register_writes','pcm_requests'}
                or any(not isinstance(d[key],str) for key in ('register_writes','pcm_requests'))):raise ValueError(f"{t['file']}: invalid score")
        if not 2<=t['frames']<=18001 or not 0<=t['loop_frame']<t['frames']-1:raise ValueError(f"{t['file']}: invalid loop/duration")
        streams={}
        for target_field,header in [('register_writes',['frame','port','register','value']),('pcm_requests',['frame','sample_code','attenuation'])]:
            with safe(source,d[target_field]).open(newline='',encoding='utf-8') as f:
                reader=csv.reader(f)
                if next(reader,None)!=header:raise ValueError(f'{t["file"]}: invalid {target_field} columns')
                rows=[list(map(int,row)) for row in reader]
            prev=0
            for i,row in enumerate(rows):
                if len(row)!=len(header) or not prev<=row[0]<t['frames']:raise ValueError(f'{t["file"]}/{target_field}/{i}: invalid frame order')
                prev=row[0]
                if target_field=='register_writes':
                    if not 0<=row[1]<=1 or not all(0<=x<=255 for x in row[2:]):raise ValueError('Invalid FM register data')
                elif not 0<=row[1]<=255 or (row[1] and not row[1]&127) or not 0<=row[2]<=4:raise ValueError('Invalid sequenced PCM request')
            streams[target_field]=rows
        if len(streams['register_writes'])>200000:raise ValueError('FM write budget exceeded')
        fm = streams['register_writes']
        pcm = streams['pcm_requests']
        if fm[:3] != [[0, 0, 0x26, 255], [0, 0, 0x27, 0x2f], [0, 0, 0x2b, 128]]:
            raise ValueError(f'{t["file"]}: invalid captured FM initialization')
        if pcm[:2] != [[0, 0, 0], [0, 1, 0]]:
            raise ValueError(f'{t["file"]}: invalid captured PCM selection')
        ticks = sorted({frame for frame, port, register, _ in fm if frame and port == 0 and register == 0x27})
        loop_tick = next((index for index, frame in enumerate(ticks) if frame > t['loop_frame']), None)
        if loop_tick is None:
            raise ValueError(f'{t["file"]}: missing timer updates at loop boundary')
        compiled = {'schema': 3, 'command': t['command'], 'frames': t['frames'], 'loop_frame': t['loop_frame'],
                    'register_writes': fm[3:], 'pcm_requests': pcm[2:], 'cold_fm': [row[1:] for row in fm[:3]],
                    'selection_pcm': pcm[1][1], 'tick_frames': ticks, 'loop_tick': loop_tick,
                    'parameter_start': int(parameter_writes[t['command']][:1] == [[0, 0]])}
        t['writes']=len(compiled['register_writes'])
        yield 'assets/audio/'+t['file'],compiled
    yield 'assets/audio/manifest.json',manifest
