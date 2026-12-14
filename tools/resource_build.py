"""Unified deterministic resource build, validation and transactional installation."""
import argparse
import copy
import json
import os
import re
import stat
import shutil
import sys
import tempfile
import uuid
from pathlib import Path
from resource_pipeline import (ROOT, atomic_rename, safe, digest, read_json, write_json, output_directory,
                               protect_project_inputs, compress_resource)
from editable_assets import (WORLD_PASSAGE_CELLS, compiled_file_units, compiled_files, finalize_scene_assets,
                             validate_scene_extent)
from map_catalog import MAX_MAP_ID, load as load_map_catalog
from resource_pipeline import compiled_graphics
from resource_codecs import compiled_indexed_atlases,compiled_documents,compiled_scores,validate_psg
from pcm_assets import compile_pcm, pcm_descriptors, validate_pcm_code
from sfx_assets import compile_sfx, validate_sfx, validate_wav
from resource_cache import ResourceCache
from resource_inputs import compiler_inputs
from resource_pack import (INDEX_NAME, PACK_FORMAT, PACK_VERSION, check_file, check_file_list,
                           fingerprint, validated_manifest)


def encode_json(document):
    return (json.dumps(document,ensure_ascii=False,indent=2)+'\n').encode('utf-8')


def source_data(source, cache=None):
    from character_runtime import compile_npc_layouts
    from npc_art import compile_npc_art

    def scene_units():
        for unit, roots, read in compiled_file_units(source):
            yield unit, roots, lambda read=read: [
                (name if name.startswith('source/') else 'assets/' + name, value) for name, value in read()]

    def audio_pcm():
        streams, pcm = compile_pcm(source/'pcm')
        yield from streams.items()
        yield 'pcm.json', pcm

    def audio_sfx():
        streams, sfx = compile_sfx(source/'sfx')
        yield from streams.items()
        yield 'sfx.json', sfx

    groups = (
        ('scenes-and-actors', ('scenes', 'actors'), lambda: (
            (name if name.startswith('source/') else 'assets/'+name, data)
            for name, data in compiled_files(source))),
        ('npc-layouts', ('world_layouts.json',), lambda: [('npcs/layouts.json', compile_npc_layouts(source))]),
        ('npc-art', ('actors', 'world_layouts.json'), lambda: compile_npc_art(source).items()),
        ('graphics', ('graphics',), lambda: ((name, data) for name, data, _ in compiled_graphics(source/'graphics'))),
        ('actor-jumps', ('actors/world_jumps',), lambda: compiled_indexed_atlases(source/'actors/world_jumps')),
        ('dialogue-art', ('dialogue',), lambda: compiled_indexed_atlases(source/'dialogue')),
        ('documents', ('documents', 'scenes/maps.json'),
         lambda: compiled_documents(source/'documents')),
        ('pcm', ('pcm',), audio_pcm),
        ('sfx', ('sfx',), audio_sfx),
        ('scores', ('scores', 'documents/json/assets/audio'), lambda: compiled_scores(source/'scores')),
    )
    files, documents = {}, {}
    for category, roots, read in groups:
        # Structured scene records intentionally stay in memory; the byte cache
        # serializes only binary resources and JSON documents.
        if cache and category == 'scenes-and-actors':
            resources = cache.convert_units(category, scene_units())
        elif cache:
            resources = cache.convert(category, roots, read)
        else:
            resources = read()
        for name, value in resources:
            if name in files or name in documents:
                raise ValueError(f'Duplicate compiled output: {name}')
            safe(source, name)
            target = documents if isinstance(value, dict) else files
            target[name] = value
    return files, documents


def update_file_metadata(value,files,prefix=''):
    if isinstance(value,dict):
        if isinstance(value.get('file'),str):
            name=prefix+value['file']
            if name in files:
                if 'bytes' in value:value['bytes']=len(files[name])
                if 'length' in value:value['length']=len(files[name])
                if 'sha256' in value:value['sha256']=digest(files[name])
        for child in value.values():update_file_metadata(child,files,prefix)
    elif isinstance(value,list):
        for child in value:update_file_metadata(child,files,prefix)


def serialize_resources(files,documents):
    if set(files)&set(documents):raise ValueError('Binary and JSON resource outputs overlap')
    # Register score output before resolving manifest SHA fields.
    for name,doc in documents.items():
        if name.startswith('assets/audio/') and name!='assets/audio/manifest.json':
            files[name]=encode_json(doc)
    for name,doc in documents.items():
        prefix='assets/audio/' if name=='assets/audio/manifest.json' else ''
        update_file_metadata(doc,files,prefix)
        files[name]=encode_json(doc)
    return files


def compile_declarations(source, files, documents):
    from combat_compiler import compile_combat_tables, register_trait_glyphs
    compile_combat_tables(source, documents)
    from economy_compiler import compile_economy
    economy_input={**files,**{name:encode_json(doc) for name,doc in documents.items()}}
    for name,data in compile_economy(source,economy_input).items():
        if name.endswith('.json'):documents[name]=json.loads(data)
        else:files[name]=data
    register_trait_glyphs(documents,source)


