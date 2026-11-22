"""Compile declarative character packages, isolated graphics and presentation references."""
import copy
import hashlib
import json
from pathlib import Path, PurePosixPath
import tempfile
import re


def output_name(name):
    if not isinstance(name,str) or not name or any(c in name for c in '\\:<>"|?*\x00') or any(ord(c)<32 for c in name):
        raise ValueError(f'Invalid character output path: {name!r}')
    path=PurePosixPath(name)
    if name=='.' or path.is_absolute() or any(part in ('.','..') for part in path.parts) or path.as_posix()!=name:
        raise ValueError(f'Character output path escapes namespace: {name}')
    devices={'CON','PRN','AUX','NUL'}|{f'{prefix}{n}' for prefix in ('COM','LPT') for n in range(1,10)}
    if any(part.endswith(('.', ' ')) or part.split('.')[0].upper() in devices for part in path.parts):
        raise ValueError(f'Invalid Windows character output path: {name}')
    return name


def source_file(root,name):
    # Authoring manifests may use ../ to share files inside a declared root.
    # Outputs are canonical; inputs are resolved and checked against that root.
    if not isinstance(name,str) or not name or any(c in name for c in '\\:<>"|?*\x00') or any(ord(c)<32 for c in name) or PurePosixPath(name).is_absolute():
        raise ValueError(f'Invalid character source path: {name!r}')
    path=(root/name).resolve()
    if not path.is_relative_to(root.resolve()) or not path.is_file():
        raise ValueError(f'Missing or escaping character source: {name}')
    return path


def read_source(root,name):
    def unique(pairs):
        result={}
        for key,value in pairs:
            if key in result:raise ValueError(f'Duplicate JSON key in {name}: {key}')
            result[key]=value
        return result
    return json.loads(source_file(root,name).read_text(encoding='utf-8'),object_pairs_hook=unique)


def read_character_manifest(source):
    manifest = read_source(source, 'characters/packages.json')
    if set(manifest) != {'schema', 'packages'} or manifest['schema'] != 3 or not isinstance(manifest['packages'], list):
        raise ValueError('Expected character manifest schema 3 with package-owned presentations')
    return manifest


def encode(document):
    return (json.dumps(document,ensure_ascii=False,indent=2)+'\n').encode('utf-8')


def validate_asset_sources(selected,spec):
    # Admit explicitly declared roots, then verify every file used by the codec.
    names={'battle/manifest.json'}
    names.update(f'world/frames/pose-{pose:02}.png' for pose in range(17))
    images=set()
    for name,file in spec['ui_images'].items():
        if not isinstance(name,str) or name in images:raise ValueError('Invalid UI image role')
        images.add(name);names.add(file)
    if images!={'menu','record','shop_first','shop_second'}:raise ValueError('Missing character UI images')
    names.update(f"{spec['impact_root']}/impact-{n:02}.png" for n in range(1,4))
    names.add(spec['native_frames'])
    revision=read_source(selected,spec['native_frames'])
    parent=PurePosixPath(spec['native_frames']).parent
    names.update((parent/row['file']).as_posix() for row in revision['frames'].values())
    return {source_file(selected,name).relative_to(selected.resolve()).as_posix():
            hashlib.sha256(source_file(selected,name).read_bytes()).hexdigest() for name in sorted(names)}