def compile_story_project(source, files, documents, chapter=None):
    from character_packages import read_character_manifest, read_source
    from story_chapters import load_chapters
    from event_linker import EventLinker
    from event_rewards import validate_rewards
    from mainline_compiler import compile_mainline
    from campaign_compiler import compile_campaign, compile_namespace
    from event_operations import declared_party_capacity
    from map_triggers import compile_map_triggers, event_tiles, place_tiles

    project = load_chapters(source)
    catalog = load_map_catalog(source)
    documents['progress_flags.json'] = {'schema': 1, 'flags': list(project.flags.values())}
    if chapter is not None and chapter not in project.chapters:
        raise ValueError(f'Unknown chapter {chapter!r}')
    active_namespaces = [space for space in project.namespaces.values() if space['events']]
    linker = EventLinker(active_namespaces, project=project)
    characters = read_character_manifest(source)
    known = {package['id'] for package in characters['packages']}
    glyphs = documents['font_glyphs.json']['glyphs']
    if chapter is not None:
        path = project.chapters[chapter]
        package = project.chapter_packages[chapter]
        namespace = project.namespaces[package]
        selected = project.selection(chapter)
        validate_rewards(namespace, documents['inventory.json'], documents['items.json'], documents['skills.json'])
        if namespace is project.entry:
            compile_mainline(source, project, documents, glyphs, linker, selected, files=files, catalog=catalog)
            graph = documents['events.json']
        else:
            graph = {'nodes': {}, 'dialogues': {}}
            compile_namespace(source, project, namespace, graph, glyphs,
                              lambda event, value: linker.target(package, event, value), selected,
                              party_capacity=declared_party_capacity(project.entry),
                              progress_flags=project.flags,
                              catalog=catalog)
        place_tiles(files, event_tiles(project, linker), catalog)
        # Chapter compilation consumes structured scene records. Match the full
        # build by checking event targets against the finalized TTSC files.
        finalize_scene_assets(files)
        from event_contract import validate_event_node
        for key, node in graph['nodes'].items():
            validate_event_node(node, f'{path}/{key}')
            validate_event_scene(node, files, f'{path}/{key}')
        return len(graph['nodes']), path
    for namespace in project.namespaces.values():
        validate_rewards(namespace, documents['inventory.json'], documents['items.json'], documents['skills.json'])
    buildings = compile_mainline(source, project, documents, glyphs, linker, files=files, catalog=catalog)
    compile_campaign(source, project, documents, linker, known, catalog)
    documents['map_triggers.json'] = compile_map_triggers(
        files, documents['events.json'], documents['map_progress.json'],
        event_tiles(project, linker), catalog=catalog)
    from building_compiler import finalize_buildings
    finalize_buildings(source, files, documents, buildings)
    return len(documents['map_triggers.json']['scenes']), None


def validate_scene_catalog(source, files):
    prefix, suffix = 'assets/scenes/', '/scene'
    keys = {name[len(prefix):-len(suffix)] for name in files
            if name.startswith(prefix) and name.endswith(suffix)}
    load_map_catalog(source).check_scene_keys(keys, source / 'scenes/maps.json')


def build(source, cache=None):
    if cache is not None:
        cached = cache.load_build()
        if cached is not None:
            return cached
    files,documents=source_data(source, cache)
    validate_scene_catalog(source, files)
    compile_declarations(source, files, documents)
    compile_story_project(source, files, documents)
    from battle_art import compile_battle_effect_art,compile_enemy_art
    files.update(compile_enemy_art(source,documents['battle_art.json']))
    files.update(compile_battle_effect_art(source,documents['battle_art.json']))
    from world_art import compile_world_art
    files.update(compile_world_art(source,documents))
    finalize_scene_assets(files)
    files=serialize_resources(files,documents)
    from opening_assets import compile_opening
    def opening():
        return compile_opening(source/'opening').items()
    title = cache.convert('opening', ('opening',), opening) if cache else opening()
    for name,data in title:
        if name in files:raise ValueError(f'Duplicate opening output: {name}')
        files[name]=data
    from character_packages import compile_packages
    additions,replacements=compile_packages(source,documents,files)
    for name,data in additions.items():
        if name in files:raise ValueError(f'Duplicate compiled character output: {name}')
        files[name]=data
    files.update(replacements)
    from unicode_font import license_files
    files.update(license_files())
    publish_runtime(files)
    validate_static_content(files)
    if cache is not None:
        cache.save_build(files)
    return files


def check_content(source, chapter=None):
    from character_packages import compile_ui_names, package_presentations, read_character_manifest, read_source, validate_and_resolve_trait_effects
    from character_source import compile_character, validate_experience
    from combat_compiler import register_trait_glyphs, validate_combat, validate_traits
    from resource_codecs import document_declarations

    documents = dict(document_declarations(source/'documents'))
    documents['assets/audio/manifest.json'] = read_source(source, 'scores/manifest.json')
    samples = pcm_descriptors(read_source(source, 'pcm/pcm.json'))
    validate_psg(documents['psg.json'], len(samples))
    validate_sfx(read_source(source, 'sfx/sfx.json'), len(documents['psg.json']['commands']),
                 documents['psg.json'].get('signals', {}))
    files = {}
    compile_declarations(source, files, documents)
    register_trait_glyphs(documents, source)
    validate_combat(documents)
    from battle_art import validate_battle_art
    validate_battle_art(source, documents['battle_art.json'])
    from world_art import validate_world_art
    validate_world_art(source, documents)
    manifest = read_character_manifest(source)
    validate_experience(read_source(source,'characters/experience.json'))
    compile_ui_names(manifest, source)
    defined_traits = validate_traits(documents)
    for package in manifest['packages']:
        path = package['definition']
        compile_character(read_source(source, path), package, documents['skills.json'], documents['items.json'], defined_traits)
        if not package_presentations(package) or package['assets']['format'] != 'rgba8':
            continue
        assets = package['assets']
        descriptor = read_source(source, f"{assets['source']}/battle.json")
        valid_ids = set(descriptor['frames'])
        name_to_id = {f.get('name'): int(fid) for fid, f in descriptor['frames'].items() if isinstance(f.get('name'), str)}
        definition = read_source(source, path)
        validate_and_resolve_trait_effects(
            {str(binding['id']): binding['performance'] for binding in definition['traits'] if 'performance' in binding},
            {binding['id'] for binding in definition['traits']}, valid_ids, name_to_id, source, f"{package['key']}/traits")
    for name, data in compiled_files(source):
        files[name if name.startswith('source/') else 'assets/' + name] = data
    validate_scene_catalog(source, files)
    count, path = compile_story_project(source, files, documents, chapter)
    if chapter is None:
        finalize_scene_assets(files)
        validate_story_graphs(documents, files)
    return count, path


def publish_runtime(files):
    """Publish render-ready resources; intermediate source banks never ship."""
    from character_runtime import normalize_npcs
    files.update(normalize_npcs(files))
    art=json.loads(files['battle_art.json'])
    def strings(value):
        if isinstance(value,dict):
            for child in value.values():yield from strings(child)
        elif isinstance(value,list):
            for child in value:yield from strings(child)
        elif isinstance(value,str):yield value
    banks=art.pop('banks')
    used=set(strings(art))
    art['banks']={key:value for key,value in banks.items() if key in used}
    files['battle_art.json']=encode_json(art)
    from resource_pipeline import references
    required={target for name,data in files.items() if name.endswith('.json')
              for _,target in references(json.loads(data))}
    for name in list(files):
        if name.startswith('source/') or (name.endswith('.bin') and name.startswith(('assets/battle/','assets/interface/')) and name not in required):
            del files[name]


def validate_static_content(files):
    """Validate every published static resource once at the build boundary."""
    from resource_pipeline import references
    from unicode_font import validate_font, validate_text_glyphs
    def unique_object(pairs):
        result={}
        for key,value in pairs:
            if key in result:raise ValueError(f'duplicate JSON key {key!r}')
            result[key]=value
        return result
    documents={}
    for name,data in files.items():
        if not name.endswith('.json'):continue
        try:documents[name]=json.loads(data,object_pairs_hook=unique_object)
        except (UnicodeDecodeError,json.JSONDecodeError,ValueError) as error:
            raise ValueError(f'{name}: {error}') from error
    validate_audio_catalogues(documents, files)
    sound_count = len(documents['psg.json']['commands'])
    art = documents['battle_art.json']
    if art['schema'] != 6:
        raise ValueError('battle_art.json: expected battle art schema 6')
    def check_sounds(node, location):
        if isinstance(node, dict):
            for key, value in node.items():
                path = location + '/' + key
                if key in ('sound', 'impact_sound', 'start_sound', 'attack_sound') and type(value) is int:
                    if not 0 <= value < sound_count:
                        raise ValueError(f'{path}: unknown sound ID {value}')
                else:
                    check_sounds(value, path)
        elif isinstance(node, list):
            for index, value in enumerate(node):
                check_sounds(value, f'{location}/{index}')
    check_sounds(art, 'battle_art.json')
    for name, document in documents.items():
        if name.startswith('characters/') and name.endswith('/battle.json'):
            check_sounds(document, name)
    from combat_compiler import validate_combat
    validate_combat(documents)
    validate_font(documents)
    if 'character_packages.json' in files:
        from character_packages import validate_registry
        validate_registry(documents['character_packages.json'],files)
    glyphs = documents['font_glyphs.json']['glyphs']
    for name,doc in documents.items():
        if name != 'font_glyphs.json':
            validate_text_glyphs(doc, glyphs, name)
        for pointer,target in references(doc):
            if target not in files:raise ValueError(f'{name}{pointer}: missing {target}')
    validate_story_graphs(documents, files)

    scenes={name.rsplit('/',1)[0] for name in files if name.startswith('assets/scenes/')}
    if not scenes:raise ValueError('No compiled scenes')
    scene_sizes={}
    for prefix in sorted(scenes):
        if not re.fullmatch(r'assets/scenes/[0-9A-F]{4}_[0-9A-F]{4}',prefix):
            raise ValueError(f'Invalid scene resource directory: {prefix}')
        name = prefix + '/scene.ttsc'
        data = files.get(name)
        if data is None or len(data) < 36 or data[:8] != b'TTSC\x02\x00\x24\x00':
            raise ValueError(f'Missing or invalid scene container: {name}')
        width = int.from_bytes(data[8:10], 'little')
        height = int.from_bytes(data[10:12], 'little')
        tile_count = int.from_bytes(data[22:24], 'little')
        palette_count = int.from_bytes(data[24:26], 'little')
        cell_count = int.from_bytes(data[28:32], 'little')
        passage_count = int.from_bytes(data[32:36], 'little')
        validate_scene_extent(width, height, name)
        if (cell_count != width * height * 16 or passage_count != width * height or not tile_count
                or not 64 <= palette_count <= 4096 or palette_count % 16):
            raise ValueError(f'Invalid scene dimensions: {name}')
        expected = 36 + palette_count * 4 + passage_count + cell_count * 4 + tile_count * 64
        if len(data) != expected:
            raise ValueError(f'Invalid scene container length: {name}')
        scene_sizes[prefix.rsplit('/',1)[1]]=(width,height)
    validate_content_contracts(documents, files, scene_sizes)
    if 'assets/scenes/0000_0000/scene.ttsc' in files:
        ow_meta = files['assets/scenes/0000_0000/scene.ttsc']
        ow_w, ow_h = int.from_bytes(ow_meta[8:10], 'little') * 32, int.from_bytes(ow_meta[10:12], 'little') * 32
        for index, obj in enumerate(documents['field.json'].get('maps', {}).get('0', {}).get('objects', [])):
            if not (0 <= obj['x'] < ow_w and 0 <= obj['y'] < ow_h):
                raise ValueError(f'field.json/maps/0/objects/{index}: ({obj["x"]},{obj["y"]}) outside {ow_w}x{ow_h}')
        for index, obj in enumerate(documents['decorations.json'].get('objects', [])):
            if obj.get('map') == 0 and not (0 <= obj['x'] < ow_w and 0 <= obj['y'] < ow_h):
                raise ValueError(f'decorations.json/objects/{index}: ({obj["x"]},{obj["y"]}) outside {ow_w}x{ow_h}')
    from event_resources import validate_shop_shelves
    validate_shop_shelves(documents['shops.json'], documents['items.json'])