def compile_ui_names(manifest):
    """Validate name declarations and generate the runtime glyphs and tile maps."""
    from unicode_font import register
    presentations = {}
    for package in manifest['packages']:
        assets = package.get('assets')
        if (assets is not None) != ('resources' in package):
            raise ValueError(f"{package['key']}: an owned presentation needs assets and resources")
        if assets is not None:
            key = package['presentation']
            if key in presentations:
                raise ValueError(f'Duplicate character presentation: {key}')
            format = assets.get('format')
            required = {'format', 'source'}
            optional = set()
            if format == 'png_frames':
                required |= {'native_frames', 'palette_words', 'frame_base', 'impact_root', 'exclude_actions', 'ui_images'}
                optional.add('clip_overrides')
                if not isinstance(assets.get('native_frames'), str) or not assets['native_frames']:
                    raise ValueError(f"{package['key']}: PNG assets require native_frames")
            elif format != 'rgba8':
                raise ValueError(f"{package['key']}: unknown character image format {format!r}")
            if not required <= assets.keys() <= required | optional:
                raise ValueError(f"{package['key']}: invalid {format} asset fields")
            resources = package['resources']
            if set(resources) != {'battle', 'ui'} or set(resources['battle']) != {'hit_kind', 'finish_attack_clip'}:
                raise ValueError(f"{package['key']}: invalid character presentation fields")
            if type(resources['battle']['hit_kind']) is not int or not 0 <= resources['battle']['hit_kind'] <= 255 or type(resources['battle']['finish_attack_clip']) is not bool:
                raise ValueError(f"{package['key']}: invalid character battle presentation")
            presentations[key] = resources
    if any(package['presentation'] not in presentations for package in manifest['packages']):
        raise ValueError('Missing character presentation reference')

    glyphs, names, tile_owners = {}, {}, {}
    for key, presentation in presentations.items():
        location = f'{key}/ui'
        ui = presentation['ui']
        for field in ('name_glyphs', 'name_map', 'name_tile'):
            if field in ui:
                raise ValueError(f'{location}/{field}: declare a name and glyph_tiles instead')
        name = ui.get('name')
        if not isinstance(name, str) or not 1 <= len(name) <= 2:
            raise ValueError(f'{location}/name: character name must fit the two original display cells')
        tiles = ui.get('glyph_tiles')
        if not isinstance(tiles, list) or len(tiles) != 2 or any(type(tile) is not int or not 0 <= tile <= 2044 for tile in tiles):
            raise ValueError(f'{location}/glyph_tiles: expected two starting tiles in the range 0 to 2044')
        for field, minimum, maximum in (('battle_name_background', 0, 15), ('shop_spacing', 1, 32), ('record_spacing', 1, 32)):
            value = ui.get(field)
            if type(value) is not int or not minimum <= value <= maximum:
                raise ValueError(f'{location}/{field}: expected an integer in the range {minimum} to {maximum}')

        name_glyphs = [register(char, glyphs, f'{location}/name/{i}') for i, char in enumerate(name.ljust(2, '　'))]
        for base, glyph in zip(tiles, name_glyphs):
            for tile in range(base, base + 4):
                owner_base, owner_glyph, owner = tile_owners.setdefault(tile, (base, glyph, key))
                if (base, glyph) != (owner_base, owner_glyph):
                    raise ValueError(f'{location}/glyph_tiles: tile {tile} overlaps the name tiles of {owner}')
        left, right = tiles
        name_map = [left, left + 1, right, right + 1, left + 2, left + 3, right + 2, right + 3]
        names[key] = {'name_glyphs': name_glyphs, 'name_map': name_map}
    return glyphs, names


def compile_rgba_art(source, directory, prefix, inputs, battle_art, resource_files, battle_actor_id):
    from character_runtime import compose_flare
    products = {}
    for area in ('world', 'battle', 'ui'):
        source_prefix = f'{directory}/{area}'
        target = f'{prefix}/{area}'
        descriptor_path = source_prefix + '.json'
        descriptor = read_source(source, descriptor_path)
        if descriptor.get('schema') != 1 or descriptor.get('format') != 'rgba8':
            raise ValueError(f'Invalid character RGBA descriptor: {descriptor_path}')
        inputs['editable/'+descriptor_path] = hashlib.sha256(source_file(source, descriptor_path).read_bytes()).hexdigest()
        raster = {}
        for field, suffix in (('pixels', '.rgba'), ('bindings', '.roles')):
            path = source_prefix + suffix
            data = source_file(source, path).read_bytes()
            inputs['editable/'+path] = hashlib.sha256(data).hexdigest()
            raster[field] = data
            descriptor[field] = target + suffix
        if area == 'battle' and battle_art['party'].get(str(battle_actor_id)) and 'flare' in descriptor['clips']:
            raster['pixels'], raster['bindings'] = compose_flare(
                descriptor, raster['pixels'], raster['bindings'], battle_art, resource_files)
        for field, data in raster.items():
            products[descriptor[field]] = data
        products[target + '.json'] = encode(descriptor)
    return products