def validate_audio_catalogues(documents, files):
    for name in documents:
        if name in ('pcm.json','psg.json') or name.startswith('assets/audio/') and name.endswith('.json'):
            doc=documents[name]
            is_score = name.startswith('assets/audio/') and 'register_writes' in doc
            if type(doc.get('schema')) is not int or doc['schema']!=(3 if is_score else 2):
                raise ValueError(f'{name}: invalid audio resource schema')
    samples=pcm_descriptors(documents['pcm.json'],compiled=True)
    validate_psg(documents['psg.json'],len(samples))
    for index,entry in enumerate(validate_sfx(documents['sfx.json'],len(documents['psg.json']['commands']),
                                              documents['psg.json'].get('signals',{}))):
        if entry['file'] not in files:raise ValueError(f"sfx.json/sounds/{index}/file: missing {entry['file']}")
        validate_wav(files[entry['file']],entry['file'])
    for index,sample in enumerate(samples):
        path=sample['file']
        if path not in files or sample['length']!=len(files[path]) or sample['sha256']!=digest(files[path]):
            raise ValueError(f'pcm.json/samples/{index}: invalid compiled sample {path}')
    manifest=documents['assets/audio/manifest.json']
    if not isinstance(manifest['tracks'],list) or not manifest['tracks']:
        raise ValueError('assets/audio/manifest.json: expected music tracks')
    commands=set()
    for index,track in enumerate(manifest['tracks']):
        if type(track['command']) is not int or not 0<=track['command']<=32767:
            raise ValueError(f'assets/audio/manifest.json/tracks/{index}: invalid music ID')
        if track['command'] in commands:raise ValueError('Duplicate audio command')
        commands.add(track['command'])
        if track.get('format','fm')=='wav':
            if set(track)-{'command','file','format','loop'} or not isinstance(track.get('file'),str) or not track['file'].endswith('.wav') or ('loop' in track and type(track['loop']) is not bool):
                raise ValueError(f'assets/audio/manifest.json/tracks/{index}: invalid WAV track fields')
            target='assets/audio/'+track['file']
            if target not in files or files[target][:4]!=b'RIFF' or files[target][8:12]!=b'WAVE':
                raise ValueError(f'{target}: missing or invalid WAV track')
            continue
        if track.get('format','fm')!='fm':raise ValueError('audio/tracks: unknown track format')
        target='assets/audio/'+track['file']
        if target not in files:raise ValueError(f'audio/tracks/{index}: missing score')
        score=documents[target]
        if score['command']!=track['command']:raise ValueError(f'{target}: score command mismatch')
        validate_pcm_code(score['selection_pcm'],len(samples),f'{target}/selection_pcm')
        for position,row in enumerate(score['pcm_requests']):
            location=f'{target}/pcm_requests/{position}'
            if (not isinstance(row,list) or len(row)!=3 or any(type(value) is not int for value in row)
                    or not 0<=row[0]<score['frames'] or not 0<=row[2]<=4):
                raise ValueError(f'{location}: invalid PCM request')
            validate_pcm_code(row[1],len(samples),location)
        for field in ('frames','loop_frame'):
            if score[field]!=track[field]:raise ValueError(f'{target}: manifest {field} mismatch')
    if 'pcm_parameters' in manifest:
        target='assets/audio/'+manifest['pcm_parameters']
        if target not in files:raise ValueError(f'pcm_parameters: missing {target}')
        parameters=documents[target]
        if parameters.get('schema')!=2 or parameters.get('frame_rate')!=60:
            raise ValueError('pcm_parameters: invalid schema or frame rate')
        scores={track['command']:track for track in manifest['tracks'] if track.get('format','fm')=='fm'};seen=set()
        for track in parameters['tracks']:
            command=track['command']
            if type(command) is not int or command not in scores or command in seen or track['frames']!=scores[command]['frames']:
                raise ValueError('pcm_parameters: duplicate or mismatched track')
            seen.add(command);previous=0
            for row in track['writes']:
                if not isinstance(row,list) or len(row)!=2 or any(type(x) is not int for x in row) or not previous<=row[0]<track['frames'] or not 0<=row[1]<=4:
                    raise ValueError('pcm_parameters: invalid ordered attenuation write')
                previous=row[0]
        if seen!=set(scores):raise ValueError('pcm_parameters: missing track')


def validate_content_contracts(documents, files, scene_sizes):
    """Cross-check identities that only meet in the runtime scene and battle layers."""
    by_map = {}
    for key, (width, height) in scene_sizes.items():
        validate_scene_extent(width, height, f'assets/scenes/{key}')
        by_map.setdefault(int(key[:4], 16), []).append(width * height)

    def scene_limit(map_id):
        sizes = by_map.get(map_id)
        if not sizes:
            raise ValueError(f'No compiled scene for map {map_id}')
        return min(sizes)

    progress = documents.get('map_progress.json')
    if progress is not None:
        if progress.get('schema') != 3:
            raise ValueError('map_progress.json: expected schema 3')
        for map_key, rules in progress.get('maps', {}).items():
            if re.fullmatch(r'0|[1-9][0-9]{0,4}', map_key) is None or int(map_key) > MAX_MAP_ID:
                raise ValueError(f'map_progress/maps/{map_key}: invalid map identity')
            if not isinstance(rules, list) or len(rules) > WORLD_PASSAGE_CELLS:
                raise ValueError(f'map_progress/maps/{map_key}: invalid progress rule count')
            limit = scene_limit(int(map_key))
            for index, rule in enumerate(rules):
                cell = rule.get('cell') if isinstance(rule, dict) else None
                if type(cell) is not int or not 0 <= cell < limit:
                    raise ValueError(f'map_progress/maps/{map_key}/{index}: cell outside {limit} cells')
                if rule.get('passage') not in ('open', 'conditional', 'blocked'):
                    raise ValueError(f'map_progress/maps/{map_key}/{index}: invalid passage')
    flags = documents.get('progress_flags.json')
    if flags is None or flags.get('schema') != 1 or not isinstance(flags.get('flags'), list):
        raise ValueError('progress_flags.json: missing or invalid progress flags')

    triggers = documents.get('map_triggers.json')
    if triggers is not None:
        for scene_key, rows in triggers.get('scenes', {}).items():
            if scene_key not in scene_sizes:
                raise ValueError(f'map_triggers/scenes/{scene_key}: missing compiled scene')
            width, height = scene_sizes[scene_key]
            for cell_key in rows:
                if re.fullmatch(r'0|[1-9][0-9]{0,4}', cell_key) is None or int(cell_key) >= width * height:
                    raise ValueError(f'map_triggers/scenes/{scene_key}/{cell_key}: cell outside {width * height} cells')

    buildings = documents.get('buildings.json')
    if buildings is not None:
        psg = documents['psg.json']
        signals = psg.get('signals', {})
        signal_names = list(signals)
        command_count = len(psg.get('commands', []))
        for name, command in signals.items():
            if type(command) is not int or not 0 <= command < command_count:
                raise ValueError(f'psg.json/signals/{name}: command {command!r} outside the command table')

        def check_sound(part, location, source):
            for signal_key, id_key in (('sound_open', 'sound_open_id'), ('sound_close', 'sound_close_id')):
                if signal_key not in source and id_key not in source:
                    continue
                signal = source.get(signal_key)
                if signal is not None:
                    if not isinstance(signal, str) or signal not in signals:
                        raise ValueError(f'{location}/{signal_key}: unknown sound signal {signal!r}')
                sound_id = source.get(id_key)
                if sound_id is not None:
                    if type(sound_id) is not int or not 0 <= sound_id < len(signal_names):
                        raise ValueError(f'{location}/{id_key}: unknown building sound id {sound_id!r}')
                    if signal is not None and signal_names[sound_id] != signal:
                        raise ValueError(f'{location}/{id_key}: sound id does not match {signal!r}')

        for instance in buildings.get('instances', []):
            for visual in instance.get('visuals', []):
                scene_key = f'{instance["map"]:04X}_{visual:04X}'
                if scene_key not in scene_sizes:
                    raise ValueError(f'buildings.json/instances/{instance.get("id")}: missing scene {scene_key}')
                width, height = scene_sizes[scene_key]
                for part in instance.get('parts', []):
                    check_sound(part, f'buildings.json/instances/{instance.get("id")}/parts/{part.get("name")}',
                                part.get('visual', {}))
                    for cell in part.get('cells', []):
                        x, y = cell
                        if not (0 <= x < width and 0 <= y < height):
                            raise ValueError(f'buildings.json/instances/{instance.get("id")}/parts/{part.get("name")}: '
                                             f'cell ({x},{y}) outside {width}x{height}')
        for prototype in buildings.get('prototypes', []):
            for part in prototype.get('parts', []):
                check_sound(part, f'buildings.json/prototypes/{prototype.get("id")}/parts/{part.get("name")}', part)

    inventory = documents.get('inventory.json')
    if inventory is not None:
        items = {row['id'] for row in documents.get('items.json', {}).get('items', [])}
        skills = {row['id'] for row in documents.get('skills.json', {}).get('skills', [])}
        for index, obj in enumerate(inventory.get('treasures', {}).get('objects', [])):
            limit = scene_limit(obj['map'])
            if not 0 <= obj['cell'] < limit:
                raise ValueError(f'inventory.json/treasures/objects/{index}: cell {obj["cell"]} outside {limit} cells')
            reward = obj.get('reward', {})
            if reward.get('kind') == 'item' and reward.get('id') not in items:
                raise ValueError(f'inventory.json/treasures/objects/{index}: unknown item {reward.get("id")}')
            if reward.get('kind') == 'tactic' and reward.get('id') not in skills:
                raise ValueError(f'inventory.json/treasures/objects/{index}: unknown tactic {reward.get("id")}')

    npcs = documents.get('npc_scenes.json')
    if npcs is not None:
        for map_key, scene in npcs.get('maps', {}).items():
            for index, actor in enumerate(scene.get('actors', [])):
                facing = actor.get('facing')
                position = actor.get('position')
                frame = actor.get('frame', 0)
                if facing not in ('north', 'south', 'west', 'east'):
                    raise ValueError(f'npc_scenes/maps/{map_key}/actors/{index}: invalid facing {facing}')
                if not isinstance(position, list) or len(position) != 2:
                    raise ValueError(f'npc_scenes/maps/{map_key}/actors/{index}: invalid position')
                if type(frame) is not int or not 0 <= frame <= 3:
                    raise ValueError(f'npc_scenes/maps/{map_key}/actors/{index}: invalid frame {frame}')
                if 'pose' in actor and actor['pose'] != 'special':
                    raise ValueError(f'npc_scenes/maps/{map_key}/actors/{index}: invalid pose {actor["pose"]}')
                if 'heading' in actor:
                    if actor['heading'] not in ('north', 'south', 'west', 'east'):
                        raise ValueError(f'npc_scenes/maps/{map_key}/actors/{index}: invalid heading')
                    if 'roaming' not in actor:
                        raise ValueError(f'npc_scenes/maps/{map_key}/actors/{index}: heading without roaming')

    psg = documents.get('psg.json')
    manifest = documents.get('assets/audio/manifest.json')
    music_ids = {track['command'] for track in manifest.get('tracks', [])} if manifest is not None else set()
    if psg is not None and manifest is not None:
        sound_count = len(psg.get('commands', []))
        events = documents.get('events.json')
        if events is not None:
            for node_key, node in events.get('nodes', {}).items():
                if not isinstance(node, dict):
                    continue
                if node.get('op') == 'sound':
                    value = node.get('value')
                    if type(value) is not int or not 0 <= value < sound_count:
                        raise ValueError(f'events.json/nodes/{node_key}/value: unknown sound ID {value}')
                if node.get('op') == 'music' and node.get('value') not in music_ids:
                    raise ValueError(f'events.json/nodes/{node_key}/value: unknown music ID {node.get("value")}')
            for map_key, music in events.get('map_music', {}).items():
                if music not in music_ids:
                    raise ValueError(f'events.json/map_music/{map_key}: unknown music ID {music}')

    encounters = documents.get('encounters.json')
    if encounters is not None and psg is not None:
        from combat_compiler import encounter_rows_by_id
        encounters_by_id = encounter_rows_by_id(encounters)
        enemy_ids = {row['id'] for row in documents.get('enemies.json', {}).get('enemies', [])}
        backgrounds = documents['battle_art.json']['backgrounds']
        if not isinstance(backgrounds, dict):
            raise ValueError('battle_art.json/backgrounds: expected encounter ID keys')
        for identity, enc in encounters_by_id.items():
            if enc.get('formations') and str(identity) not in backgrounds:
                raise ValueError(f'encounters.json/encounters/{identity}: missing battle background')
            if enc.get('music') not in music_ids:
                raise ValueError(f'encounters.json/encounters/{identity}/music: unknown music ID {enc.get("music")}')
            for formation in enc.get('formations', []):
                for member in formation.get('members', []):
                    enemy = member.get('enemy')
                    x, y = member.get('x'), member.get('y')
                    if enemy not in enemy_ids:
                        raise ValueError(f'encounters.json/encounters/{identity}: unknown enemy ID {enemy}')
                    if type(x) is not int or type(y) is not int or not -512 <= x <= 512 or not -512 <= y <= 512:
                        raise ValueError(f'encounters.json/encounters/{identity}: invalid member coordinate ({x},{y})')
        for map_key, kind in encounters.get('map_encounters', {}).items():
            if type(kind) is not int or kind not in encounters_by_id or not encounters_by_id[kind].get('formations'):
                raise ValueError(f'encounters.json/map_encounters/{map_key}: invalid encounter kind {kind}')
        for node_key, node in documents.get('events.json', {}).get('nodes', {}).items():
            if isinstance(node, dict) and node.get('op') == 'battle' and 'value' in node:
                kind = node['value']
                if type(kind) is not int or kind not in encounters_by_id or not encounters_by_id[kind].get('formations'):
                    raise ValueError(f'events.json/nodes/{node_key}/value: invalid encounter kind {kind}')