def compile_packages(source,documents,resource_files):
    manifest_path='characters/packages.json'
    manifest=read_character_manifest(source)
    name_glyphs, names = compile_ui_names(manifest)
    manifest_digest=hashlib.sha256(source_file(source,manifest_path).read_bytes()).hexdigest()
    additions={};replacements={};keys=set()
    characters=[];presentations={}
    used_ids=set();world_ids=set();battle_ids=set();libraries=set()
    battle_art=documents['original_battle_art.json']
    shared=list(battle_art['party_palette'])
    has_png_assets=False
    dependencies={}
    document_inputs=['original_combat.json','original_field.json','original_battle_art.json']
    document_digests={name:hashlib.sha256(encode(documents[name])).hexdigest() for name in document_inputs}
    occupied={name.casefold() for name in resource_files}
    def put(name,data):
        name=output_name(name)
        if name.casefold() in occupied:
            raise ValueError(f'Duplicate character output: {name}')
        occupied.add(name.casefold())
        additions[name]=data
    for package in manifest['packages']:
        key=package['key']
        if not isinstance(key,str) or not re.fullmatch(r'[a-z][a-z0-9_-]*',key) or key in keys:
            raise ValueError(f'Duplicate or invalid character package key: {key}')
        keys.add(key)
        inputs={'editable/'+manifest_path:manifest_digest}
        if 'story' in package:raise ValueError('Story programs must be declared independently')
        assets=package.get('assets')
        dependencies[key]={'asset_root':assets['source'] if assets else None, 'files':inputs, 'documents':document_digests}
        definition=package['definition']
        codec=definition['codec']
        if codec!='native-v1':raise ValueError('Unknown character definition codec: '+codec)
        definition_source=definition['source']
        inputs['editable/'+definition_source]=hashlib.sha256(source_file(source,definition_source).read_bytes()).hexdigest()
        from character_source import compile_character
        compiled,progression,excluded=compile_character(read_source(source,definition_source),package,documents['original_combat.json'])
        for field,seen,maximum in [('id',used_ids,255),('world_actor_id',world_ids,127),
                                   ('battle_actor_id',battle_ids,127)]:
            value=package[field]
            if type(value) is not int or value<1 or value>maximum or value in seen:
                raise ValueError(f'Invalid or duplicate character {field}: {value}')
            seen.add(value)
        recruitment,inventory=package['recruitment'],package['inventory']
        level=recruitment['minimum_level']
        if type(level) is not int or not 1<=level<=99 or type(recruitment['follow_active_level']) is not bool:
            raise ValueError('Invalid character recruitment policy')
        for field,maximum in (('equipment_profile',255),('tactic_compatibility_mask',0xffffffff)):
            value=inventory[field]
            if type(value) is not int or not 0<=value<=maximum:
                raise ValueError(f'Invalid character inventory policy: {field}')
        if compiled.get('actor_id')!=package['id']:
            raise ValueError(f'Character definition identity/source mismatch: {key}')
        definition_output=PurePosixPath(output_name(definition['output']))
        if len(definition_output.parts)!=3 or definition_output.parts[0]!='characters' or definition_output.name!='definition.json':
            raise ValueError(f'Invalid character definition namespace: {key}')
        put(definition_output.as_posix(),encode(compiled))
        entry={name:package[name] for name in ('id','world_actor_id','battle_actor_id','presentation','recruitment','inventory')}
        entry['definition_file']=definition['output']
        entry.update(definition_format='character-rules-v2',special_progression=progression,
            excluded_skills=excluded)
        characters.append(entry)
        if assets is None:
            continue
        directory=assets['source']
        prefix=definition_output.parent.as_posix()
        library=definition_output.parent.name
        if library in libraries:raise ValueError('Duplicate battle frame library')
        libraries.add(library)
        if assets['format']=='rgba8':
            products=compile_rgba_art(source,directory,prefix,inputs,battle_art,resource_files,package['battle_actor_id'])
        else:
            from character_runtime import authored
            selected=(source/directory).resolve()
            if not selected.is_relative_to(source.resolve()):
                raise ValueError(f'Character asset root escapes source: {key}')
            inputs.update({'graphics/'+name:digest for name,digest in validate_asset_sources(selected,assets).items()})
            words=assets['palette_words']
            if not isinstance(words,list) or not 16<=len(words)<=256 or words[0]!=0 or any(type(w)is not int or w<0 or w&~0xeee for w in words):raise ValueError('Invalid indexed source palette words')
            if type(assets['frame_base'])is not int or not 1<=assets['frame_base']<=65535:raise ValueError('Invalid character frame base')
            products,shared=authored(selected,assets,shared,prefix)
            has_png_assets=True
        for name,data in products.items():put(name,data)
        resources=package['resources']
        ui=resources['ui']
        presentation={area:{'format':'rgba8','file':prefix+'/'+area+'.json'} for area in ('world','battle','ui')}
        presentation['battle'].update(library=library,**resources['battle'])
        name=names[package['presentation']]
        presentation['ui'].update(name_glyphs=name['name_glyphs'],glyph_tiles=ui['glyph_tiles'],name_map=name['name_map'],
                                  battle_name_background=ui['battle_name_background'],
                                  shop_spacing=ui['shop_spacing'],record_spacing=ui['record_spacing'])
        presentations[package['presentation']]=presentation
    if has_png_assets:put('assets/shared_party_palette.json',encode({'schema':1,'original_count':16,'colors':shared}))
    if name_glyphs:
        font=json.loads(replacements.get('font_glyphs.json',resource_files['font_glyphs.json']))
        bank=font['glyphs']
        for identity,rows in name_glyphs.items():
            if identity in bank and bank[identity]!=rows:raise ValueError('Conflicting character-name Unicode bitmap: '+identity)
            bank[identity]=rows
        replacements['font_glyphs.json']=encode(font)
    registry={'schema':2,'characters':characters,'presentations':presentations}
    registry['source_dependencies']=dependencies
    interface=copy.deepcopy(documents['original_interface.json'])
    for field in ('portraits','portrait_map','names','record_portraits','record_palette'):
        interface['menu'].pop(field,None)
    for field in list(interface['menu']):
        if field.startswith('record_actor_'):del interface['menu'][field]
    interface['shop'].pop('portraits',None)
    replacements['original_interface.json']=encode(interface)
    battle_art=copy.deepcopy(documents['original_battle_art.json']);battle_art['party']={}
    replacements['original_battle_art.json']=encode(battle_art)
    put('character_packages.json',encode(registry))
    return additions,replacements