def validate_story_graphs(documents, files):
    from story_actor_flow import validate_actor_flow
    from event_contract import COMPILED_STORY_SCHEMA, validate_event_node
    from event_operations import event_edges
    events=documents['events.json']
    if events['schema'] != COMPILED_STORY_SCHEMA:
        raise ValueError(f'events.json: expected chapter event schema {COMPILED_STORY_SCHEMA}')
    targets = events['nodes']
    participant_cast = {}
    participant_movements = {}
    for key, node in targets.items():
        location = f'events.json/nodes/{key}'
        validate_event_node(node, location)
        for target in event_edges(node):
            if target not in targets:
                raise ValueError(f'{location}: unknown event target {target!r}')
        validate_event_scene(node, files, location)
        for participant in node.get('participants', []):
            operation = participant['operation']
            actor = operation['actor']
            if operation['op'] == 'place_actor':
                reference = operation['reference']
                if participant_cast.setdefault(actor, reference) != reference:
                    raise ValueError(f'{location}: inconsistent conditional cast reference for {actor}')
            else:
                participant_movements[actor] = location
    for actor, location in participant_movements.items():
        if actor not in participant_cast:
            raise ValueError(f'{location}: conditional movement has no conditional cast for {actor}')
    for trigger in events['campaign']['triggers']:
        if trigger['entry'] not in targets:
            raise ValueError(f"Unknown trigger node: {trigger['name']}")

    if 'entries' in events:
        raise ValueError('events.json: numbered region entries are not supported')
    for label, target in (('start/node', events.get('start', {}).get('node')),
                          ('system_battle', events.get('system_battle'))):
        if not isinstance(target, str) or target not in targets:
            raise ValueError(f'events.json/{label}: missing event {target!r}')
    validate_actor_flow(documents)


def validate_event_scene(node, files, location):
    if node['op'] == 'prepare_scene':
        map_id, visual = node['map'], node['visual']
        prefix = f'assets/scenes/{map_id:04X}_{visual:04X}'
        if prefix + '/scene.ttsc' not in files:
            raise ValueError(f'{location}/map: missing scene {map_id}/{visual}')


def linked(path):
    info = path.lstat()
    reparse = getattr(info, 'st_file_attributes', 0) & getattr(stat, 'FILE_ATTRIBUTE_REPARSE_POINT', 0x400)
    return stat.S_ISLNK(info.st_mode) or reparse


# Raw touch UI art ships as APK assets and is never compiled into the pack, so
# it must not change the pack identity.
UNPACKED_SOURCE_DIRECTORIES = ('android',)


def input_fingerprints(source):
    return {path.relative_to(source).as_posix(): digest(path.read_bytes()) for path in tree_files(source)
            if path.relative_to(source).parts[0] not in UNPACKED_SOURCE_DIRECTORIES}


def build_cache(source, directory, inputs=None):
    """Create a content-addressed cache bound to this source tree and toolchain."""
    from PIL import __version__ as pillow_version
    inputs = inputs if inputs is not None else input_fingerprints(source)
    toolchain = {path.relative_to(ROOT).as_posix(): digest(path.read_bytes()) for path in compiler_inputs()}
    toolchain.update(python=list(sys.version_info), pillow=pillow_version)
    return ResourceCache(directory, inputs, fingerprint(toolchain), fingerprint)


def tree_files(root):
    for path in sorted(root.rglob('*')):
        if linked(path):
            raise ValueError(f'Resource tree contains a link: {path}')
        if path.is_file():
            yield path


def build_manifest(files,source):
    inputs=input_fingerprints(source)
    outputs={name:{'sha256':digest(data),'bytes':len(data)} for name,data in sorted(files.items())}
    return validated_manifest({'schema':PACK_VERSION,'format':PACK_FORMAT,
                               'content_id':fingerprint(outputs),'source_id':fingerprint(inputs),
                               'inputs':inputs,'files':outputs})


def publication_files(files):
    """Keep entry-specific fields local and compress each distinct body once."""
    result = {}
    for name, data in files.items():
        if name.startswith('assets/scene_bodies/'):
            raise ValueError(f'Reserved scene body path: {name}')
        if name.startswith('assets/scenes/') and name.endswith('/scene.ttsc'):
            if len(data) < 36 or data[:8] != b'TTSC\x02\x00\x24\x00':
                raise ValueError(f'Invalid compiled scene: {name}')
            body = data[:12] + bytes(10) + data[22:]
            key = digest(body)
            path = f'assets/scene_bodies/{key}.ttsc'
            if path not in result:
                result[path] = compress_resource(body)
            data = b'TTSC\x03\x00\x52\x00' + data[12:22] + key.encode('ascii')
        elif name.endswith(('.rgba', '.roles')):
            data = compress_resource(data)
        result[name] = data
    return result


def write_build(files,output,source,pack=False):
    if pack:
        files = publication_files(files)
    manifest=build_manifest(files,source)
    output.mkdir(parents=True,exist_ok=True)
    for name,data in sorted(files.items()):
        p=safe(output,name);p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
    return manifest


def remove_build_directory(path, output, label):
    path = real_directory_target(path, label)
    if path.parent != output.parent or not path.name.startswith(output.name + '.'):
        raise ValueError(f'{label} escaped output parent')
    shutil.rmtree(path)


def publish_build(files, output, source, expected_inputs=None):
    """Stage and validate a complete generation before replacing owned build output."""
    output = output_directory(real_directory_target(output, 'Build output'), source, allow_existing=True)
    output.parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=output.name+'.staging-', dir=output.parent))
    backup = output.parent/(output.name+'.replaced-'+uuid.uuid4().hex)
    try:
        manifest = write_build(files, staging, source, pack=True)
        if expected_inputs is not None and manifest['inputs'] != expected_inputs:
            raise ValueError('Resource inputs changed during compilation; run the build again')
        write_json(staging/INDEX_NAME, manifest)
        check_file_list({path.relative_to(staging).as_posix() for path in tree_files(staging)}, manifest)
        if output.exists():
            previous_files = {path.relative_to(output).as_posix() for path in tree_files(output)}
            if previous_files:
                previous = validated_manifest(read_json(output/INDEX_NAME))
                check_file_list(previous_files, previous)
                for name, entry in previous['files'].items():
                    check_file(name, safe(output, name).read_bytes(), entry)
            atomic_rename(output, backup)
        try:
            atomic_rename(staging, output)
        except OSError:
            if backup.exists():
                atomic_rename(backup, output)
            raise
    finally:
        if staging.exists():
            remove_build_directory(staging, output, 'Build staging')
    if backup.exists():
        try:
            remove_build_directory(backup, output, 'Previous build')
        except OSError as error:
            print(f'Previous build could not be removed: {error}', file=sys.stderr)
    return manifest