def validate_registry(registry,files):
    """Check descriptor references and local frames independently of their owner."""
    def integer(value,minimum,maximum,field):
        if type(value) is not int or not minimum<=value<=maximum:
            raise ValueError(f'Invalid character definition field: {field}')
        return value
    if registry.get('schema')!=2:raise ValueError('Invalid character registry schema')
    if 'source_rom_sha256' in registry:raise ValueError('Character registry cannot use ROM identity')
    libraries=set()
    seen_ids={'id':set(),'world_actor_id':set(),'battle_actor_id':set()}
    skills=json.loads(files['original_combat.json'])['skills'];skill_maximum=len(skills)-1
    for key,presentation in registry['presentations'].items():
        for area in ('world','ui','battle'):
            resource=presentation[area]
            if resource['format']!='rgba8':raise ValueError(f'Unknown character {area} format: {key}')
            if output_name(resource['file']) not in files:raise ValueError(f'Missing character {area} file: {key}')
            descriptor=json.loads(files[resource['file']])
            if descriptor.get('schema')!=1 or descriptor.get('format')!='rgba8':raise ValueError('Invalid RGBA sprite descriptor')
            pixels=files[output_name(descriptor['pixels'])];bindings=files[output_name(descriptor['bindings'])]
            if len(pixels)%4 or len(bindings)!=len(pixels)//2:raise ValueError('Invalid RGBA sprite asset length')
            for frame in descriptor['frames'].values():
                if not frame['parts'] or len(frame['parts'])>80:raise ValueError('Invalid RGBA sprite parts')
                for part in frame['parts']:
                    w,h,offset=part['width'],part['height'],part['offset']
                    if any(type(v) is not int for v in (w,h,offset)) or not 1<=w<=512 or not 1<=h<=512 or not 0<=offset<=len(pixels)//4-w*h:
                        raise ValueError('RGBA sprite image outside bank')
            if area=='battle':
                library=resource['library']
                if library in libraries:raise ValueError('Duplicate battle frame library')
                libraries.add(library)
                clips=[clip for clip in descriptor['clips'].values() if isinstance(clip,dict)]
                if 'hit' in descriptor:clips.append(descriptor['hit']['animation'])
                for clip in clips:
                    if not clip['frames']:raise ValueError('Empty character animation')
                    for frame,ticks in clip['frames']:
                        if str(frame) not in descriptor['frames'] or type(ticks) is not int or not 1<=ticks<=255:raise ValueError('Invalid character animation frame/timing')
                    if any(type(n) is not int or not 0<=n<=len(clip['frames']) for n in clip['signals']):raise ValueError('Invalid character animation signal')
    for character in registry['characters']:
        identity=f"character {character.get('id')!r}"
        for field,maximum in (('id',255),('world_actor_id',127),('battle_actor_id',127)):
            integer(character.get(field),1,maximum,f'{identity}/{field}')
        for field in ('id','world_actor_id','battle_actor_id'):
            if character[field] in seen_ids[field]:raise ValueError(f'Duplicate character {field}: {character[field]}')
            seen_ids[field].add(character[field])
        if {'storage_row','rules_metadata'} & character.keys():raise ValueError('Character registry contains legacy binding metadata')
        if character.get('definition_format')!='character-rules-v2' or 'definition_file' not in character:raise ValueError('Missing unified character definition')
        if character['presentation'] not in registry['presentations']:raise ValueError('Missing character presentation reference')
        if 'definition_file' in character and character['definition_file'] not in files:raise ValueError('Missing character definition reference')
        definition=json.loads(files[character['definition_file']])
        if (definition.get('schema')!=2 or definition.get('actor_id')!=character['id']
                or {'storage_row','source_rom_sha256','raw_record_hex','growth_source'} & definition.keys()
                or 'raw_record_hex' in definition.get('initial',{})):
            raise ValueError('Invalid native character definition')
        initial=definition['initial']
        initial_level=integer(initial.get('level'),1,99,f'{identity}/initial.level')
        integer(definition.get('actor_id'),character['id'],character['id'],f'{identity}/actor_id')
        integer(initial.get('identity_byte'),character['id'],character['id'],f'{identity}/initial.identity_byte')
        recruitment=character['recruitment']
        integer(recruitment.get('minimum_level'),initial_level,99,f'{identity}/recruitment.minimum_level')
        for field in ('intelligence','speed','hp','max_hp','mp','max_mp','strength','defense','remaining_xp_word'):
            integer(initial.get(field),0,65535,f'{identity}/initial.{field}')
        integer(initial.get('xp'),0,0xffffffff,f'{identity}/initial.xp')
        for field,count in (('equipment_ids',6),('tactic_slots',30)):
            values=initial.get(field)
            if not isinstance(values,list) or len(values)!=count:
                raise ValueError(f'Invalid character definition array: {identity}/initial.{field}')
            maximum=skill_maximum if field=='tactic_slots' else 65535
            for value in values:integer(value,0,maximum,f'{identity}/initial.{field}')
        growth=definition.get('growth_by_level')
        if not isinstance(growth,list) or len(growth)!=99:
            raise ValueError(f'Character growth must define 99 levels: {identity}')
        for index,row in enumerate(growth,1):
            if integer(row.get('level'),1,99,f'{identity}/growth.level')!=index:
                raise ValueError(f'Character growth level ordering mismatch: {identity}')
        progression=character['special_progression']
        if not isinstance(progression,list) or not progression:
            raise ValueError(f'Missing character special progression: {identity}')
        boundary=0
        for row in progression:
            next_level=integer(row.get('level_upper_bound'),1,99,f'{identity}/special.level_upper_bound')
            if next_level<=boundary:raise ValueError(f'Character special levels out of order: {identity}')
            integer(row.get('skill'),0,skill_maximum,f'{identity}/special.skill')
            boundary=next_level
        if boundary!=99:raise ValueError(f'Character special progression must cover level 99: {identity}')
        excluded=character['excluded_skills']
        if not isinstance(excluded,list) or len(excluded)!=len(set(excluded)):
            raise ValueError(f'Invalid or duplicate excluded character skill: {identity}')
        for skill in excluded:integer(skill,0,skill_maximum,f'{identity}/excluded_skills')
        if 'story_file' in character or 'font_file' in character:raise ValueError('Story programs must use the independent story registry')