def real_directory_target(path, label):
    """Inspect the named entry before resolving it: resolve() hides links."""
    path = Path(path).absolute()
    try:
        info = path.lstat()
    except FileNotFoundError:
        info = None
    if info is not None:
        if linked(path):
            raise ValueError(f'{label} must not be a symbolic link or junction: {path}')
        if not stat.S_ISDIR(info.st_mode):
            raise ValueError(f'{label} must be a real directory: {path}')
    return path.resolve()


def install(build_dir,target):
    target=real_directory_target(target, 'Install target');build_dir=build_dir.resolve()
    target=protect_project_inputs(target, build_dir)
    manifest_bytes=(build_dir/INDEX_NAME).read_bytes()
    manifest=validated_manifest(json.loads(manifest_bytes))
    staging=target.parent/(target.name+'.staging-'+uuid.uuid4().hex)
    backup=target.parent/(target.name+'.backup-'+uuid.uuid4().hex)
    staging.mkdir(parents=True)
    for name,entry in manifest['files'].items():
        data=safe(build_dir,name).read_bytes()
        if digest(data)!=entry['sha256'] or len(data)!=entry['bytes']:raise ValueError(f'Build modified after verification: {name}')
        p=safe(staging,name);p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
    (staging/INDEX_NAME).write_bytes(manifest_bytes)
    existed=target.exists()
    receipt={'schema':1,'target':str(target),'backup':str(backup) if existed else None,'manifest_sha256':digest(manifest_bytes)}
    receipt_path=target.parent/(target.name+'.install-receipt.json')
    temporary_receipt=target.parent/(target.name+'.install-receipt.tmp-'+uuid.uuid4().hex)
    write_json(temporary_receipt,receipt)
    previous_moved=installed=False
    try:
        if existed:
            atomic_rename(target,backup);previous_moved=True
        atomic_rename(staging,target);installed=True
        atomic_rename(temporary_receipt,receipt_path,replace=True)
    except Exception:
        if installed:atomic_rename(target,staging)
        if previous_moved:atomic_rename(backup,target)
        raise
    return receipt_path


def rollback(receipt_path):
    receipt_path=Path(receipt_path).absolute()
    receipt=read_json(receipt_path);target=real_directory_target(receipt['target'], 'Rollback target')
    if receipt.get('schema')!=1 or receipt_path.parent.resolve()!=target.parent or receipt_path.name!=target.name+'.install-receipt.json':
        raise ValueError('Receipt does not belong to the named install target')
    target=protect_project_inputs(target)
    backup=real_directory_target(receipt['backup'], 'Rollback backup') if receipt['backup'] else None
    if backup is not None and (backup.parent!=target.parent or not backup.name.startswith(target.name+'.backup-') or not backup.is_dir()):
        raise ValueError('No valid previous install to restore')
    if not target.is_dir():raise ValueError('Install target no longer exists')
    withdrawn=target.parent/(target.name+'.withdrawn-'+uuid.uuid4().hex)
    atomic_rename(target,withdrawn)
    try:
        if backup is not None:atomic_rename(backup,target)
    except Exception:
        atomic_rename(withdrawn,target);raise
    return withdrawn


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('command',choices=['check','validate','compile','install','rollback'])
    p.add_argument('--source',type=Path,default=ROOT/'editable_assets');p.add_argument('--output',type=Path)
    p.add_argument('--build',type=Path);p.add_argument('--target',type=Path);p.add_argument('--receipt',type=Path)
    p.add_argument('--chapter', help='Check a named chapter with its project references')
    p.add_argument('--cache', type=Path, help='Reuse build-directory resource conversions')
    args=p.parse_args()
    if args.cache is not None and args.command != 'compile':
        p.error('--cache requires compile')
    if args.chapter and args.command != 'check':
        p.error('--chapter requires check')
    if args.command=='install':
        if args.build is None or args.target is None:p.error('install requires --build and --target')
        print('Installed, rollback receipt:',install(args.build,args.target));return
    if args.command=='rollback':
        if args.receipt is None:p.error('rollback requires --receipt')
        print('Restored previous content; withdrawn content preserved:',rollback(args.receipt));return
    if args.command == 'check':
        if any(value is not None for value in (args.output, args.build, args.target, args.receipt)):
            p.error('check accepts --source and --chapter only')
        try:
            scenes, path = check_content(args.source.resolve(), args.chapter)
        except (OSError, KeyError, TypeError, ValueError) as error:
            p.exit(1, f'check: {error}\n')
        if path:
            print(f'check: {path} declarations and references passed ({scenes} event nodes)')
        else:
            print(f'check: content declarations and references passed ({scenes} scenes)')
        return
    source = args.source.resolve()
    if args.command == 'compile':
        if args.output is None:
            p.error('compile requires --output')
        if not source.is_dir():
            p.exit(1, f'compile: missing source directory {source}\n')
        try:
            inputs = input_fingerprints(source)
            cache = None
            if args.cache is not None:
                directory = output_directory(real_directory_target(args.cache, 'Build cache'), source,
                                             allow_existing=True)
                output = args.output.resolve()
                if directory.is_relative_to(output) or output.is_relative_to(directory):
                    raise ValueError('Resource cache and output overlap')
                cache = build_cache(source, directory, inputs)
            files = build(source, cache)
            publish_build(files, args.output, source, inputs)
        except (OSError, KeyError, TypeError, ValueError) as error:
            p.exit(1, f'compile: {error}\n')
    else:
        files = build(source)
    print(f'{args.command}: {len(files)} resources; source-only compilation, no ROM/runtime baseline reads')


if __name__=='__main__':main()
